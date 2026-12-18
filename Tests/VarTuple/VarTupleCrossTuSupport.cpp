#include <Containers/VarTuple.hpp>

#include "VarTupleCrossTuTypes.hpp"

// Functions that VarTupleCrossTuTest.cpp calls. They build, read, copy and destroy values
// in this translation unit, so the test covers type identity across the two units.
namespace vt_cross
{
    hsd::variable_tuple<> build_in_support_unit()
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u32{7});
        tuple.emplace_back<tracked>(11);
        return tuple;
    }

    void append_u16_in_support_unit(hsd::variable_tuple<>& tuple, hsd::u16 value)
    {
        tuple.push_back(value);
    }

    void append_tracked_in_support_unit(hsd::variable_tuple<>& tuple, hsd::i32 value)
    {
        tuple.emplace_back<tracked>(value);
    }

    bool support_unit_has_u32(const hsd::variable_tuple<>& tuple, hsd::usize index)
    {
        return tuple[index].value_if<hsd::u32>().is_ok();
    }

    bool support_unit_has_tracked(
        const hsd::variable_tuple<>& tuple, hsd::usize index, hsd::i32 expected)
    {
        auto value = tuple[index].value_if<tracked>();
        return value.is_ok() && value.unwrap().get().value == expected;
    }

    bool support_unit_has_twin(const hsd::variable_tuple<>& tuple, hsd::usize index)
    {
        return tuple[index].value_if<twin>().is_ok();
    }

    hsd::variable_tuple<> copy_in_support_unit(const hsd::variable_tuple<>& source)
    {
        return hsd::variable_tuple<>{source};
    }

    void pop_back_in_support_unit(hsd::variable_tuple<>& tuple)
    {
        tuple.pop_back();
    }
}
