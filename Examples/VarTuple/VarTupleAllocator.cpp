// Title: Variable tuple with a custom allocator
// Level: Advanced
// Shows: a variable_tuple over a counting allocator, the construct and destroy hooks run for each value, copies that keep the allocator, moves that keep the values, and every block released once.

#include <Containers/VarTuple.hpp>
#include <Serialize/Io.hpp>

using namespace hsd::format_literals;

static const char* yes_no(bool value)
{
    return value ? "yes" : "no";
}

// A reading stored in the tuple. The allocator counts how often it is built and destroyed.
struct sensor_reading
{
    hsd::u16 sensor;
    hsd::f64 value;

    sensor_reading(hsd::u16 id, hsd::f64 measured)
        : sensor{id}, value{measured}
    {}
};

// The counters are shared through a pointer, so every copy of the allocator counts into the same tally.
struct tally
{
    int allocations = 0;
    int releases = 0;
    int constructions = 0;
    int destructions = 0;
};

// Forwards storage to hsd::allocator and counts the calls it receives.
struct counting_allocator
{
    tally* counts;

    template <typename T>
    auto allocate(hsd::usize size)
    {
        if (size != 0) ++counts->allocations;
        return hsd::allocator::allocate<T>(size);
    }

    template <typename T>
    auto deallocate(T* ptr, hsd::usize size)
    {
        if (ptr != nullptr) ++counts->releases;
        return hsd::allocator::deallocate(ptr, size);
    }
};

namespace hsd
{
    // The tuple builds and destroys each value through these hooks. The tuple's own bytes and
    // handles also pass through them, so only sensor readings are counted here.
    template <typename T>
    struct allocator_traits<counting_allocator, T>
    {
        using allocator_type = counting_allocator;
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
            if constexpr (IsSame<T, sensor_reading>)
            {
                ++alloc.counts->constructions;
            }

            return construct_at(ptr, forward<Args>(args)...);
        }

        static void destroy(allocator_type& alloc, value_type* ptr)
        {
            if constexpr (IsSame<T, sensor_reading>)
            {
                if (ptr != nullptr)
                {
                    ++alloc.counts->destructions;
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

int main()
{
    tally counts;

    {
        counting_allocator alloc{&counts};
        hsd::variable_tuple<counting_allocator> readings{alloc};

        // Reserving up front keeps the buffer from moving the readings while they are added.
        readings.reserve(256);
        readings.emplace_back<sensor_reading>(hsd::u16{1}, 20.5);
        readings.emplace_back<sensor_reading>(hsd::u16{2}, 21.0);
        readings.emplace_back<sensor_reading>(hsd::u16{3}, 19.5);
        hsd::println("built: values={} constructions={} destructions={}"_fmt,
            readings.to_value_span().size(), counts.constructions, counts.destructions);

        // A copy builds its own readings, through a copy of the same allocator.
        auto copy = readings;
        hsd::println("copied: values={} constructions={} shares counters={}"_fmt,
            copy.to_value_span().size(), counts.constructions,
            yes_no(copy.get_allocator().counts == readings.get_allocator().counts));

        // A move hands the readings over without building any.
        auto moved = hsd::move(copy);
        hsd::println("moved: copy values={} moved values={} constructions={}"_fmt,
            copy.to_value_span().size(), moved.to_value_span().size(), counts.constructions);

        // clear destroys each reading in the moved tuple.
        moved.clear();
        hsd::println("cleared: destructions={}"_fmt, counts.destructions);
    }

    // Leaving the scope destroys the remaining readings, and the buffers go back to the allocator.
    hsd::println("all released: constructions={} destructions={} balanced={}"_fmt,
        counts.constructions, counts.destructions,
        yes_no(counts.allocations == counts.releases));
    return 0;
}
