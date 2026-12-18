// Title: Event queue of mixed records
// Level: Intermediate
// Shows: events of three types in one queue, handled in order by the type each one holds, handled events removed with erase_for, and the offsets that the remaining events move to.

#include <Containers/VarTuple.hpp>
#include <Serialize/Io.hpp>

using namespace hsd::format_literals;

// Each kind of event has its own payload. The queue stores them back to back in one buffer.
struct key_press
{
    hsd::u8 code;
};

struct click
{
    hsd::i32 x;
    hsd::i32 y;
};

struct scroll
{
    hsd::f64 delta;
};

static const char* yes_no(bool value)
{
    return value ? "yes" : "no";
}

// Prints one event. The handler is chosen by the type the event holds.
static void handle(const hsd::value_wrapper<hsd::allocator>& event)
{
    auto key = event.value_if<key_press>();
    if (key.is_ok())
    {
        hsd::println("key {}"_fmt, static_cast<hsd::u32>(key.unwrap().get().code));
        return;
    }

    auto press = event.value_if<click>();
    if (press.is_ok())
    {
        hsd::println("click {} {}"_fmt, press.unwrap().get().x, press.unwrap().get().y);
        return;
    }

    auto turn = event.value_if<scroll>();
    if (turn.is_ok())
    {
        hsd::println("scroll {prec=1}"_fmt, turn.unwrap().get().delta);
    }
}

int main()
{
    hsd::variable_tuple<> queue;
    queue.emplace_back<key_press>(hsd::u8{7});
    queue.emplace_back<click>(10, 20);
    queue.emplace_back<scroll>(-1.5);
    queue.emplace_back<click>(30, 40);

    // The queue packs the events, with padding where a type needs it. The scroll
    // has an 8-byte alignment, so it starts at 16 after the key and the first click.
    hsd::println("queued {} events in {} bytes"_fmt,
        queue.to_value_span().size(), queue.to_buffer_span().size());

    for (auto position = queue.to_value_span().begin();
         position != queue.to_value_span().end(); ++position)
    {
        handle(*position);
    }

    // The first two events are handled, so remove them. The events after them move down,
    // and each one is realigned for its own type.
    auto first = queue.to_value_span().begin();
    auto third = queue.to_value_span().begin();
    ++third;
    ++third;
    auto after = queue.erase_for(first, third);
    hsd::println("erased handled events: ok={}"_fmt, yes_no(after.is_ok()));

    for (hsd::usize index = 0; index < queue.to_value_span().size(); ++index)
    {
        hsd::println("remaining {} at offset {}"_fmt, index, queue[index].offset_at());
    }
    hsd::println("remaining bytes: {}"_fmt, queue.to_buffer_span().size());

    // erase removes one event at a position from to_value_span().
    auto erased = queue.erase(queue.to_value_span().begin());
    hsd::println("erased scroll: ok={}"_fmt, yes_no(erased.is_ok()));
    hsd::println("events: {}, bytes: {}"_fmt,
        queue.to_value_span().size(), queue.to_buffer_span().size());
    handle(queue[0]);
    return 0;
}
