#include <cassert>

#include <Containers/VarTuple.hpp>

// Edge cases of variable_tuple: access errors and their types, operations on an empty
// tuple, exact layouts, alignment of every value after each kind of change, resize that
// grows and shrinks at value boundaries, self assignment, lifetimes, and a seeded sequence
// of random operations checked against a model after every step.
namespace
{
    // A 16-byte aligned value. Its address must stay on a 16-byte boundary wherever it lands.
    struct alignas(16) wide
    {
        hsd::u64 low;
        hsd::u64 high;
    };

    // A value with no size to speak of, which still needs its own offset.
    struct empty_tag
    {};

    // Two types with the same size and alignment, which must still be told apart.
    struct twin_a
    {
        hsd::u32 value;
    };

    struct twin_b
    {
        hsd::u32 value;
    };

    // Two constructor arguments, so emplace_back forwards more than one.
    struct pair_args
    {
        hsd::i32 first;
        hsd::i32 second;

        pair_args(hsd::i32 a, hsd::i32 b)
            : first{a}, second{b}
        {}
    };

    // Counts live objects, so a test can check that every value is destroyed exactly once.
    struct counted
    {
        static inline int live = 0;
        hsd::i32 value = 0;

        explicit counted(hsd::i32 v) : value{v}
        {
            ++live;
        }

