#include <cassert>

#include <Containers/VarTuple.hpp>
#include <type_traits>

// Tests for the allocator template parameter of variable_tuple: the storage and the
// values go through the allocator, copies and moves keep track of it, every block that
// was allocated is released again, and the construct and destroy hooks run for each value.
namespace
{
    // Counts allocations and releases through the counters it points at. Null pointers
    // and empty requests are not counted, as they are not real heap traffic. The hook
    // counters are plain members, so they live in the allocator object that the tuple holds.
    struct hooked_allocator
    {
        int* allocations;
        int* releases;
        int constructions = 0;
        int destructions = 0;

        template <typename T>
        auto allocate(hsd::usize size)
        {
            if (size != 0)
            {
                ++*allocations;
            }

            return hsd::allocator::allocate<T>(size);
        }

        template <typename T>
        auto deallocate(T* ptr, hsd::usize size)
        {
            if (ptr != nullptr)
            {
                ++*releases;
            }

            return hsd::allocator::deallocate(ptr, size);
        }
    };

    // Values with this tag are counted by the hooks. Storage types such as bytes and
    // handles are not, so the counts only see the values of the tuple.
    template <typename T>
    concept hook_tracked = requires { typename T::hook_tag; };

    // Counts live objects, so a test can check that every value is destroyed exactly once.
    struct tracked
    {
        using hook_tag = void;
        static inline int live = 0;
        hsd::i32 value = 0;

        explicit tracked(hsd::i32 v) : value{v}
        {
            ++live;
        }

        tracked(const tracked& other) : value{other.value}
        {
            ++live;
        }

        tracked(tracked&& other) : value{other.value}
        {
            ++live;
        }

        ~tracked()
        {
            --live;
        }
    };

    // Counts allocations and releases through pointers, with default hooks.
    struct counting_allocator
    {
        int* allocations;
        int* releases;

        template <typename T>
        auto allocate(hsd::usize size)
        {
            if (size != 0)
            {
                ++*allocations;
            }

            return hsd::allocator::allocate<T>(size);
        }

        template <typename T>
        auto deallocate(T* ptr, hsd::usize size)
        {
            if (ptr != nullptr)
            {
                ++*releases;
            }

            return hsd::allocator::deallocate(ptr, size);
        }

        friend bool operator==(const counting_allocator& lhs, const counting_allocator& rhs)
        {
            return lhs.allocations == rhs.allocations && lhs.releases == rhs.releases;
        }
    };

    template <typename T, typename Allocator>
    T& get_value(hsd::variable_tuple<Allocator>& tuple, hsd::usize index)
    {
        return tuple[index].template value_if<T>().unwrap().get();
    }
}

namespace hsd
{
    // Builds and destroys the values through the hooked allocator's counters. Other
    // types, such as the byte buffer and the handles, use the plain placement operations.
    template <typename T>
    struct allocator_traits<hooked_allocator, T>
    {
        using allocator_type = hooked_allocator;
        using value_type = T;

        static auto allocate(allocator_type& alloc, usize size)
        {
            return alloc.template allocate<value_type>(size);
        }

        static auto deallocate(allocator_type& alloc, value_type* ptr, usize size)
        {
            return alloc.deallocate(ptr, size);
        }

        template <typename... Args>
        static auto* construct(allocator_type& alloc, value_type* ptr, Args&&... args)
        {
            if constexpr (hook_tracked<T>)
            {
                ++alloc.constructions;
            }

            return construct_at(ptr, forward<Args>(args)...);
        }

        static void destroy(allocator_type& alloc, value_type* ptr)
        {
            if constexpr (hook_tracked<T>)
            {
                if (ptr != nullptr)
                {
                    ++alloc.destructions;
                }
            }

            if (ptr != nullptr)
            {
                ptr->~value_type();
            }
        }

        static allocator_type select_on_container_copy_construction(
            const allocator_type& alloc)
        {
            return alloc;
        }
    };
}

// The allocator constructor is explicit, so an allocator does not convert to a tuple.
static_assert(!std::is_convertible_v<hsd::allocator, hsd::variable_tuple<>>);

