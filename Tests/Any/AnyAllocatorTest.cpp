#include <Wrappers/Any.hpp>
#include <cassert>
#include <type_traits>

// Allocator that counts its heap traffic through the counters it points at,
// so each test can see which `any` operations reach the allocator.
struct counting_allocator
{
    int* allocations;
    int* releases;

    template <typename T>
    auto allocate(hsd::usize size)
    {
        ++*allocations;
        return hsd::allocator::allocate<T>(size);
    }

    template <typename T>
    auto deallocate(T* ptr, hsd::usize size)
    {
        ++*releases;
        return hsd::allocator::deallocate(ptr, size);
    }

    friend bool operator==(const counting_allocator& lhs, const counting_allocator& rhs)
    {
        return lhs.allocations == rhs.allocations && lhs.releases == rhs.releases;
    }
};

// Too large for the inline buffer, so the value lives in a block from the allocator.
struct Large
{
    long values[12];
};

// Allocator whose construct and destroy hooks count the values they build and destroy.
struct hooked_allocator
{
    int* constructions;
    int* destructions;

    template <typename T>
    auto allocate(hsd::usize size)
    {
        return hsd::allocator::allocate<T>(size);
    }

    template <typename T>
    auto deallocate(T* ptr, hsd::usize size)
    {
        return hsd::allocator::deallocate(ptr, size);
    }
};

namespace hsd
{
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
            ++*alloc.constructions;
            return construct_at(ptr, forward<Args>(args)...);
        }

        static void destroy(allocator_type& alloc, value_type* ptr)
        {
            ++*alloc.destructions;
            ptr->~value_type();
        }

        static allocator_type select_on_container_copy_construction(
            const allocator_type& alloc)
        {
            return alloc;
        }
    };
}

// The allocator constructor is explicit, and copy-initialization from an allocator must not
// store the allocator as the held value.
static_assert(!std::is_convertible_v<counting_allocator, hsd::any<counting_allocator>>);

int main()
{
    int allocations = 0;
    int releases = 0;
    counting_allocator alloc{&allocations, &releases};

    {
        // A small value stays inline and never reaches the allocator.
        hsd::any<counting_allocator> small{41, alloc};
        assert(small.get_allocator() == alloc);
        assert(small.holds_type<int>());
        assert(allocations == 0 && releases == 0);
    }

    assert(allocations == 0 && releases == 0);

    {
        Large source{};
        source.values[0] = 7;

        hsd::any<counting_allocator> value{source, alloc};
        assert(allocations == 1);
        assert(releases == 0);

        // A copy keeps the source allocator and allocates its own block.
        hsd::any<counting_allocator> copy{value};
        assert(copy.get_allocator() == alloc);
        assert(allocations == 2);
        assert(copy.cast_if<Large>()->values[0] == 7);

        // A move transfers the block and does not allocate.
        hsd::any<counting_allocator> moved{hsd::move(copy)};
        assert(allocations == 2 && releases == 0);
        assert(!copy.has_value());
        assert(moved.cast_if<Large>()->values[0] == 7);

        // Reset releases the block through the allocator.
        moved.reset();
        assert(releases == 1);
    }

    // The last live heap block is released when `value` goes out of scope.
    assert(allocations == 2);
    assert(releases == 2);

    {
        Large first_source{};
        first_source.values[0] = 1;
        Large second_source{};
        second_source.values[0] = 2;

        int first_allocations = 0;
        int first_releases = 0;
        int second_allocations = 0;
        int second_releases = 0;
        counting_allocator first_alloc{&first_allocations, &first_releases};
        counting_allocator second_alloc{&second_allocations, &second_releases};

        hsd::any<counting_allocator> first{first_source, first_alloc};
        hsd::any<counting_allocator> second{second_source, second_alloc};

        // A swap exchanges the allocators along with the values.
        first.swap(second);
        assert(first.get_allocator() == second_alloc);
        assert(second.get_allocator() == first_alloc);
        assert(first.cast_if<Large>()->values[0] == 2);
        assert(second.cast_if<Large>()->values[0] == 1);
    }

    {
        Large source{};
        source.values[0] = 3;

        int local_allocations = 0;
        int local_releases = 0;
        counting_allocator local_alloc{&local_allocations, &local_releases};

        hsd::any<counting_allocator> value{source, local_alloc};
        assert(local_allocations == 1);

        // `emplace` builds the new block before it releases the old one.
        value.emplace<Large>();
        assert(local_allocations == 2);
        assert(local_releases == 1);
        assert(value.get_allocator() == local_alloc);
        assert(value.cast_if<Large>()->values[0] == 0);
    }

    {
        // A default-constructed allocator works with the default constructor.
        hsd::any<counting_allocator> empty;
        assert(!empty.has_value());
        assert((empty.get_allocator() == counting_allocator{nullptr, nullptr}));
    }

    {
        // Inline values move through the construct and destroy hooks: one construction
        // builds the new value and one destruction ends the old one.
        int constructions = 0;
        int destructions = 0;
        hooked_allocator hooked{&constructions, &destructions};

        hsd::any<hooked_allocator> small{41, hooked};
        assert(constructions == 1 && destructions == 0);

        hsd::any<hooked_allocator> small_moved{hsd::move(small)};
        assert(constructions == 2 && destructions == 1);
        assert(!small.has_value());
        assert(*small_moved.cast_if<int>() == 41);

        // A heap-held value keeps its block when it moves, so the move runs no hooks.
        Large source{};
        source.values[0] = 9;
        hsd::any<hooked_allocator> large{source, hooked};
        assert(constructions == 3 && destructions == 1);

        hsd::any<hooked_allocator> large_moved{hsd::move(large)};
        assert(constructions == 3 && destructions == 1);
        assert(large_moved.cast_if<Large>()->values[0] == 9);
    }

    return 0;
}