        counted(const counted& other) : value{other.value}
        {
            ++live;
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

    // Stores a pointer to itself, so a relocation that copies raw bytes, instead of running
    // a constructor, leaves `self` pointing at the old location. The copy and move
    // constructors both set `self`, so this check cannot tell a copy from a move.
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

    // Returns the byte at `index` of the buffer. The span has no subscript, so this walks it.
    hsd::u8& buffer_byte(hsd::variable_tuple<>& tuple, hsd::usize index)
    {
        auto position = tuple.to_buffer_span().begin();

        for (hsd::usize step = 0; step < index; ++step)
        {
            ++position;
        }

        return *position;
    }

    // Reads a handle as type T. The reference points into the tuple's buffer.
    template <typename T>
    const T& read_handle(const hsd::value_wrapper<hsd::allocator>& handle)
    {
        auto found = handle.value_if<T>();
        auto access = found.unwrap();
        return access.get();
    }

    // Tells whether the object lies on an address that its type requires.
    template <typename T>
    bool aligned(const T& value)
    {
        return reinterpret_cast<hsd::usize>(&value) % alignof(T) == 0;
    }

    // Every kind of value the model test stores. The index is the kind number.
    enum class kind : hsd::u8
    {
        u8_kind,
        u16_kind,
        u32_kind,
        u64_kind,
        wide_kind,
        counted_kind,
        count
    };

    hsd::usize size_of_kind(kind value)
    {
        switch (value)
        {
            case kind::u8_kind: return sizeof(hsd::u8);
            case kind::u16_kind: return sizeof(hsd::u16);
            case kind::u32_kind: return sizeof(hsd::u32);
            case kind::u64_kind: return sizeof(hsd::u64);
            case kind::counted_kind: return sizeof(counted);
            default: return sizeof(wide);
        }
    }

    // One value of the model: which kind it is, and the number that it holds.
    struct model_entry
    {
        kind value_kind;
        hsd::u64 payload;
    };

    void push_entry(hsd::variable_tuple<>& tuple, const model_entry& entry)
    {
        switch (entry.value_kind)
        {
            case kind::u8_kind:
                tuple.push_back(static_cast<hsd::u8>(entry.payload));
                break;
            case kind::u16_kind:
                tuple.push_back(static_cast<hsd::u16>(entry.payload));
                break;
            case kind::u32_kind:
                tuple.push_back(static_cast<hsd::u32>(entry.payload));
                break;
            case kind::u64_kind:
                tuple.push_back(static_cast<hsd::u64>(entry.payload));
                break;
            case kind::counted_kind:
                tuple.emplace_back<counted>(static_cast<hsd::i32>(entry.payload));
                break;
            default:
                tuple.push_back(wide{entry.payload, ~entry.payload});
                break;
        }
    }

    // Checks the value at `index` against its model entry: type, number, and alignment.
    void expect_entry(const hsd::variable_tuple<>& tuple, hsd::usize index, const model_entry& entry)
    {
        const auto& handle = tuple[index];

        switch (entry.value_kind)
        {
            case kind::u8_kind:
            {
                const auto& value = read_handle<hsd::u8>(handle);
                assert(value == static_cast<hsd::u8>(entry.payload));
                assert(aligned(value));
                break;
            }
            case kind::u16_kind:
            {
                const auto& value = read_handle<hsd::u16>(handle);
                assert(value == static_cast<hsd::u16>(entry.payload));
                assert(aligned(value));
                break;
            }
            case kind::u32_kind:
            {
                const auto& value = read_handle<hsd::u32>(handle);
                assert(value == static_cast<hsd::u32>(entry.payload));
                assert(aligned(value));
                break;
            }
            case kind::u64_kind:
            {
                const auto& value = read_handle<hsd::u64>(handle);
                assert(value == entry.payload);
                assert(aligned(value));
                break;
            }
            case kind::counted_kind:
            {
                const auto& value = read_handle<counted>(handle);
                assert(value.value == static_cast<hsd::i32>(entry.payload));
                assert(aligned(value));
                break;
            }
            default:
            {
                const auto& value = read_handle<wide>(handle);
                assert(value.low == entry.payload);
                assert(value.high == ~entry.payload);
                assert(aligned(value));
                break;
            }
        }
    }

    // Checks the whole tuple against the model: the count, every value, and that the
    // offsets rise without overlapping and stay inside the buffer.
    void verify(const hsd::variable_tuple<>& tuple, const hsd::vector<model_entry>& model)
    {
        assert(tuple.to_value_span().size() == model.size());

        hsd::usize previous_end = 0;

        for (hsd::usize index = 0; index < model.size(); ++index)
        {
            expect_entry(tuple, index, model[index]);

            hsd::usize offset = tuple[index].offset_at();
            assert(offset >= previous_end);
            previous_end = offset + size_of_kind(model[index].value_kind);
        }

        assert(tuple.to_buffer_span().size() >= previous_end);
    }

    // A small xorshift generator, so the random sequence is the same on every run.
    struct random_source
    {
        hsd::u64 state;

        hsd::u64 next()
        {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            return state;
        }

        // Returns a number in [0, bound). The bound must not be zero.
        hsd::usize below(hsd::usize bound)
        {
            return static_cast<hsd::usize>(next() % bound);
        }
    };

    // Advances a fresh iterator from the first value by `count` positions.
    auto value_position(hsd::variable_tuple<>& tuple, hsd::usize count)
    {
        auto position = tuple.to_value_span().begin();

        for (hsd::usize step = 0; step < count; ++step)
        {
            ++position;
        }

        return position;
    }

    // Every counted value the model holds is alive, and nothing else is. Only valid when the
    // tuple under test is the only holder of counted values.
    void expect_live(const hsd::vector<model_entry>& model)
    {
        hsd::usize counted_entries = 0;

        for (hsd::usize index = 0; index < model.size(); ++index)
        {
            if (model[index].value_kind == kind::counted_kind)
            {
                ++counted_entries;
            }
        }

        assert(counted::live == static_cast<int>(counted_entries));
    }

    // Runs `steps` random operations on a tuple, checking it against the model after each.
    void run_model(hsd::u64 seed, int steps)
    {
        random_source random{seed};
        hsd::variable_tuple<> tuple;
        hsd::vector<model_entry> model;

        for (int step = 0; step < steps; ++step)
        {
            switch (random.below(10))
            {
                case 0:
                case 1:
                case 2:
                {
                    const auto kind_index = random.below(static_cast<hsd::usize>(kind::count));
                    model_entry entry{static_cast<kind>(kind_index), random.next()};
                    push_entry(tuple, entry);
                    model.push_back(entry);
                    break;
                }

                case 3:
                {
                    if (model.size() > 0)
                    {
                        tuple.pop_back();
                        model.pop_back();
                    }
                    break;
                }

                case 4:
                {
                    if (model.size() > 0)
                    {
                        hsd::usize index = random.below(model.size());
                        auto erased = tuple.erase(value_position(tuple, index));
                        assert(erased.is_ok());

                        hsd::vector<model_entry> kept;
                        for (hsd::usize i = 0; i < model.size(); ++i)
                        {
                            if (i != index)
                            {
                                kept.push_back(model[i]);
                            }
                        }
                        model = hsd::move(kept);
                    }
                    break;
                }

                case 5:
                {
                    hsd::usize from = random.below(model.size() + 1);
                    hsd::usize to = from + random.below(model.size() - from + 1);

                    auto erased = tuple.erase_for(
                        value_position(tuple, from), value_position(tuple, to)
                    );
                    assert(erased.is_ok());

                    hsd::vector<model_entry> kept;
                    for (hsd::usize i = 0; i < model.size(); ++i)
                    {
                        if (i < from || i >= to)
                        {
                            kept.push_back(model[i]);
                        }
                    }
                    model = hsd::move(kept);
                    break;
                }

                case 6:
                {
                    hsd::usize current = tuple.to_buffer_span().size();
                    hsd::usize target = random.below(current + 9);

                    if (target < current)
                    {
                        // A value stays only when it ends at or before the new size.
                        hsd::usize keep = 0;
                        while (keep < model.size()
                            && tuple[keep].offset_at() + size_of_kind(model[keep].value_kind) <= target)
                        {
                            ++keep;
                        }

                        tuple.resize(target);
                        model.resize(keep);
                    }
                    else
                    {
                        tuple.resize(target);

                        // Growing adds zeroed bytes and no values.
                        for (hsd::usize i = current; i < target; ++i)
                        {
                            assert(buffer_byte(tuple, i) == 0);
                        }
                    }
                    break;
                }

                case 7:
                {
                    // A copy has the same values at the same offsets, and checks on its own.
                    hsd::variable_tuple<> copy{tuple};
                    verify(copy, model);
                    assert(copy.to_buffer_span().size() == tuple.to_buffer_span().size());

                    for (hsd::usize index = 0; index < model.size(); ++index)
                    {
                        assert(copy[index].offset_at() == tuple[index].offset_at());
                    }
                    break;
                }

                case 8:
                {
                    // A move round trip keeps every value and leaves the source empty.
                    hsd::variable_tuple<> taken{hsd::move(tuple)};
                    assert(tuple.to_value_span().size() == 0);
                    verify(taken, model);

                    hsd::variable_tuple<> back;
                    back = hsd::move(taken);
                    tuple = hsd::move(back);
                    break;
                }

                default:
                {
                    if (random.below(4) == 0)
                    {
                        tuple.clear();
                        model.clear();
                    }
                    else
                    {
                        tuple.shrink_to_fit();
                    }
                    break;
                }
            }

            verify(tuple, model);
            expect_live(model);
        }
    }
}

int main()
{
    // at() reports an out-of-range index as an error, on mutable and const tuples.
    {
        hsd::variable_tuple<> tuple;
        assert(!tuple.at(0).is_ok());

        tuple.push_back(hsd::u32{7});
        assert(tuple.at(0).is_ok());
        assert(!tuple.at(1).is_ok());

        const auto& view = tuple;
        assert(view.at(0).is_ok());
        assert(!view.at(1).is_ok());
    }

    // value_if distinguishes types that share a size and alignment, and distinct types
    // that share a representation, and returns an error for the wrong one.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u32{1});
        tuple.push_back(twin_a{2});
        tuple.push_back(twin_b{3});
        tuple.push_back(static_cast<char>('c'));

        assert(tuple[0].value_if<hsd::u32>().is_ok());
        assert(!tuple[0].value_if<hsd::i32>().is_ok());
        assert(!tuple[0].value_if<twin_a>().is_ok());

        assert(tuple[1].value_if<twin_a>().is_ok());
        assert(!tuple[1].value_if<twin_b>().is_ok());

        assert(tuple[2].value_if<twin_b>().is_ok());
        assert(!tuple[2].value_if<twin_a>().is_ok());

        assert(tuple[3].value_if<char>().is_ok());
        assert(!tuple[3].value_if<signed char>().is_ok());
        assert(!tuple[3].value_if<unsigned char>().is_ok());

        // The const overload reports the same errors.
        const auto& view = tuple;
        assert(!view[0].value_if<hsd::i32>().is_ok());
        assert(view[2].value_if<twin_b>().is_ok());
    }

