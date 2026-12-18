#include <cassert>
#include <cstdlib>
#include <cstring>

#include <Containers/VarTuple.hpp>

// Regression test for values that need more alignment than the buffer's address
// guarantees. The allocator below returns byte storage 8 bytes past a 16-byte boundary
// on every other call. The allocator contract allows that for a byte type, which needs
// only 1-byte alignment. The tuple's byte buffer must not ask for byte storage. It asks
// for `storage_unit`, which is aligned to the buffer's storage alignment. If it ever asked
// for byte storage, its blocks would be misaligned and the checks below would fail. Every
// growth, copy and shrink builds a new buffer, so each one is checked here.
namespace
{
    // A value type that needs 16-byte alignment.
    struct alignas(16) wide
    {
        hsd::u64 lo;
        hsd::u64 hi;
    };

    // Returns byte storage 8 bytes past a 16-byte boundary on every other call. Storage for
    // other types starts on a 16-byte boundary. The original block address is stored just
    // before the returned address, so deallocate can free it.
    struct skewed_allocator
    {
        static inline hsd::usize byte_calls = 0;

        template <typename T>
        auto allocate(hsd::usize size) -> hsd::result<T*, hsd::runtime_error>
        {
            hsd::usize shift = 0;

            if constexpr (alignof(T) == 1)
            {
                shift = (byte_calls++ % 2) * 8;
            }

            auto* raw = static_cast<hsd::uchar*>(std::malloc(sizeof(T) * size + 32));
            assert(raw != nullptr);
            // The skew below and the 16-byte storage checks assume malloc returns 16-byte
            // aligned memory, which holds on 64-bit targets.
            assert(reinterpret_cast<hsd::usize>(raw) % 16 == 0);
            hsd::uchar* user = raw + 16 + shift;
            std::memcpy(user - sizeof(void*), &raw, sizeof(void*));
            return reinterpret_cast<T*>(user);
        }

        template <typename T>
        auto deallocate(T* ptr, hsd::usize) -> hsd::option_err<hsd::runtime_error>
        {
            if (ptr == nullptr)
            {
                return {};
            }

            void* raw = nullptr;
            std::memcpy(&raw, reinterpret_cast<hsd::uchar*>(ptr) - sizeof(void*), sizeof(void*));
            std::free(raw);
            return {};
        }
    };

    // The fixture has to behave as described: byte storage is misaligned on some calls,
    // and storage for `wide` is always aligned. Otherwise the checks below prove nothing.
    void check_fixture()
    {
        skewed_allocator alloc;
        bool misaligned_bytes = false;

        for (hsd::usize round = 0; round < 4; ++round)
        {
            hsd::uchar* bytes = alloc.template allocate<hsd::uchar>(16).unwrap();
            misaligned_bytes = misaligned_bytes || reinterpret_cast<hsd::usize>(bytes) % 16 != 0;
            alloc.deallocate(bytes, 16).unwrap();

            wide* values = alloc.template allocate<wide>(1).unwrap();
            assert(reinterpret_cast<hsd::usize>(values) % alignof(wide) == 0);
            alloc.deallocate(values, 1).unwrap();
        }

        assert(misaligned_bytes);
    }

    // The first value of every tuple here is a `wide` with known contents.
    template <typename Tuple>
    void expect_wide_aligned(Tuple& tuple)
    {
        auto& value = tuple[0].template value_if<wide>().unwrap().get();
        assert(reinterpret_cast<hsd::usize>(&value) % alignof(wide) == 0);
        assert(value.lo == 1 && value.hi == 2);
    }

    // Pushes single bytes, so the buffer grows many times, and checks after each push.
    template <typename Allocator>
    void check_growth()
    {
        hsd::variable_tuple<Allocator> tuple;
        tuple.push_back(wide{1, 2});

        for (hsd::usize step = 0; step < 300; ++step)
        {
            tuple.push_back(hsd::u8{7});
            expect_wide_aligned(tuple);
        }
    }

    // A copy builds its own buffer, at an address that may differ from the source's.
    template <typename Allocator>
    void check_copy()
    {
        hsd::variable_tuple<Allocator> source;
        source.push_back(wide{1, 2});
        source.push_back(hsd::u8{7});

        for (hsd::usize round = 0; round < 4; ++round)
        {
            hsd::variable_tuple<Allocator> copy{source};
            expect_wide_aligned(copy);
        }
    }

    // Shrinking to fit builds a new buffer as well. Several rounds give several buffer addresses.
    template <typename Allocator>
    void check_shrink()
    {
        hsd::variable_tuple<Allocator> tuple;
        tuple.push_back(wide{1, 2});

        for (hsd::usize step = 0; step < 40; ++step)
        {
            tuple.push_back(hsd::u8{7});

            if (step % 3 == 0)
            {
                tuple.shrink_to_fit();
                expect_wide_aligned(tuple);
            }
        }
    }
}

int main()
{
    check_fixture();
    check_growth<hsd::allocator>();
    check_growth<skewed_allocator>();
    check_copy<hsd::allocator>();
    check_copy<skewed_allocator>();
    check_shrink<hsd::allocator>();
    check_shrink<skewed_allocator>();
    return 0;
}
