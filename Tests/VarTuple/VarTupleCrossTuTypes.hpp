#pragma once

// Types shared by VarTupleCrossTuTest.cpp and VarTupleCrossTuSupport.cpp. Both units
// include this header, so both see the same types and the same live counter.

#include <Base/Types.hpp>

namespace vt_cross
{
    // Counts live objects, so each unit can check the construction and destruction the other did.
    struct tracked
    {
        static inline int live = 0;
        hsd::i32 value = 0;

        explicit tracked(hsd::i32 v) : value{v}
        {
            ++live;
        }

        tracked(const tracked& other) : value{other.value}
        {
            ++live;
        }

        tracked(tracked&& other) : value{other.value}
        {
            ++live;
        }

        ~tracked()
        {
            --live;
        }
    };

    // Has the same layout as `tracked`, so the units must still tell the two apart.
    struct twin
    {
        hsd::i32 value;
    };
}