    // Operations on an empty tuple do nothing, and erase reports the missing value.
    {
        hsd::variable_tuple<> tuple;
        tuple.pop_back();
        tuple.clear();
        tuple.resize(0);
        tuple.reserve(0);
        tuple.shrink_to_fit();
        assert(tuple.to_value_span().size() == 0);
        assert(tuple.to_buffer_span().size() == 0);

        auto missing = tuple.erase(tuple.to_value_span().begin());
        assert(!missing.is_ok());

        // An empty range is valid even on an empty tuple, and changes nothing.
        auto empty_range = tuple.erase_for(tuple.to_value_span().begin(), tuple.to_value_span().end());
        assert(empty_range.is_ok());
        assert(tuple.to_value_span().size() == 0);
    }

    // Offsets follow the alignment of each type from the start of the buffer.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u16{2});
        tuple.push_back(hsd::u8{3});
        tuple.push_back(hsd::u32{4});
        tuple.push_back(hsd::u64{5});

        assert(tuple[0].offset_at() == 0);
        assert(tuple[1].offset_at() == 2);
        assert(tuple[2].offset_at() == 4);
        assert(tuple[3].offset_at() == 8);
        assert(tuple[4].offset_at() == 16);
        assert(tuple.to_buffer_span().size() == 24);
    }

