#include <cassert>

#include <Containers/VarTuple.hpp>

// Tests for variable_tuple: aligned values, lifetimes through push, pop, clear and
// resize, relocation on reallocation, copy and move, and the byte span of the buffer.
namespace
{
    // Counts live objects and copies, so a test can check that every value is destroyed
    // exactly once, and that relocation moves values instead of copying them.
    struct counted
    {
        static inline int live = 0;
        static inline int copies = 0;
        hsd::i32 value = 0;

        explicit counted(hsd::i32 v) : value{v}
        {
            ++live;
        }

        counted(const counted& other) : value{other.value}
        {
            ++live;
            ++copies;
        }

        counted(counted&& other) : value{other.value}
        {
            ++live;
        }

        ~counted()
        {
            --live;
        }
    };

    // Stores a pointer to itself, so a relocation that copies the raw bytes instead of
    // running the move constructor leaves `self` pointing at the old location.
    struct self_ref
    {
        const self_ref* self;
        hsd::i32 value;

        explicit self_ref(hsd::i32 v) : self{this}, value{v} {}
        self_ref(const self_ref& other) : self{this}, value{other.value} {}
        self_ref(self_ref&& other) : self{this}, value{other.value} {}
    };

    template <typename T>
    T& get_value(hsd::variable_tuple<>& tuple, hsd::usize index)
    {
        return tuple[index].value_if<T>().unwrap().get();
    }
}

