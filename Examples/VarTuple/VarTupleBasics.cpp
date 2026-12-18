// Title: Variable tuple basics
// Level: Basic
// Shows: values of different types stored back to back in one buffer, their offsets, checked reads by type, index checks, and removing values from the end.

#include <Containers/VarTuple.hpp>
#include <Serialize/Io.hpp>

using namespace hsd::format_literals;

static const char* yes_no(bool value)
{
    return value ? "yes" : "no";
}

int main()
{
    // Each value starts at the first offset its type allows, after the bytes before it.
    hsd::variable_tuple<> tuple;
    tuple.push_back(hsd::u8{1});
    tuple.push_back(hsd::u32{2});
    tuple.push_back(hsd::u16{3});

    hsd::println("values={} bytes={}"_fmt,
        tuple.to_value_span().size(), tuple.to_buffer_span().size());

    // The offset of each value is recorded with it. The u32 skips three bytes to start at 4.
    hsd::println("u8 at offset {}: {}"_fmt,
        tuple[0].offset_at(), static_cast<hsd::u32>(tuple[0].value_if<hsd::u8>().unwrap().get()));
    hsd::println("u32 at offset {}: {}"_fmt,
        tuple[1].offset_at(), tuple[1].value_if<hsd::u32>().unwrap().get());
    hsd::println("u16 at offset {}: {}"_fmt,
        tuple[2].offset_at(), tuple[2].value_if<hsd::u16>().unwrap().get());

    // A read names one type. Reading a value as another type is an error, never a misread number.
    auto as_u32 = tuple[1].value_if<hsd::u32>();
    auto as_i32 = tuple[1].value_if<hsd::i32>();
    hsd::println("read as u32: {}, read as i32: {}"_fmt,
        yes_no(as_u32.is_ok()), yes_no(as_i32.is_ok()));

    // at() checks the index. The third value exists, the fourth does not.
    hsd::println("at(2): {}, at(3): {}"_fmt,
        yes_no(tuple.at(2).is_ok()), yes_no(tuple.at(3).is_ok()));

    // pop_back removes the last value and the bytes it occupied.
    tuple.pop_back();
    hsd::println("after pop_back: values={} bytes={}"_fmt,
        tuple.to_value_span().size(), tuple.to_buffer_span().size());

    tuple.clear();
    hsd::println("after clear: values={} bytes={}"_fmt,
        tuple.to_value_span().size(), tuple.to_buffer_span().size());
    return 0;
}
