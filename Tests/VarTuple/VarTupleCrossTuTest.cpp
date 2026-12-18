#include <cassert>

#include <Containers/VarTuple.hpp>

#include "VarTupleCrossTuTypes.hpp"

// Tests that a variable_tuple built in one translation unit is read, copied, relocated and
// destroyed correctly in the other. The per-type table is inline, so both units agree on
// which type a value has. VarTupleCrossTuSupport.cpp is linked into this test.
namespace vt_cross
{
    hsd::variable_tuple<> build_in_support_unit();
    void append_u16_in_support_unit(hsd::variable_tuple<>& tuple, hsd::u16 value);
    void append_tracked_in_support_unit(hsd::variable_tuple<>& tuple, hsd::i32 value);
    bool support_unit_has_u32(const hsd::variable_tuple<>& tuple, hsd::usize index);
    bool support_unit_has_tracked(
        const hsd::variable_tuple<>& tuple, hsd::usize index, hsd::i32 expected);
    bool support_unit_has_twin(const hsd::variable_tuple<>& tuple, hsd::usize index);
    hsd::variable_tuple<> copy_in_support_unit(const hsd::variable_tuple<>& source);
    void pop_back_in_support_unit(hsd::variable_tuple<>& tuple);
}

int main()
{
    // A value built here is recognised by the other unit, and only as its own type.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u32{3});
        assert(vt_cross::support_unit_has_u32(tuple, 0));
        assert(!vt_cross::support_unit_has_twin(tuple, 0));

        tuple.push_back(hsd::u64{4});
        assert(!vt_cross::support_unit_has_u32(tuple, 1));
    }

    // A value built in the other unit is recognised here, with its type and value.
    {
        hsd::variable_tuple<> tuple = vt_cross::build_in_support_unit();
        assert(tuple.to_value_span().size() == 2);

        assert(tuple[0].value_if<hsd::u32>().is_ok());
        assert(tuple[0].value_if<hsd::u32>().unwrap().get() == 7);
        assert(!tuple[0].value_if<hsd::i32>().is_ok());
        assert(!tuple[0].value_if<vt_cross::tracked>().is_ok());

        assert(tuple[1].value_if<vt_cross::tracked>().is_ok());
        assert(tuple[1].value_if<vt_cross::tracked>().unwrap().get().value == 11);
        assert(!tuple[1].value_if<vt_cross::twin>().is_ok());
        assert(vt_cross::tracked::live == 1);
    }
    assert(vt_cross::tracked::live == 0);

    // Values from both units share one buffer, with offsets aligned for their types.
    {
        hsd::variable_tuple<> tuple;
        tuple.push_back(hsd::u8{1});
        vt_cross::append_u16_in_support_unit(tuple, 2);
        tuple.push_back(hsd::u32{3});
        vt_cross::append_tracked_in_support_unit(tuple, 4);

        assert(tuple[0].offset_at() == 0);
        assert(tuple[1].offset_at() == 2);
        assert(tuple[2].offset_at() == 4);
        assert(tuple[3].offset_at() == 8);

        assert(tuple[1].value_if<hsd::u16>().unwrap().get() == 2);
        assert(tuple[2].value_if<hsd::u32>().unwrap().get() == 3);
        assert(vt_cross::support_unit_has_tracked(tuple, 3, 4));
    }
    assert(vt_cross::tracked::live == 0);

    // Relocating a value that the other unit built keeps it readable there and here.
    {
        hsd::variable_tuple<> tuple = vt_cross::build_in_support_unit();
        tuple.reserve(4096);
        assert(vt_cross::support_unit_has_u32(tuple, 0));
        assert(vt_cross::support_unit_has_tracked(tuple, 1, 11));
        assert(tuple[1].value_if<vt_cross::tracked>().unwrap().get().value == 11);
    }
    assert(vt_cross::tracked::live == 0);

    // A copy made in either unit is readable in the other, and the two own separate storage.
    {
        hsd::variable_tuple<> source;
        source.emplace_back<vt_cross::tracked>(5);

        hsd::variable_tuple<> copy = vt_cross::copy_in_support_unit(source);
        assert(vt_cross::tracked::live == 2);
        assert(vt_cross::support_unit_has_tracked(copy, 0, 5));
        assert(&copy[0].value_if<vt_cross::tracked>().unwrap().get()
            != &source[0].value_if<vt_cross::tracked>().unwrap().get());

        hsd::variable_tuple<> local{copy};
        assert(local[0].value_if<vt_cross::tracked>().unwrap().get().value == 5);
        assert(vt_cross::support_unit_has_tracked(local, 0, 5));
    }
    assert(vt_cross::tracked::live == 0);

    // A value built here is destroyed by its handle's stored table, which the other unit
    // built from the same inline constexpr definition.
    {
        hsd::variable_tuple<> tuple;
        vt_cross::append_tracked_in_support_unit(tuple, 1);
        vt_cross::append_tracked_in_support_unit(tuple, 2);
        assert(vt_cross::tracked::live == 2);

        vt_cross::pop_back_in_support_unit(tuple);
        assert(vt_cross::tracked::live == 1);
        assert(vt_cross::support_unit_has_tracked(tuple, 0, 1));
    }
    assert(vt_cross::tracked::live == 0);

    return 0;
}
