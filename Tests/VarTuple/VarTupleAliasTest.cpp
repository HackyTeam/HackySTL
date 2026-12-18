#include <cassert>

#include <Containers/VarTuple.hpp>

// Regression test for a push whose argument is a value of the same tuple, when the push
// has to grow the buffer. The argument refers to the old buffer, which growth frees. The
// allocator below fills every block with a poison pattern before it is released, so a
// copy made from freed storage does not match what was pushed.
namespace
{
    // Large enough that a few pushes move the buffer.
    struct big
    {
        hsd::u64 words[512];
    };

    // Two arguments, both taken from the tuple itself.
    struct labelled
    {
        big body;
        hsd::u64 tag;

        labelled(const big& source, hsd::u64 label)
            : body{source}, tag{label}
        {}
    };

    // Forwards to the library allocator, and fills each block with 0xDD before releasing it.
    struct poisoning_allocator
    {
        template <typename T>
        auto allocate(hsd::usize size)
        {
            return hsd::allocator::allocate<T>(size);
        }

        template <typename T>
        auto deallocate(T* ptr, hsd::usize size)
        {
            if (ptr != nullptr)
            {
                auto* bytes = reinterpret_cast<hsd::uchar*>(ptr);

                for (hsd::usize index = 0; index < size * sizeof(T); ++index)
                {
                    bytes[index] = hsd::uchar{0xDD};
                }
            }

            return hsd::allocator::deallocate(ptr, size);
        }
    };

    // The word expected at `index` of every `big`. Poison bytes never produce it.
    hsd::u64 expected_word(hsd::usize index)
    {
        return 0x0123456789ABCDEFULL + index;
    }

    big make_big()
    {
        big value{};

        for (hsd::usize index = 0; index < 512; ++index)
        {
            value.words[index] = expected_word(index);
        }

        return value;
    }

    bool is_big(const big& value)
    {
        for (hsd::usize index = 0; index < 512; ++index)
        {
            if (value.words[index] != expected_word(index))
            {
                return false;
            }
        }

        return true;
    }

    // Reads a value as type T. The reference points into the buffer, not into a temporary.
    template <typename T, typename Allocator>
    T& get_value(hsd::variable_tuple<Allocator>& tuple, hsd::usize index)
    {
        return tuple[index].template value_if<T>().unwrap().get();
    }

    // The address of the buffer's first byte. It changes exactly when the buffer moves.
    template <typename Allocator>
    const hsd::uchar* buffer_address(hsd::variable_tuple<Allocator>& tuple)
    {
        return &*tuple.to_buffer_span().begin();
    }

    // Copies value 0 onto the end of the tuple until one copy moves the buffer. Each copy's
    // argument refers to the buffer that the copy is about to replace. Each push adds 4 KiB,
    // so the buffer moves within a few pushes.
    template <typename Allocator>
    bool push_copy_until_moved(hsd::variable_tuple<Allocator>& tuple)
    {
        for (hsd::usize step = 0; step < 64; ++step)
        {
            const hsd::uchar* before = buffer_address(tuple);
            tuple.push_back(get_value<big>(tuple, 0));

            if (buffer_address(tuple) != before)
            {
                return true;
            }
        }

        return false;
    }

    // Emplaces a `labelled` from value 0 and value 1 until one emplace moves the buffer.
    bool emplace_labelled_until_moved(hsd::variable_tuple<poisoning_allocator>& tuple)
    {
        for (hsd::usize step = 0; step < 64; ++step)
        {
            const hsd::uchar* before = buffer_address(tuple);
            tuple.emplace_back<labelled>(get_value<big>(tuple, 0), get_value<hsd::u64>(tuple, 1));

            if (buffer_address(tuple) != before)
            {
                return true;
            }
        }

        return false;
    }
}

int main()
{
    // Default allocator. Freed memory keeps its old bytes, so a read from the freed buffer
    // usually passes here. AddressSanitizer reports that read; the poisoning block below
    // catches it without a sanitizer.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(make_big());

        const bool moved = push_copy_until_moved(tuple);
        assert(moved);

        for (hsd::usize index = 0; index < tuple.to_value_span().size(); ++index)
        {
            assert(is_big(get_value<big>(tuple, index)));
        }
    }

    // Poisoning allocator: the same push, which must not read the block it just freed.
    {
        hsd::variable_tuple<poisoning_allocator> tuple;
        tuple.push_back(make_big());

        const bool moved = push_copy_until_moved(tuple);
        assert(moved);

        for (hsd::usize index = 0; index < tuple.to_value_span().size(); ++index)
        {
            assert(is_big(get_value<big>(tuple, index)));
        }
    }

    // Two arguments that both refer to the tuple, with the emplace moving the buffer.
    {
        hsd::variable_tuple<poisoning_allocator> tuple;
        tuple.push_back(make_big());
        tuple.push_back(hsd::u64{7});

        const bool moved = emplace_labelled_until_moved(tuple);
        assert(moved);

        assert(is_big(get_value<big>(tuple, 0)));
        assert(get_value<hsd::u64>(tuple, 1) == 7);

        for (hsd::usize index = 2; index < tuple.to_value_span().size(); ++index)
        {
            assert(is_big(get_value<labelled>(tuple, index).body));
            assert(get_value<labelled>(tuple, index).tag == 7);
        }
    }

    // An alias push that fits in the reserved buffer does not move it, and copies the value.
    {
        hsd::variable_tuple<poisoning_allocator> tuple;
        tuple.reserve(64);
        tuple.push_back(hsd::u64{5});

        const hsd::uchar* before = buffer_address(tuple);
        tuple.push_back(get_value<hsd::u64>(tuple, 0));

        assert(buffer_address(tuple) == before);
        assert(get_value<hsd::u64>(tuple, 1) == 5);
    }

    return 0;
}
