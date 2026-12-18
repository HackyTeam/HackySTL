#include <Wrappers/Any.hpp>

#include "AnyCrossTuTypes.hpp"

// Functions that AnyCrossTuTest.cpp calls. They build, read, copy and replace values in
// this translation unit, so the test covers type identity across the two units.
namespace any_cross
{
    hsd::any<> make_in_support_unit()
    {
        return hsd::any<>{41};
    }

    hsd::any<> make_large_in_support_unit()
    {
        large value{};
        value.values[0] = 99;
        return hsd::any<>{value};
    }

    bool support_unit_holds_int(const hsd::any<>& value)
    {
        return value.holds_type<int>();
    }

    int support_unit_int_value(const hsd::any<>& value)
    {
        const int* stored = value.cast_if<int>();
        return stored != nullptr ? *stored : -1;
    }

    bool support_unit_holds_large(const hsd::any<>& value)
    {
        return value.holds_type<large>();
    }

    long support_unit_large_first(const hsd::any<>& value)
    {
        const large* stored = value.cast_if<large>();
        return stored != nullptr ? stored->values[0] : -1;
    }

    void support_unit_emplace_int(hsd::any<>& value, int number)
    {
        value.emplace<int>(number);
    }

    hsd::any<> copy_in_support_unit(const hsd::any<>& value)
    {
        return value;
    }
}