int main()
{
    // A u8 followed by a u64 places the u64 at offset 8, and the buffer holds 16 bytes.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u64{2});

        assert(tuple.to_value_span().size() == 2);
        assert(tuple[0].offset_at() == 0);
        assert(tuple[1].offset_at() == 8);
        assert(tuple.to_buffer_span().size() == 16);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
        assert(get_value<hsd::u64>(tuple, 1) == 2);
    }

    // pop_back and clear destroy the values they remove.
    {
        hsd::variable_tuple<> tuple;
        tuple.emplace_back<counted>(1);
        tuple.emplace_back<counted>(2);
        assert(counted::live == 2);

        tuple.pop_back();
        assert(counted::live == 1);
        assert(tuple.to_buffer_span().size() == 4);
        assert(get_value<counted>(tuple, 0).value == 1);

        tuple.clear();
        assert(counted::live == 0);
    }
    assert(counted::live == 0);

    // Shrinking destroys every value that is not wholly inside the new size, including
    // one that straddles the new end. Growing adds bytes and no values.
    {
        hsd::variable_tuple<> tuple;
        tuple.emplace_back<counted>(1);
        tuple.emplace_back<counted>(2);
        tuple.emplace_back<counted>(3);

        tuple.resize(10);
        assert(counted::live == 2);
        assert(tuple.to_buffer_span().size() == 10);

        tuple.resize(16);
        assert(counted::live == 2);
        assert(tuple.to_buffer_span().size() == 16);
        assert(get_value<counted>(tuple, 1).value == 2);

        tuple.resize(4);
        assert(counted::live == 1);
        assert(get_value<counted>(tuple, 0).value == 1);

        tuple.clear();
    }
    assert(counted::live == 0);

    // Growth relocates values, so self pointers stay correct.
    {
        hsd::variable_tuple<> tuple;
        for (hsd::i32 i = 0; i < 100; ++i)
        {
            tuple.emplace_back<self_ref>(i);
        }

        tuple.reserve(4096);

        for (hsd::usize i = 0; i < 100; ++i)
        {
            const auto& value = get_value<self_ref>(tuple, i);
            assert(value.value == static_cast<hsd::i32>(i));
            assert(value.self == &value);
        }
    }

    // Copies are deep. A move leaves the source empty and the values usable.
    {
        hsd::variable_tuple<> source;
        source.emplace_back<counted>(5);
        source.emplace_back<counted>(6);
        assert(counted::live == 2);

        hsd::variable_tuple<> duplicate{source};
        assert(counted::live == 4);
        assert(get_value<counted>(duplicate, 1).value == 6);
        assert(&get_value<counted>(duplicate, 0) != &get_value<counted>(source, 0));

        hsd::variable_tuple<> moved{hsd::move(source)};
        assert(counted::live == 4);
        assert(source.to_value_span().size() == 0);
        assert(source.to_buffer_span().size() == 0);
        assert(get_value<counted>(moved, 0).value == 5);

        duplicate = moved;
        assert(counted::live == 4);
        assert(get_value<counted>(duplicate, 1).value == 6);

        hsd::variable_tuple<> target;
        target.emplace_back<counted>(9);
        assert(counted::live == 5);

        target = hsd::move(moved);
        assert(counted::live == 4);
        assert(target.to_value_span().size() == 2);
        assert(get_value<counted>(target, 0).value == 5);
    }
    assert(counted::live == 0);

    // shrink_to_fit keeps the remaining values intact.
    {
        hsd::variable_tuple<> tuple;
        for (hsd::u8 i = 0; i < 10; ++i)
        {
            tuple.push_back(i);
        }

        for (hsd::usize i = 0; i < 8; ++i)
        {
            tuple.pop_back();
        }

        tuple.shrink_to_fit();
        assert(tuple.to_buffer_span().size() == 2);
        assert(get_value<hsd::u8>(tuple, 0) == 0);
        assert(get_value<hsd::u8>(tuple, 1) == 1);
    }

    // erase takes positions from to_value_span(). Values after the erased one move down
    // and keep their alignment, and the returned iterator is the value that followed it.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u32{2});
        tuple.push_back(hsd::u8{3});
        tuple.push_back(hsd::u64{4});
        assert(tuple.to_buffer_span().size() == 24);

        auto _second = tuple.to_value_span().begin();
        ++_second;
        auto _after = tuple.erase(_second).unwrap();
        assert((*_after).value_if<hsd::u8>().unwrap().get() == 3);

        assert(tuple.to_value_span().size() == 3);
        assert(tuple[0].offset_at() == 0);
        assert(tuple[1].offset_at() == 1);
        assert(tuple[2].offset_at() == 8);
        assert(tuple.to_buffer_span().size() == 16);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
        assert(get_value<hsd::u8>(tuple, 1) == 3);
        assert(get_value<hsd::u64>(tuple, 2) == 4);

        tuple.push_back(hsd::u32{7});
        assert(tuple[3].offset_at() == 16);
        assert(get_value<hsd::u32>(tuple, 3) == 7);
    }

    // erase_for removes the half-open range; the iterator returned is the value after it.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u32{2});
        tuple.push_back(hsd::u8{3});
        tuple.push_back(hsd::u64{4});

        auto _from = tuple.to_value_span().begin();
        ++_from;
        auto _to = tuple.to_value_span().begin();
        ++_to;
        ++_to;
        ++_to;
        auto _after = tuple.erase_for(_from, _to).unwrap();
        assert((*_after).value_if<hsd::u64>().unwrap().get() == 4);

        assert(tuple.to_value_span().size() == 2);
        assert(tuple[1].offset_at() == 8);
        assert(tuple.to_buffer_span().size() == 16);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
        assert(get_value<hsd::u64>(tuple, 1) == 4);
    }

    // Positions outside the tuple, or a reversed range, are reported and change nothing.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});

        auto _begin = tuple.to_value_span().begin();
        auto _end = tuple.to_value_span().end();
        assert(!tuple.erase(_end).is_ok());
        assert(!tuple.erase_for(_end, _begin).is_ok());
        assert(tuple.to_value_span().size() == 1);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
    }

    // Erased values are destroyed once, and the survivors are relocated, not copied.
    {
        hsd::variable_tuple<> tuple;
        tuple.emplace_back<counted>(1);
        tuple.emplace_back<counted>(2);
        tuple.emplace_back<counted>(3);

        auto _second = tuple.to_value_span().begin();
        ++_second;
        const int _copies_before = counted::copies;
        tuple.erase(_second).unwrap();
        assert(counted::live == 2);
        assert(counted::copies == _copies_before);
        assert(get_value<counted>(tuple, 0).value == 1);
        assert(get_value<counted>(tuple, 1).value == 3);

        auto _first = tuple.to_value_span().begin();
        auto _past = tuple.to_value_span().end();
        tuple.erase_for(_first, _past).unwrap();
        assert(counted::live == 0);
        assert(tuple.to_value_span().size() == 0);
    }
    assert(counted::live == 0);

    // Survivors of an erase keep valid self pointers.
    {
        hsd::variable_tuple<> tuple;
        for (hsd::i32 i = 0; i < 5; ++i)
        {
            tuple.emplace_back<self_ref>(i);
        }

        auto _from = tuple.to_value_span().begin();
        auto _to = tuple.to_value_span().begin();
        ++_to;
        ++_to;
        tuple.erase_for(_from, _to).unwrap();

        assert(tuple.to_value_span().size() == 3);
        for (hsd::usize i = 0; i < 3; ++i)
        {
            const auto& value = get_value<self_ref>(tuple, i);
            assert(value.value == static_cast<hsd::i32>(i + 2));
            assert(value.self == &value);
        }
    }
}
