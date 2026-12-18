#include <cassert>

#include <Containers/VarTuple.hpp>

// shrink_to_fit moves the bytes only when the buffer can get a smaller capacity.
// Five one-byte values grow the buffer to a capacity of 8. Rounding 5 up gives 8
// again, so shrink_to_fit must leave the bytes where they are.
int main()
{
    hsd::variable_tuple<> tuple;

    for (hsd::usize i = 0; i < 5; ++i)
    {
        tuple.push_back(static_cast<hsd::uchar>(i + 1));
    }

    hsd::uchar* const first = &tuple[0].value_if<hsd::uchar>().unwrap().get();
    tuple.shrink_to_fit();
    assert(&tuple[0].value_if<hsd::uchar>().unwrap().get() == first);

    for (hsd::usize i = 0; i < 5; ++i)
    {
        assert(tuple[i].value_if<hsd::uchar>().unwrap().get() == static_cast<hsd::uchar>(i + 1));
    }

    // Three values round up to a capacity of 4, below 8, so shrink_to_fit must move the
    // bytes. The values must still read back in order.
    tuple.pop_back();
    tuple.pop_back();

    hsd::uchar* const before_move = &tuple[0].value_if<hsd::uchar>().unwrap().get();
    tuple.shrink_to_fit();
    assert(&tuple[0].value_if<hsd::uchar>().unwrap().get() != before_move);

    for (hsd::usize i = 0; i < 3; ++i)
    {
        assert(tuple[i].value_if<hsd::uchar>().unwrap().get() == static_cast<hsd::uchar>(i + 1));
    }

    return 0;
}
