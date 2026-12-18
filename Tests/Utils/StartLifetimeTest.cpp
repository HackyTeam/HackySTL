#include <Base/Utility.hpp>
#include <cassert>

// An aggregate with no constructor, so starting its lifetime is the only setup it needs.
struct pair_of_ints
{
    int first;
    int second;
};

static_assert(noexcept(hsd::start_lifetime_as<pair_of_ints>(static_cast<void*>(nullptr))));
static_assert(noexcept(hsd::start_lifetime_as_array<int>(static_cast<void*>(nullptr), 0)));

int main()
{
    // Storage with the size and alignment of one pair_of_ints.
    alignas(pair_of_ints) hsd::uchar storage[sizeof(pair_of_ints)]{};

    pair_of_ints* pair = hsd::start_lifetime_as<pair_of_ints>(storage);
    assert(static_cast<void*>(pair) == static_cast<void*>(storage));
    pair->first = 3;
    pair->second = 4;
    assert(pair->first == 3 && pair->second == 4);

    // The const, volatile and const volatile overloads return the matching qualified pointer.
    const void* const_storage = storage;
    const pair_of_ints* const_pair = hsd::start_lifetime_as<pair_of_ints>(const_storage);
    assert(const_pair->second == 4);

    volatile void* volatile_storage = storage;
    volatile pair_of_ints* volatile_pair = hsd::start_lifetime_as<pair_of_ints>(volatile_storage);
    volatile_pair->first = 5;

    const volatile void* cv_storage = storage;
    const volatile pair_of_ints* cv_pair = hsd::start_lifetime_as<pair_of_ints>(cv_storage);
    assert(cv_pair->first == 5);

    // An array of ints starts as one call, and the elements read back what was written.
    alignas(int) hsd::uchar raw[4 * sizeof(int)]{};
    int* values = hsd::start_lifetime_as_array<int>(raw, 4);
    assert(static_cast<void*>(values) == static_cast<void*>(raw));
    for (int i = 0; i < 4; ++i)
    {
        values[i] = i * 10;
    }
    assert(values[3] == 30);

    const int* const_values = hsd::start_lifetime_as_array<int>(static_cast<const void*>(raw), 4);
    assert(const_values[2] == 20);

    return 0;
}