int main()
{
    int allocations = 0;
    int releases = 0;
    counting_allocator alloc{&allocations, &releases};

    // A default-constructed allocator is used when none is given.
    {
        hsd::variable_tuple<> plain;
        plain.push_back(hsd::u8{1});
        assert(get_value<hsd::u8>(plain, 0) == 1);
        assert(plain.get_allocator() == hsd::allocator{});
    }

    // An empty tuple keeps the allocator it was given.
    {
        hsd::variable_tuple<counting_allocator> empty{counting_allocator{nullptr, nullptr}};
        assert((empty.get_allocator() == counting_allocator{nullptr, nullptr}));
    }

    // Reserving and pushing allocate through the allocator, and destruction releases it.
    {
        hsd::variable_tuple<counting_allocator> tuple{alloc};
        assert(tuple.get_allocator() == alloc);

        tuple.reserve(64);
        assert(allocations > 0);

        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u64{2});
        assert(get_value<hsd::u8>(tuple, 0) == 1);
        assert(get_value<hsd::u64>(tuple, 1) == 2);
    }

    assert(allocations > 0);
    assert(allocations == releases);

    // A move hands over the storage without allocating. A copy allocates new storage
    // through the copied allocator.
    {
        hsd::variable_tuple<counting_allocator> source{alloc};
        source.push_back(hsd::u8{3});
        source.push_back(hsd::u64{4});

        int before_allocations = allocations;
        int before_releases = releases;

        hsd::variable_tuple<counting_allocator> moved{hsd::move(source)};
        assert(allocations == before_allocations);
        assert(releases == before_releases);
        assert(moved.get_allocator() == alloc);
        assert(get_value<hsd::u8>(moved, 0) == 3);
        assert(get_value<hsd::u64>(moved, 1) == 4);

        hsd::variable_tuple<counting_allocator> copy{moved};
        assert(allocations > before_allocations);
        assert(copy.get_allocator() == alloc);
        assert(get_value<hsd::u8>(copy, 0) == 3);
        assert(get_value<hsd::u64>(copy, 1) == 4);
    }

    assert(allocations == releases);

    // Erasing a value rebuilds the buffer in storage from the same allocator.
    {
        hsd::variable_tuple<counting_allocator> tuple{alloc};
        tuple.push_back(hsd::u8{1});
        tuple.push_back(hsd::u32{2});
        tuple.push_back(hsd::u8{3});
        tuple.push_back(hsd::u64{4});

        int before_allocations = allocations;

        auto pos = tuple.to_value_span().begin();
        ++pos;
        auto erased = tuple.erase(pos);
        assert(erased.is_ok());
        assert(allocations > before_allocations);
        assert(tuple.get_allocator() == alloc);
        assert(tuple.to_value_span().size() == 3);
        assert(get_value<hsd::u8>(tuple, 0) == 1);
        assert(get_value<hsd::u8>(tuple, 1) == 3);
        assert(get_value<hsd::u64>(tuple, 2) == 4);
    }

    assert(allocations == releases);

    // Move assignment takes over the storage and the allocator of the source.
    {
        int other_allocations = 0;
        int other_releases = 0;
        counting_allocator other_alloc{&other_allocations, &other_releases};

        {
            hsd::variable_tuple<counting_allocator> source{other_alloc};
            source.push_back(hsd::u32{9});

            hsd::variable_tuple<counting_allocator> target{alloc};
            target.push_back(hsd::u8{5});
            target = hsd::move(source);

            assert(target.get_allocator() == other_alloc);
            assert(get_value<hsd::u32>(target, 0) == 9);
        }

        assert(other_allocations == other_releases);
    }

    assert(allocations == releases);

    // The hooks build every value and destroy it once. Shrinking, copies, moves, erasure and
    // resizing go through the hooks as well, and the counts live in the tuple's own allocator.
    // This block does not grow the buffer, so growth hook counts are not checked here.
    {
        int hook_allocations = 0;
        int hook_releases = 0;
        hooked_allocator hooked{&hook_allocations, &hook_releases};

        {
            // Reserving first keeps the pushes from relocating values, so the counts are exact.
            hsd::variable_tuple<hooked_allocator> tuple{hooked};
            tuple.reserve(64);
            tuple.emplace_back<tracked>(1);
            tuple.emplace_back<tracked>(2);
            tuple.emplace_back<tracked>(3);
            assert(tracked::live == 3);
            assert(tuple.get_allocator().constructions == 3);
            assert(tuple.get_allocator().destructions == 0);

            // Relocating each value moves it: one construction and one destruction each.
            tuple.shrink_to_fit();
            assert(tuple.to_buffer_span().size() == 12);
            assert(tuple.get_allocator().constructions == 6);
            assert(tuple.get_allocator().destructions == 3);
            assert(tracked::live == 3);

            // pop_back destroys the last value.
            tuple.pop_back();
            assert(tracked::live == 2);
            assert(tuple.get_allocator().destructions == 4);

            // A copy builds its own values through the copied allocator. The source is unchanged.
            hsd::variable_tuple<hooked_allocator> copy{tuple};
            assert(tracked::live == 4);
            assert(copy.get_allocator().constructions == 8);
            assert(copy.get_allocator().destructions == 4);
            assert(tuple.get_allocator().constructions == 6);

            // A move builds and destroys nothing, and the moved tuple keeps the counts.
            hsd::variable_tuple<hooked_allocator> moved{hsd::move(tuple)};
            assert(tracked::live == 4);
            assert(moved.get_allocator().constructions == 6);
            assert(moved.get_allocator().destructions == 4);

            // Erasing the first value destroys it and relocates the survivor.
            auto first = moved.to_value_span().begin();
            auto erased = moved.erase(first);
            assert(erased.is_ok());
            assert(tracked::live == 3);
            assert(get_value<tracked>(moved, 0).value == 2);
            assert(moved.get_allocator().constructions == 7);
            assert(moved.get_allocator().destructions == 6);

            // Resizing to zero destroys the value that is left.
            moved.resize(0);
            assert(tracked::live == 2);
            assert(moved.get_allocator().destructions == 7);

            moved.clear();
            assert(tracked::live == 2);
        }

        assert(tracked::live == 0);
        assert(hook_allocations == hook_releases);
    }

    // Move assignment destroys the target's values through the target's allocator, then
    // takes over the source's allocator, along with the source's values.
    {
        int first_allocations = 0;
        int first_releases = 0;
        int second_allocations = 0;
        int second_releases = 0;
        hooked_allocator first_alloc{&first_allocations, &first_releases};
        hooked_allocator second_alloc{&second_allocations, &second_releases};

        {
            hsd::variable_tuple<hooked_allocator> target{first_alloc};
            target.reserve(64);
            target.emplace_back<tracked>(1);
            target.emplace_back<tracked>(2);

            hsd::variable_tuple<hooked_allocator> source{second_alloc};
            source.emplace_back<tracked>(3);

            target = hsd::move(source);
            assert(tracked::live == 1);
            assert(target.get_allocator().constructions == 1);
            assert(get_value<tracked>(target, 0).value == 3);

            // The two values that the target held were destroyed through its own allocator,
            // which now belongs to the source.
            assert(source.get_allocator().destructions == 2);
        }

        assert(first_allocations == first_releases);
        assert(second_allocations == second_releases);

        assert(tracked::live == 0);
    }

    return 0;
}
