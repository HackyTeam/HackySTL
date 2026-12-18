#include <Base/Utility.hpp>
#include <Containers/Deque.hpp>
#include <bit>
#include <cassert>

// pow2_ceil returns the smallest power of two not below its argument, and at least one.
static_assert(hsd::pow2_ceil(0) == 1);
static_assert(hsd::pow2_ceil(1) == 1);
static_assert(hsd::pow2_ceil(4) == 4);
static_assert(hsd::pow2_ceil(5) == 8);

int main()
{
    // Every value up to 4096 matches std::bit_ceil, including zero and each power of two.
    for (hsd::usize value = 0; value <= 4096; ++value)
    {
        assert(hsd::pow2_ceil(value) == std::bit_ceil(value));
    }

    // A power of two stays put, and one more rounds up to the next power.
    for (int bit = 0; bit < 63; ++bit)
    {
        const hsd::usize power = static_cast<hsd::usize>(1) << bit;
        assert(hsd::pow2_ceil(power) == power);
        assert(hsd::pow2_ceil(power + 1) == power * 2);
    }

    // The next power of two above 2^63 does not fit in usize, so the value comes back unchanged.
    const hsd::usize top_bit = static_cast<hsd::usize>(1) << 63;
    assert(hsd::pow2_ceil(top_bit) == top_bit);
    assert(hsd::pow2_ceil(top_bit + 1) == top_bit + 1);
    assert(hsd::pow2_ceil(~static_cast<hsd::usize>(0)) == ~static_cast<hsd::usize>(0));

    // Deque rounds its initial capacity with pow2_ceil, so a one-element deque now starts with
    // capacity one. Growing and wrapping must still keep the values in order from that size.
    int seed[1] = {7};
    hsd::deque<int> deque_one{seed};
    deque_one.push_back(8);
    deque_one.push_front(6);
    assert(deque_one.size() == 3);
    assert(deque_one[0] == 6 && deque_one[1] == 7 && deque_one[2] == 8);

    deque_one.pop_front();
    deque_one.push_back(9);
    assert(deque_one.size() == 3);
    assert(deque_one[0] == 7 && deque_one[1] == 8 && deque_one[2] == 9);

    return 0;
}