    // A 16-byte aligned value starts on its boundary, and empty values take one byte each.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.emplace_back<wide>(wide{2, 3});
        assert(tuple[1].offset_at() == 16);
        assert(aligned(get_value<wide>(tuple, 1)));
        assert(tuple.to_buffer_span().size() == 32);

        hsd::variable_tuple<> empties;
        empties.emplace_back<empty_tag>();
        empties.emplace_back<empty_tag>();
        empties.emplace_back<empty_tag>();
        assert(empties[2].offset_at() == 2);
        assert(empties.to_buffer_span().size() == 3);
    }

    // emplace_back forwards several constructor arguments.
    {
        hsd::variable_tuple<> tuple;
        tuple.emplace_back<pair_args>(4, 5);
        assert(get_value<pair_args>(tuple, 0).first == 4);
        assert(get_value<pair_args>(tuple, 0).second == 5);
    }

    // Alignment holds for every value after each kind of change, including the ones that
    // relocate the whole buffer.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u16{2});
        tuple.emplace_back<wide>(wide{3, 4});
        tuple.push_back(hsd::u32{5});
        tuple.push_back(hsd::u64{6});

        auto expect_mixed = [](const hsd::variable_tuple<>& view)
        {
            assert(view.to_value_span().size() == 5);
            assert(view[0].value_if<hsd::u8>().unwrap().get() == 1);
            assert(view[1].value_if<hsd::u16>().unwrap().get() == 2);
            assert(view[2].value_if<wide>().unwrap().get().low == 3);
            assert(view[3].value_if<hsd::u32>().unwrap().get() == 5);
            assert(view[4].value_if<hsd::u64>().unwrap().get() == 6);

            assert(aligned(view[1].value_if<hsd::u16>().unwrap().get()));
            assert(aligned(view[2].value_if<wide>().unwrap().get()));
            assert(aligned(view[3].value_if<hsd::u32>().unwrap().get()));
            assert(aligned(view[4].value_if<hsd::u64>().unwrap().get()));
        };

        expect_mixed(tuple);

        tuple.reserve(4096);
        expect_mixed(tuple);

        tuple.shrink_to_fit();
        expect_mixed(tuple);

        hsd::variable_tuple<> copy{tuple};
        expect_mixed(copy);

        hsd::variable_tuple<> moved{hsd::move(copy)};
        expect_mixed(moved);

        tuple.clear();
        expect_mixed(moved);
    }

    // Erasing the first value realigns the rest of the values for their own types.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u8{2});
        tuple.emplace_back<wide>(wide{3, 4});

        auto erased = tuple.erase(tuple.to_value_span().begin());
        assert(erased.is_ok());
        assert(tuple.to_value_span().size() == 2);
        assert(get_value<hsd::u8>(tuple, 0) == 2);
        assert(tuple[1].offset_at() == 16);
        assert(aligned(get_value<wide>(tuple, 1)));
        assert(get_value<wide>(tuple, 1).low == 3);
    }

    // Erasing every value one by one leaves an empty buffer.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u16{1});
        tuple.push_back(hsd::u32{2});
        tuple.push_back(hsd::u64{3});

        for (int round = 0; round < 3; ++round)
        {
            auto erased = tuple.erase(tuple.to_value_span().begin());
            assert(erased.is_ok());
        }

        assert(tuple.to_value_span().size() == 0);
        assert(tuple.to_buffer_span().size() == 0);
    }

    // An empty range inside the tuple is valid, returns the value at its start, and changes nothing.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u8{2});

        auto start = value_position(tuple, 1);
        auto returned = tuple.erase_for(start, start);
        assert(returned.is_ok());
        assert((*returned.unwrap()).value_if<hsd::u8>().unwrap().get() == 2);
        assert(tuple.to_value_span().size() == 2);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
    }

    // A range that ends at the end of the tuple erases its tail.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u32{2});
        tuple.push_back(hsd::u64{3});

        auto tail = value_position(tuple, 1);
        auto end = tuple.to_value_span().end();
        auto returned = tuple.erase_for(tail, end);
        assert(returned.is_ok());
        assert(returned.unwrap() == tuple.to_value_span().end());
        assert(tuple.to_value_span().size() == 1);
        assert(tuple.to_buffer_span().size() == 1);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
    }

    // resize grows with zeroed bytes, and a shrink keeps a value that ends exactly at the new size.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u32{0x01020304});

        tuple.resize(8);
        for (hsd::usize index = 4; index < 8; ++index)
        {
            assert(buffer_byte(tuple, index) == 0);
        }

        tuple.resize(4);
        assert(tuple.to_value_span().size() == 1);
        assert(get_value<hsd::u32>(tuple, 0) == 0x01020304);

        tuple.resize(3);
        assert(tuple.to_value_span().size() == 0);
        assert(tuple.to_buffer_span().size() == 3);
    }

    // A write through the buffer span is visible through the value.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{0});
        buffer_byte(tuple, 0) = 42;
        assert(get_value<hsd::u8>(tuple, 0) == 42);
    }

    // Self-referencing values keep their own address after shrinking, copying and moving the tuple.
    {
        hsd::variable_tuple<> tuple;
        tuple.emplace_back<self_ref>(1);
        tuple.emplace_back<self_ref>(2);

        tuple.shrink_to_fit();
        for (hsd::usize index = 0; index < 2; ++index)
        {
            const auto& value = get_value<self_ref>(tuple, index);
            assert(value.self == &value);
        }

        hsd::variable_tuple<> copy{tuple};
        assert(get_value<self_ref>(copy, 1).self == &get_value<self_ref>(copy, 1));

        // A move does not change the buffer, so the self pointers still match.
        hsd::variable_tuple<> moved{hsd::move(tuple)};
        assert(get_value<self_ref>(moved, 0).self == &get_value<self_ref>(moved, 0));
        assert(get_value<self_ref>(moved, 1).value == 2);
    }

    // Assigning a tuple to itself keeps its values, by copy and by move.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u16{9});
        tuple.push_back(hsd::u64{10});

        auto& alias = tuple;
        tuple = alias;
        assert(tuple.to_value_span().size() == 2);
        assert(get_value<hsd::u16>(tuple, 0) == 9);

        tuple = hsd::move(alias);
        assert(tuple.to_value_span().size() == 2);
        assert(get_value<hsd::u64>(tuple, 1) == 10);
    }

    // A moved-from tuple is empty and can be used again from offset zero.
    {
        hsd::variable_tuple<> source;
        source.push_back(hsd::u8{1});
        source.push_back(hsd::u64{2});

        hsd::variable_tuple<> target{hsd::move(source)};
        assert(source.to_value_span().size() == 0);
        assert(source.to_buffer_span().size() == 0);

        source.push_back(hsd::u32{3});
        assert(source[0].offset_at() == 0);
        assert(get_value<hsd::u32>(source, 0) == 3);
        assert(get_value<hsd::u64>(target, 1) == 2);
    }

    // Copy assignment and move assignment destroy the values they replace.
    {
        hsd::variable_tuple<> first;
        first.emplace_back<counted>(1);
        first.emplace_back<counted>(2);

        hsd::variable_tuple<> second;
        second.emplace_back<counted>(3);
        assert(counted::live == 3);

        second = first;
        assert(counted::live == 4);
        assert(get_value<counted>(second, 1).value == 2);

        second = hsd::move(first);
        assert(counted::live == 2);
        assert(first.to_value_span().size() == 0);
    }
    assert(counted::live == 0);

    // Popping until empty and pushing again starts over from offset zero.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u32{1});
        tuple.push_back(hsd::u8{2});

        tuple.pop_back();
        tuple.pop_back();
        tuple.pop_back();
        assert(tuple.to_value_span().size() == 0);
        assert(tuple.to_buffer_span().size() == 0);

        tuple.push_back(hsd::u8{5});
        assert(tuple[0].offset_at() == 0);
        assert(get_value<hsd::u8>(tuple, 0) == 5);
    }

    // Values are read through a const tuple and through a range over the handles.
    {
        hsd::variable_tuple<> tuple;
        for (hsd::u8 i = 0; i < 5; ++i)
        {
            tuple.push_back(i);
        }

        const auto& view = tuple;
        hsd::u32 total = 0;
        for (auto position = view.to_value_span().begin();
             position != view.to_value_span().end(); ++position)
        {
            total += (*position).value_if<hsd::u8>().unwrap().get();
        }
        assert(total == 10);

        for (auto position = tuple.to_value_span().begin();
             position != tuple.to_value_span().end(); ++position)
        {
            (*position).value_if<hsd::u8>().unwrap().get() += 1;
        }
        assert(get_value<hsd::u8>(tuple, 4) == 5);
    }

    // A long mixed sequence keeps every value and its alignment in place.
    {
        hsd::variable_tuple<> tuple;
        for (hsd::usize index = 0; index < 1000; ++index)
        {
            switch (index % 4)
            {
                case 0: tuple.push_back(static_cast<hsd::u8>(index)); break;
                case 1: tuple.push_back(static_cast<hsd::u16>(index)); break;
                case 2: tuple.push_back(static_cast<hsd::u32>(index)); break;
                default: tuple.push_back(static_cast<hsd::u64>(index)); break;
            }
        }

        assert(tuple.to_value_span().size() == 1000);

        for (hsd::usize index = 0; index < 1000; ++index)
        {
            switch (index % 4)
            {
                case 0:
                    assert(get_value<hsd::u8>(tuple, index) == static_cast<hsd::u8>(index));
                    break;
                case 1:
                    assert(aligned(get_value<hsd::u16>(tuple, index)));
                    assert(get_value<hsd::u16>(tuple, index) == static_cast<hsd::u16>(index));
                    break;
                case 2:
                    assert(aligned(get_value<hsd::u32>(tuple, index)));
                    assert(get_value<hsd::u32>(tuple, index) == static_cast<hsd::u32>(index));
                    break;
                default:
                    assert(aligned(get_value<hsd::u64>(tuple, index)));
                    assert(get_value<hsd::u64>(tuple, index) == static_cast<hsd::u64>(index));
                    break;
            }
        }
    }

    // Seeded random sequences of every operation, checked against a model after each step.
    run_model(0x9E3779B97F4A7C15ULL, 2000);
    run_model(0x2545F4914F6CDD1DULL, 2000);

    assert(counted::live == 0);
    return 0;
}
