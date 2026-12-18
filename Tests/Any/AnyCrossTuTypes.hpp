#pragma once

// Types shared by AnyCrossTuTest.cpp and AnyCrossTuSupport.cpp. Both units include this
// header, so both see the same type.

namespace any_cross
{
    // Too large for the inline buffer of `any`, so a value of this type lives on the heap.
    struct large
    {
        long values[12];
    };
}
