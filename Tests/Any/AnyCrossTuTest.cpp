#include <cassert>

#include <Wrappers/Any.hpp>

#include "AnyCrossTuTypes.hpp"

// Tests that an any built in one translation unit is checked, copied, moved and replaced
// correctly in the other. The per-type table is inline, so both units agree on which type
// a value holds. AnyCrossTuSupport.cpp is linked into this test.
namespace any_cross
{
    hsd::any<> make_in_support_unit();
    hsd::any<> make_large_in_support_unit();
    bool support_unit_holds_int(const hsd::any<>& value);
    int support_unit_int_value(const hsd::any<>& value);
    bool support_unit_holds_large(const hsd::any<>& value);
    long support_unit_large_first(const hsd::any<>& value);
    void support_unit_emplace_int(hsd::any<>& value, int number);
    hsd::any<> copy_in_support_unit(const hsd::any<>& value);
}

int main()
{
    // A value built here is recognised by the other unit, and only as its own type.
    {
        hsd::any<> value{41};
        assert(any_cross::support_unit_holds_int(value));
        assert(any_cross::support_unit_int_value(value) == 41);
        assert(!any_cross::support_unit_holds_large(value));

        hsd::any<> other{1L};
        assert(!any_cross::support_unit_holds_int(other));
    }

    // A value built in the other unit is recognised here.
    {
        hsd::any<> value = any_cross::make_in_support_unit();
        assert(value.holds_type<int>());
        assert(!value.holds_type<long>());
        assert(value.cast_if<int>() != nullptr);
        assert(*value.cast_if<int>() == 41);
        assert(value.cast_to<int>().is_ok());
        assert(value.cast_to<int>().unwrap().get() == 41);
        assert(!value.cast_to<any_cross::large>().is_ok());
    }

    // A heap-held value crosses units, and copies and moves keep it intact.
    {
        hsd::any<> value = any_cross::make_large_in_support_unit();
        assert(value.holds_type<any_cross::large>());
        assert(any_cross::support_unit_holds_large(value));
        assert(any_cross::support_unit_large_first(value) == 99);

        hsd::any<> copy{value};
        assert(any_cross::support_unit_large_first(copy) == 99);

        hsd::any<> moved{hsd::move(copy)};
        assert(!copy.has_value());
        assert(any_cross::support_unit_holds_large(moved));
        assert(any_cross::support_unit_large_first(moved) == 99);
    }

    // A copy made in the other unit is readable here, and a value replaced in the other
    // unit is seen with its new type.
    {
        hsd::any<> value{2L};
        hsd::any<> copy = any_cross::copy_in_support_unit(value);
        assert(copy.holds_type<long>());
        assert(!copy.holds_type<int>());

        any_cross::support_unit_emplace_int(value, 5);
        assert(value.holds_type<int>());
        assert(!value.holds_type<long>());
        assert(any_cross::support_unit_int_value(value) == 5);
        assert(copy.holds_type<long>());
    }

    return 0;
}
