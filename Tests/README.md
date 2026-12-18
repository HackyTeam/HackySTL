# Test Suite

CTest discovers each test executable from a `.cpp` file under `Tests/`. The
target name is `hackystl_test_` followed by the source path relative to `Tests/`,
with `/` replaced by `_` and `.cpp` removed. `DefaultArg/extern_impl.cpp` is linked into `DefaultArg/defaultarg.cpp`,
`VarTuple/VarTupleCrossTuSupport.cpp` into `VarTuple/VarTupleCrossTuTest.cpp`, and `Any/AnyCrossTuSupport.cpp` into `Any/AnyCrossTuTest.cpp`, as support code. They are not separate test targets.
The `*Types.hpp` headers beside the cross-unit tests are included by both units and are not tests either.

## Build and Run

From the repository root:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Run one target by building it and selecting its exact CTest name:

```sh
cmake --build build --target hackystl_test_Problems_RoutePlannerTest
ctest --test-dir build -R '^hackystl_test_Problems_RoutePlannerTest$' --output-on-failure
```

Problem scenarios also have the `problems` label and can be selected with
`ctest --test-dir build -L problems --output-on-failure`.

Sanitizer runs and Clang builds are described in the
[root README](../README.md#testing-with-sanitizers).

## Profiling

The profiling executable reports median nanoseconds per operation and the
sample range after two warmups and eleven measurements. 

Paired HackySTL and standard-library workloads alternate which implementation 
runs first, reducing systematic order bias. 

The map, deque, and string-view benchmarks use runtime-seeded inputs and separate 
insertion, lookup, traversal, hit, and miss cases. 

A pre-reserved HackySTL deque insertion case distinguishes capacity
growth from per-element insertion cost; map insertion is also measured with
both implementations pre-reserved. 

Prepared-state measurements exclude container setup and teardown from the timed 
insertion loop; lookup and traversal fixtures are initialized during warmup. 

Scalar checksum constraints in remaining workloads keep loop results observable 
without a memory clobber on every iteration; ownership workloads also preserve 
allocations so the compiler cannot elide standard-library new/delete pairs. 

It covers dynamic and fixed containers (vector, deque, list, forward-list, 
string, unordered map, arrays, bitset, span, and string view), sorting and 
range pipelines, type-erased and ownership wrappers, tuple/variant access, 
random generation, math, JSON parsing, and Unicode conversion.

Operations with standard-library counterparts run side by side and verify
matching checksums; HackySTL-only operations report their own checksums.

Timings are informational, not pass/fail thresholds, and should be compared
using the same machine. The sample range shows observed run-to-run spread but
is not a confidence interval; CPU scheduling, frequency scaling, 
and other system activity still affect results. 

`ns/op` is normalized by each workload's declared count, which can be an 
element or iteration unit rather than one primitive operation; compare the 
paired implementations within each workload.

This target always uses optimization (`-O3`, or `/O2` with MSVC) and omits 
sanitizers, regardless of the main build type.

Filesystem/network timings are omitted because they depend on external state
and services; compile-time-only features have no runtime workload. Profiling
tests are excluded from normal CTest runs.

```sh
cmake --build build --target hackystl_test_Profiling_LibraryProfile
./build/tests/hackystl_test_Profiling_LibraryProfile
```

## Fixtures and Manual Examples

`Io/IoTest.cpp` runs through a CMake wrapper: `Io/IoTest.input` is supplied as
stdin, `Io/test.txt` is copied to `build/io_test/`, and the test runs from that
build directory. The source fixtures remain unchanged.

The HTTP server and TCP/UDP client/server examples are registered but disabled
in CTest because they require an interactive peer. Profiling tests are also
excluded from CTest and are run directly as shown above. Start a matching
server before running a client example manually. `Problems/UdpLoopbackTest.cpp`
is a self-contained localhost exchange and runs automatically.

`Support/AbortSupport.hpp` checks code that ends with `abort()`, such as
`hsd::panic`. `test_support::expect_abort` runs the action in a forked child and
checks that the child ended with `SIGABRT`. In coverage builds the child also dumps
its gcov counters first. On Windows, which has no `fork`, the check does nothing.

## Test Inventory

### Allocation and Containers

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Allocator_AllocatorTest` | [Allocator/AllocatorTest.cpp](Allocator/AllocatorTest.cpp) | Allocation alignment and failure paths, buffered allocation/coalescing, stateful allocator propagation, and construction/destruction accounting. |
| `hackystl_test_Allocator_AllocatorPathTest` | [Allocator/AllocatorPathTest.cpp](Allocator/AllocatorPathTest.cpp) | Heap length and memory-exhaustion errors, buffered allocation that merges free blocks in each order, out-of-bounds and foreign pointers, over-aligned blocks, `allocator_traits` for both allocators, and the abort on a null or too-small buffer (child process). |
| `hackystl_test_Any_AnyTest` | [Any/AnyTest.cpp](Any/AnyTest.cpp) | Empty and populated type-erased values compared with `std::any`, including type checks, emplace, copy/move independence, and reset. |
| `hackystl_test_Any_AnyCastTest` | [Any/AnyCastTest.cpp](Any/AnyCastTest.cpp) | Mutable casts on a non-const `any`, and read-only casts on a const `any`, checked by their return types and by reads and writes. |
| `hackystl_test_Any_AnyStorageTest` | [Any/AnyStorageTest.cpp](Any/AnyStorageTest.cpp) | Inline and heap-held values: destruction counts, address stability when a heap value moves, copies that are independent objects, swap across storage kinds, and `emplace` built from the old value. |
| `hackystl_test_Any_AnyCopyTest` | [Any/AnyCopyTest.cpp](Any/AnyCopyTest.cpp) | Copying, moving, and swapping empty, small, and large values, including copies of an empty `any`. |
| `hackystl_test_Any_AnyCrossTuTest` | [Any/AnyCrossTuTest.cpp](Any/AnyCrossTuTest.cpp) | Values built in one translation unit checked, copied, moved and replaced in another, inline and heap-held, with type checks on both sides. Fails if the per-type table is not shared across units. |
| `hackystl_test_Any_AnyAllocatorTest` | [Any/AnyAllocatorTest.cpp](Any/AnyAllocatorTest.cpp) | Heap-held values through a counting allocator: inline values never allocate, copies and moves allocate or transfer as expected, swaps exchange allocators, `emplace` releases the old block, and every block is released once. Moves of inline values run the allocator's construct and destroy hooks; moves of heap blocks run none. An allocator does not convert implicitly to an `any`, and copy-initialization from one does not store it as the value. |
| `hackystl_test_Array_Heap_HeapArrTest` | [Array/Heap/HeapArrTest.cpp](Array/Heap/HeapArrTest.cpp) | Fixed-size heap array access, bounds errors, mutation, deep copies, and moves. |
| `hackystl_test_Array_Stack_StackArrTest` | [Array/Stack/StackArrTest.cpp](Array/Stack/StackArrTest.cpp) | Fixed-size stack array sequence, fill, checked access, assignment, and swap. |
| `hackystl_test_Bitset_TestBitset` | [Bitset/TestBitset.cpp](Bitset/TestBitset.cpp) | Whole-set and indexed bit operations compared with `std::bitset`, bounds errors, shifts, counting, and constexpr behavior. |
| `hackystl_test_Bitset_BitsetEdgeTest` | [Bitset/BitsetEdgeTest.cpp](Bitset/BitsetEdgeTest.cpp) | Multi-word bitsets: out-of-range access, `all()` with a clear bit in a later word, `flip`, equality that differs only in a later word, and shifts that are whole words or not, including shifts by the size or more. |
| `hackystl_test_Deque_TestDeque` | [Deque/TestDeque.cpp](Deque/TestDeque.cpp) | Front/back insertion and removal, resize, erase, and special members compared with `std::deque`. |
| `hackystl_test_Deque_DequeGrowthTest` | [Deque/DequeGrowthTest.cpp](Deque/DequeGrowthTest.cpp) | Capacity growth with wrapped ring contents for trivially copyable and owning elements, plus reserve, resize, and copies, compared with `std::deque`. |
| `hackystl_test_Containers_ContainerEdgeTest` | [Containers/ContainerEdgeTest.cpp](Containers/ContainerEdgeTest.cpp) | Deque: out-of-bounds message, reversed and middle erase ranges, growth of a wrapped ring and of non-trivial elements. Forward list: array assignment, erase of the first, middle, last and only element, and of a foreign or null iterator (which used to crash). List: array assignment and a null-iterator erase. Span `take` past the end, and self move of a heap array. |
| `hackystl_test_Containers_ContainerErrorEdgeTest` | [Containers/ContainerErrorEdgeTest.cpp](Containers/ContainerErrorEdgeTest.cpp) | Integer division by zero and its message, big-integer multiplication across words, the missing-key and out-of-bounds messages of the unordered map (erase at a bad position now reports `bad_access` instead of panicking), and pair equality. |
| `hackystl_test_Filesystem_FSTest` | [Filesystem/FSTest.cpp](Filesystem/FSTest.cpp) | Path status, directory listing/reuse, parent traversal, extension lookup, and path copy/move behavior. |
| `hackystl_test_Filesystem_FSCopyTest` | [Filesystem/FSCopyTest.cpp](Filesystem/FSCopyTest.cpp) | File copies with byte-exact contents, including CR/LF and NUL bytes, overwriting a longer file, copying into a directory, missing-source and missing-directory errors, unreadable sources, and directory copies (POSIX only). |
| `hackystl_test_List_Double_DListTest` | [List/Double/DListTest.cpp](List/Double/DListTest.cpp) | Doubly linked list mutations and edge cases compared with `std::list`, including copy, move, erase, and clear. |
| `hackystl_test_List_Single_SListTest` | [List/Single/SListTest.cpp](List/Single/SListTest.cpp) | Forward-list insertion, removal, erase, and special members compared with `std::forward_list`. |
| `hackystl_test_UnorderedMap_UMapTest` | [UnorderedMap/UMapTest.cpp](UnorderedMap/UMapTest.cpp) | Insert/update/erase/lookup and special members compared with `std::unordered_map`, including missing and duplicate keys. |
| `hackystl_test_UnorderedMap_UMapStressTest` | [UnorderedMap/UMapStressTest.cpp](UnorderedMap/UMapStressTest.cpp) | Randomized insert, lookup, erase, clear, reserve, copy, and move sequences compared with `std::unordered_map`, including all-colliding, identity, high-bit-only, and string-key hashing. |
| `hackystl_test_UnorderedMap_UMapMoveTest` | [UnorderedMap/UMapMoveTest.cpp](UnorderedMap/UMapMoveTest.cpp) | Moving an `unordered_map` leaves the source empty and the target holding its entries. The source can be reused afterwards, and `at` reports an error for a missing key. |
| `hackystl_test_Vector_VecTest` | [Vector/VecTest.cpp](Vector/VecTest.cpp) | Repeated vector operations compared with `std::vector`, object lifetimes, bounds errors, special members, and constexpr storage. An allocator does not convert implicitly to a vector. |
| `hackystl_test_Vector_VecGrowthTest` | [Vector/VecGrowthTest.cpp](Vector/VecGrowthTest.cpp) | Randomized growth, resize, shrink, clear, and copy sequences compared with `std::vector` for trivially copyable and owning elements, with live-object accounting. |
| `hackystl_test_Vector_VecCapacityGrowthTest` | [Vector/VecCapacityGrowthTest.cpp](Vector/VecCapacityGrowthTest.cpp) | Capacity doubles on push, and `reserve` and `resize` round up to the first power of two large enough. |
| `hackystl_test_Vector_VecEdgeTest` | [Vector/VecEdgeTest.cpp](Vector/VecEdgeTest.cpp) | Out-of-bounds message, a reversed erase range, growth from zero capacity, self move, array assignment in each capacity case (checked with a counting type, which found a wrong-size bug), and `static_vector` resize and emplace panics in child processes. |
| `hackystl_test_Utils_CompressedPair` | [Utils/CompressedPair.cpp](Utils/CompressedPair.cpp) | Compressed-pair element access, mutation, and empty-type storage layout. |
| `hackystl_test_Utils_TypeTraitsUtilityTest` | [Utils/TypeTraitsUtilityTest.cpp](Utils/TypeTraitsUtilityTest.cpp) | `is_nothrow_constructible` against `noexcept` and throwing constructors, `is_class` against structs, unions, enums and scalars, and `launder` in constant evaluation and after a replaced object. |
| `hackystl_test_Utils_CommonTypeTest` | [Utils/CommonTypeTest.cpp](Utils/CommonTypeTest.cpp) | `common_type` and `common_type_t` checked against `std::common_type` for one, two and three or more types: references, cv-qualifiers, arrays, pointers, `nullptr_t`, `void`, class hierarchies, and lists with no common type, which are removed from overload resolution rather than failing to compile. |
| `hackystl_test_Utils_MemberBaseTraitTest` | [Utils/MemberBaseTraitTest.cpp](Utils/MemberBaseTraitTest.cpp) | `is_member_function_pointer` and `is_base_of` checked against explicit expectations and `std`: member function pointers with each qualifier, cv-qualified pointers, data member and plain function pointers, and base classes by public, protected and private inheritance, with scalars, unions, references and `void` as non-classes. |
| `hackystl_test_Utils_ConceptsTest` | [Utils/ConceptsTest.cpp](Utils/ConceptsTest.cpp) | Every concept in `Concepts.hpp` checked at compile time against types it accepts and rejects, including the container and iterator concepts. |
| `hackystl_test_Utils_RawStorageTest` | [Utils/RawStorageTest.cpp](Utils/RawStorageTest.cpp) | `construct_at` and `destroy_at` in constant evaluation, `destroy_at` on a scalar and on an array at run time (each element destroyed once, in reverse order), and `new_allocate`/`delete_deallocate` alignment from 8 through 4096 bytes. |
| `hackystl_test_Utils_StartLifetimeTest` | [Utils/StartLifetimeTest.cpp](Utils/StartLifetimeTest.cpp) | `start_lifetime_as` and `start_lifetime_as_array` for each cv-qualified `void*` overload: the returned pointer is the storage address, and values written through it are read back, including an array of `int`. |
| `hackystl_test_Utils_Pow2CeilTest` | [Utils/Pow2CeilTest.cpp](Utils/Pow2CeilTest.cpp) | `pow2_ceil` against `std::bit_ceil` from 0 to 4096, powers of two and their successors up to 2^63, values above 2^63 returned unchanged, and a deque built from a one-element array that then grows and wraps. |
| `hackystl_test_Utils_BitScanTest` | [Utils/BitScanTest.cpp](Utils/BitScanTest.cpp) | `countl_zero` and `countr_zero` against `std::countl_zero`/`std::countr_zero` for every width from 8 to 64 bits, at powers of two, their neighbours, zero, all ones, and pseudo-random values; constant-evaluation checks. |
| `hackystl_test_Utils_Int128Test` | [Utils/Int128Test.cpp](Utils/Int128Test.cpp) | The library's 128-bit integer (`_Int128.hpp`): wrap-around, carries and borrows, multiplication, division by words and by larger divisors, shifts, signed division and shifts, float conversions, and formatting where it is the `u128` alias. |
| `hackystl_test_Utils_Int128EdgeTest` | [Utils/Int128EdgeTest.cpp](Utils/Int128EdgeTest.cpp) | 128-bit shifts by zero, by whole words and by 128 or more, signed comparisons with equal high words, the word-by-word division digits, and division checked against the native `__int128` on edge and seeded random operands. |

### Values, Parsing, and Formatting

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_ArgParse_ArgParseTest` | [ArgParse/ArgParseTest.cpp](ArgParse/ArgParseTest.cpp) | Registered option dispatch, integer/string callbacks, repeated parsing, hexadecimal input, and parser-stream failures. |
| `hackystl_test_DefaultArg_defaultarg` | [DefaultArg/defaultarg.cpp](DefaultArg/defaultarg.cpp) | Default-call arguments when omitted, partially overridden, or fully supplied. |
| `hackystl_test_Io_IoTest` | [Io/IoTest.cpp](Io/IoTest.cpp) | Formatting overrides, stream input conversion, file fixture parsing, and formatted file output. |
| `hackystl_test_Io_StdStreamTest` | [Io/StdStreamTest.cpp](Io/StdStreamTest.cpp) | Standard output and error descriptors stay open after `io` output, checked during static destruction. |
| `hackystl_test_Json_JsonTest` | [Json/JsonTest.cpp](Json/JsonTest.cpp) | JSON scalar/object/array parsing, typed access and errors, numeric boundaries, chunked lexing, nested values, and malformed input. |
| `hackystl_test_Json_JsonTestFile` | [Json/JsonTestFile.cpp](Json/JsonTestFile.cpp) | File-based JSON lexing and nested fixture validation across strings, numbers, arrays, objects, and primitives. |
| `hackystl_test_String_StrTest` | [String/StrTest.cpp](String/StrTest.cpp) | String mutation/search/substrings and special members, with randomized operation sequences compared against `std::string`. |
| `hackystl_test_String_StringViewFindTest` | [String/StringViewFindTest.cpp](String/StringViewFindTest.cpp) | String-view substring and `char` search from every start position compared with `std::string_view`, over small alphabets, embedded nulls, high-bit bytes, wide characters, and at compile time. |
| `hackystl_test_String_StringViewNulTest` | [String/StringViewNulTest.cpp](String/StringViewNulTest.cpp) | Embedded nulls in `==`, `<=>`, `find`, and `rfind`, checked at compile time and at run time, and ordering compared with `std::string_view`. |
| `hackystl_test_String_StringViewAffixTest` | [String/StringViewAffixTest.cpp](String/StringViewAffixTest.cpp) | `starts_with` and `ends_with` for characters and views, including empty views, needles longer than the view, and zero-length views over longer text. |
| `hackystl_test_String_StringNulTest` | [String/StringNulTest.cpp](String/StringNulTest.cpp) | `hsd::string` with embedded nulls: construction, copy, `+`, `+=`, `==`, `<=>`, `find`, and `rfind`, against strings and views, plus random comparisons with `std::string` that include bytes above `0x7f`. |
| `hackystl_test_String_StringViewRfindTest` | [String/StringViewRfindTest.cpp](String/StringViewRfindTest.cpp) | `rfind` for views: empty and repeated needles, bounded searches that must not read past the view, start positions past the end, and random comparisons with `std::string_view`. |
| `hackystl_test_String_CStringEdgeTest` | [String/CStringEdgeTest.cpp](String/CStringEdgeTest.cpp) | C-string helpers: `find_rev` with no match, floating-point parse of text without digits or with a sign, range parses that end early, length-bounded compares past one 32-character block and with embedded terminators, and copies with a null destination or a short source. |
| `hackystl_test_String_StrEdgeTest` | [String/StrEdgeTest.cpp](String/StrEdgeTest.cpp) | `rfind` with and without positions, affix and containment checks for missing or longer needles and empty strings, static string move, erase, resize and print limits, and abort on a full static string. |
| `hackystl_test_StringParser_StringParserTest` | [StringParser/StringParserTest.cpp](StringParser/StringParserTest.cpp) | Compile-time format matching, typed integer/float conversion, string captures, and format mismatch errors. |
| `hackystl_test_ToString_IntegralToStringTest` | [ToString/IntegralToStringTest.cpp](ToString/IntegralToStringTest.cpp) | Decimal and hexadecimal integer text for every integral width, compared with `printf`, with literal checks for 128-bit values, wide character output, and constant evaluation. |
| `hackystl_test_ToString_HexFloatToStringTest` | [ToString/HexFloatToStringTest.cpp](ToString/HexFloatToStringTest.cpp) | Hexadecimal float text for `float`, `double`, and `long double`: exact strings for known values, random values parsed back with the C library, and constant evaluation. |
| `hackystl_test_ToString_StringConversionTest` | [ToString/StringConversionTest.cpp](ToString/StringConversionTest.cpp) | `hsd::string` numeric conversions (`to_string` and the wide variants) keep every character and return the string passed to them. |
| `hackystl_test_ToString_FloatToStringTest` | [ToString/FloatToStringTest.cpp](ToString/FloatToStringTest.cpp) | Fixed and scientific float text compared with `printf` for random `float`, `double`, and `long double` bit patterns, precisions on both sides of the 128-bit path, ties and carries, extremes, and constant evaluation. |
| `hackystl_test_Unicode_UniTest` | [Unicode/UniTest.cpp](Unicode/UniTest.cpp) | UTF-8/UTF-16/UTF-32 conversions and insufficient-output-buffer failure. |
| `hackystl_test_Logger_LogTest` | [Logger/LogTest.cpp](Logger/LogTest.cpp) | Stack-trace capture, default handles that own nothing, per-thread stack isolation, non-copyable handles, scope timing, and hexadecimal floating-point formatting. |
| `hackystl_test_Result_ResTest` | [Result/ResTest.cpp](Result/ResTest.cpp) | Success/error results and optional values compared with `std::expected`/`std::optional`, plus fallback recovery and move extraction. |
| `hackystl_test_Result_ResLifetimeTest` | [Result/ResLifetimeTest.cpp](Result/ResLifetimeTest.cpp) | Copies, moves, assignments and destruction of `result`, `option` and `option_err` in both states, with a counting value type that must be back to zero live objects at the end. |
| `hackystl_test_Result_ResPanicTest` | [Result/ResPanicTest.cpp](Result/ResPanicTest.cpp) | Every failing unwrap-style accessor and the direct `panic`, `panic_type_err` and `unimplemented` helpers, each checked to end with `abort()` in a child process. |
| `hackystl_test_Switch_SwitchTest` | [Switch/SwitchTest.cpp](Switch/SwitchTest.cpp) | Equality, ordering, default dispatch, and callback selection for string and numeric values. |
| `hackystl_test_Variant_VarTest` | [Variant/VarTest.cpp](Variant/VarTest.cpp) | Variant type/index access, copy/move, and visitors compared with `std::variant`, plus checked failures, in-place construction, and const access. |

### Concurrency and Ownership

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Atomic_AtTest` | [Atomic/AtTest.cpp](Atomic/AtTest.cpp) | Atomic exchange, compare/exchange success and failure, and bitwise fetch operations compared with `std::atomic`, plus contended updates with threads. |
| `hackystl_test_CondVar_CondVarTest` | [CondVar/CondVarTest.cpp](CondVar/CondVarTest.cpp) | Predicate-based condition-variable waits, notification, and shared-state protection compared with `std::condition_variable`. |
| `hackystl_test_CondVar_CondVarWaitForTest` | [CondVar/CondVarWaitForTest.cpp](CondVar/CondVarWaitForTest.cpp) | Relative waits with no notifier last their full duration, both with and without a predicate, measured on the monotonic clock. |
| `hackystl_test_CondVar_CondVarTimeoutTest` | [CondVar/CondVarTimeoutTest.cpp](CondVar/CondVarTimeoutTest.cpp) | Conversion of absolute deadlines to native relative millisecond timeouts: exact values, round-up, past deadlines, and the cap. |
| `hackystl_test_Tracing_TracingTest` | [Tracing/TracingTest.cpp](Tracing/TracingTest.cpp) | Scope nesting depth and duration, the `HSD_TRACE_SCOPE` macro, buffered output until `flush`, one line per event, non-copyable scopes, and per-thread depth under four concurrent threads. |
| `hackystl_test_Functional_FuncTest` | [Functional/FuncTest.cpp](Functional/FuncTest.cpp) | Type-erased callable behavior compared with `std::function`, including stateful, copied, moved, large, void, and result-returning callables; empty invocation and packaged-task results compared with `std::packaged_task`. |
| `hackystl_test_Functional_FuncLifetimeTest` | [Functional/FuncLifetimeTest.cpp](Functional/FuncLifetimeTest.cpp) | Target lifetimes through null assignment, move assignment, small-into-heap moves, swap across storage kinds, and self-assignment, counted so leaks and double destruction show up. |
| `hackystl_test_Future_FutureTest` | [Future/FutureTest.cpp](Future/FutureTest.cpp) | Promise and packaged-task futures carrying values, errors, and references across threads, with promise values checked against `std::promise`/`std::future`. |
| `hackystl_test_Lock_LockTest` | [Lock/LockTest.cpp](Lock/LockTest.cpp) | Futex, mutex, and spin-lock synchronization while worker threads update shared maps. |
| `hackystl_test_SharedPtr_ShrPtrTest` | [SharedPtr/ShrPtrTest.cpp](SharedPtr/ShrPtrTest.cpp) | Atomic and non-atomic shared ownership compared with `std::shared_ptr`, conversions, arrays, custom allocators, lifetime, and pointer comparisons. |
| `hackystl_test_SharedPtr_SharedPtrBlockTest` | [SharedPtr/SharedPtrBlockTest.cpp](SharedPtr/SharedPtrBlockTest.cpp) | `make_shared` allocation count and block-size contract, over-aligned types, derived-to-base conversion, empty owners, self-assignment, and a randomized comparison with `std::shared_ptr` for atomic and non-atomic owners. |
| `hackystl_test_SharedPtr_ThreadedPtrTest` | [SharedPtr/ThreadedPtrTest.cpp](SharedPtr/ThreadedPtrTest.cpp) | Multiple threads reading shared ownership while synchronized by a spin lock. |
| `hackystl_test_SharedPtr_SharedPtrReleaseRaceTest` | [SharedPtr/SharedPtrReleaseRaceTest.cpp](SharedPtr/SharedPtrReleaseRaceTest.cpp) | Two threads releasing the last two atomic references to each object at the same instant; every object is destroyed and freed exactly once. |
| `hackystl_test_Thread_ThreadTest` | [Thread/ThreadTest.cpp](Thread/ThreadTest.cpp) | Bound member invocation and move construction/assignment compared with `std::thread`, joinability, joining, and invalid repeated join. |
| `hackystl_test_UniquePtr_UniqueTest` | [UniquePtr/UniqueTest.cpp](UniquePtr/UniqueTest.cpp) | Unique ownership compared with `std::unique_ptr` for objects, arrays, moves, reset, and polymorphic destruction, plus buffered allocation. |

### Algorithms, Ranges, and Numerics

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Gorbitsa_GorTest` | [Gorbitsa/GorTest.cpp](Gorbitsa/GorTest.cpp) | Compile-time bytecode parsing/execution and exact emitted output. |
| `hackystl_test_Integer_TestInteger` | [Integer/TestInteger.cpp](Integer/TestInteger.cpp) | Multi-precision addition, subtraction, multiplication, quotient/remainder, zero-divisor errors, and wide-width wraparound. |
| `hackystl_test_IntegerSequence_IntegerSeqTest` | [IntegerSequence/IntegerSeqTest.cpp](IntegerSequence/IntegerSeqTest.cpp) | Compile-time integer/index sequence generation, ranges, inversion, and pack expansion. |
| `hackystl_test_Limits_LimTest` | [Limits/LimTest.cpp](Limits/LimTest.cpp) | Integral and floating-point boundaries, signedness, epsilon, and denormal values compared with `std::numeric_limits`. |
| `hackystl_test_Math_MathTest` | [Math/MathTest.cpp](Math/MathTest.cpp) | Elementary, trigonometric, hyperbolic, logarithmic, and gamma functions compared with the standard library. |
| `hackystl_test_Math_ConstexprMathTest` | [Math/ConstexprMathTest.cpp](Math/ConstexprMathTest.cpp) | The `constexpr_math` reference implementation called at run time, for `float`, `double` and `long double`, against the standard library: special values, domain edges, large arguments, the pole of `tan`, `atan2` signed zeros, and the regressions for `sqrt`, `acos`, `round`, `tanh`, `asinh`, `lgamma`, `tgamma`, `pow` and `mod`. |
| `hackystl_test_Random_RandTest` | [Random/RandTest.cpp](Random/RandTest.cpp) | Integer/floating generation bounds, invalid ranges, seeded reproducibility, and raw engine output compared with `std::mt19937`. |
| `hackystl_test_Ranges_EnumerateTest` | [Ranges/EnumerateTest.cpp](Ranges/EnumerateTest.cpp) | Enumerated indices and mutable elements compared with `std::views::enumerate`, plus empty-range and fresh-iteration behavior. |
| `hackystl_test_Ranges_RangeTest` | [Ranges/RangeTest.cpp](Ranges/RangeTest.cpp) | Drop/take and predicate views, filtering/transformation pipelines, reverse traversal, and filtered mutation compared with standard range views. |
| `hackystl_test_Ranges_TrimTest` | [Ranges/TrimTest.cpp](Ranges/TrimTest.cpp) | Whitespace trimming and predicate-based dropping at range boundaries. |
| `hackystl_test_Algorithm_QuickSortTest` | [Algorithm/QuickSortTest.cpp](Algorithm/QuickSortTest.cpp) | Sorted, reversed, constant, few-distinct, organ-pipe, and sawtooth inputs compared with `std::sort`, empty and tiny containers, predicates, owning elements, and compile-time sorting. |
| `hackystl_test_Time_ClockTest` | [Time/ClockTest.cpp](Time/ClockTest.cpp) | Precise/process clock arithmetic and duration literals compared with `std::chrono`, plus a runtime clock measurement. |
| `hackystl_test_Time_PreciseClockTest` | [Time/PreciseClockTest.cpp](Time/PreciseClockTest.cpp) | `precise_clock::now()` agrees with the C library's wall time, and a 50 ms sleep is visible in its differences. |
| `hackystl_test_Time_MonotonicClockTest` | [Time/MonotonicClockTest.cpp](Time/MonotonicClockTest.cpp) | Monotonic readings never decrease over 10,000 samples, and a 20 ms sleep is visible in the elapsed time. |
| `hackystl_test_Time_DateTest` | [Time/DateTest.cpp](Time/DateTest.cpp) | Current date refresh, text formatting, date literals, calendar fields, and comparisons. |
| `hackystl_test_Tuple_FizzBuzz` | [Tuple/FizzBuzz.cpp](Tuple/FizzBuzz.cpp) | FizzBuzz classification for representative inputs and the range 1 through 1000. |
| `hackystl_test_Tuple_TupTest` | [Tuple/TupTest.cpp](Tuple/TupTest.cpp) | Tuple construction/access, concatenation, reference ties, and copying compared with `std::tuple`. |

### Profiling

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Profiling_LibraryProfile` | [Profiling/LibraryProfile.cpp](Profiling/LibraryProfile.cpp) | Optimized informational timings across containers, algorithms, ranges, wrappers, and parsing; paired workloads verify output-checksum parity and run manually. |

### Network Protocols

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Network_HTTP_TestHttpHeader` | [Network/HTTP/TestHttpHeader.cpp](Network/HTTP/TestHttpHeader.cpp) | CRLF header parsing, case-insensitive lookup and overwrite, missing fields, clear, and malformed input. |
| `hackystl_test_Network_HTTP_TestHttpRequest` | [Network/HTTP/TestHttpRequest.cpp](Network/HTTP/TestHttpRequest.cpp) | HTTP request parsing, method/path/version/header access, request builders, clear behavior, and malformed line endings. |
| `hackystl_test_Network_HTTP_TestHttpResponse` | [Network/HTTP/TestHttpResponse.cpp](Network/HTTP/TestHttpResponse.cpp) | HTTP response parsing, status/reason/header access, response builders, and malformed line endings. |
| `hackystl_test_Network_NetworkStdioFreeTest` | [Network/NetworkStdioFreeTest.cpp](Network/NetworkStdioFreeTest.cpp) | Compile-time check that the network headers do not define the `stdio` macros `BUFSIZ` and `stderr`. |
| `hackystl_test_Network_HTTP_TestHttpServer` | [Network/HTTP/TestHttpServer.cpp](Network/HTTP/TestHttpServer.cpp) | Manual interactive HTTP server example; disabled in CTest because it requires a client. |
| `hackystl_test_Network_TCP_TClientTest` | [Network/TCP/TClientTest.cpp](Network/TCP/TClientTest.cpp) | Manual TCP client example; disabled in CTest because it requires a server. |
| `hackystl_test_Network_TCP_TServerTest` | [Network/TCP/TServerTest.cpp](Network/TCP/TServerTest.cpp) | Manual TCP server example; disabled in CTest because it requires a client. |
| `hackystl_test_Network_UDP_UClientTest` | [Network/UDP/UClientTest.cpp](Network/UDP/UClientTest.cpp) | Manual UDP client example; disabled in CTest because it requires a server. |
| `hackystl_test_Network_UDP_UServerTest` | [Network/UDP/UServerTest.cpp](Network/UDP/UServerTest.cpp) | Manual UDP server example; disabled in CTest because it requires a client. |
| `hackystl_test_Network_HttpEdgeTest` | [Network/HttpEdgeTest.cpp](Network/HttpEdgeTest.cpp) | HTTP parser error paths, and every method, protocol version, and status code, one case at a time. |
| `hackystl_test_Network_HttpSocketTest` | [Network/HttpSocketTest.cpp](Network/HttpSocketTest.cpp) | HTTP request and response exchange over loopback TCP with the client and server in one process; every method and version written; empty and failed reads; malformed input; unknown method and version aborts checked in a child process. |
| `hackystl_test_Network_NetworkFuncsTest` | [Network/NetworkFuncsTest.cpp](Network/NetworkFuncsTest.cpp) | Peer keys for IPv4 and IPv6, name resolution, socket creation with and without a port, a failed `socket()` call, error helpers, and abort checks in child processes. |
| `hackystl_test_Network_TcpFailureTest` | [Network/TcpFailureTest.cpp](Network/TcpFailureTest.cpp) | TCP failure paths: refused connection, address already in use, use after close, wrong socket type, moves, and a poll interrupted by a signal (in a child process). |
| `hackystl_test_Network_TcpLoopbackTest` | [Network/TcpLoopbackTest.cpp](Network/TcpLoopbackTest.cpp) | TCP over loopback with the server and client in one process: connect, accept on poll, and read and write in turn. |
| `hackystl_test_Network_UdpFailureTest` | [Network/UdpFailureTest.cpp](Network/UdpFailureTest.cpp) | UDP failure paths: unresolved addresses, closed or never-opened sockets, wrong socket type, bind already held, refused connect, a child with no socket, an unresolved client, and child equality by handle. |
| `hackystl_test_Network_UdpLoopbackEdgeTest` | [Network/UdpLoopbackEdgeTest.cpp](Network/UdpLoopbackEdgeTest.cpp) | UDP over loopback with one child per sender address, buffered datagrams, receive lengths, and polls that return at once when nothing is waiting. |

### Problem Scenarios

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Problems_DependencyPlannerTest` | [Problems/DependencyPlannerTest.cpp](Problems/DependencyPlannerTest.cpp) | Topological task planning with prerequisite ordering, cycle detection, and invalid task references. |
| `hackystl_test_Problems_ExpenseLedgerTest` | [Problems/ExpenseLedgerTest.cpp](Problems/ExpenseLedgerTest.cpp) | Parsed deposits, withdrawals, and transfers; balances and filtered ledger totals. |
| `hackystl_test_Problems_HeightMapPathTest` | [Problems/HeightMapPathTest.cpp](Problems/HeightMapPathTest.cpp) | Elevation-constrained shortest path compared with a standard-container reference search. |
| `hackystl_test_Problems_HttpJsonGatewayTest` | [Problems/HttpJsonGatewayTest.cpp](Problems/HttpJsonGatewayTest.cpp) | HTTP POST/201 exchange with JSON request and response bodies. |
| `hackystl_test_Problems_InventoryReplayTest` | [Problems/InventoryReplayTest.cpp](Problems/InventoryReplayTest.cpp) | Chunked JSON order replay with repeated line aggregation, stock validation, duplicate IDs, and revenue totals. |
| `hackystl_test_Problems_JsonChecksumTest` | [Problems/JsonChecksumTest.cpp](Problems/JsonChecksumTest.cpp) | Recursive JSON traversal with numeric/string/depth metrics and nested typed access. |
| `hackystl_test_Problems_LifeSimulationTest` | [Problems/LifeSimulationTest.cpp](Problems/LifeSimulationTest.cpp) | Bitset-backed Game of Life still-life and period-two oscillator behavior. |
| `hackystl_test_Problems_LogPipelineTest` | [Problems/LogPipelineTest.cpp](Problems/LogPipelineTest.cpp) | Structured log parsing, severity/service aggregation, slow-request filtering, and malformed records. |
| `hackystl_test_Problems_LruCacheTest` | [Problems/LruCacheTest.cpp](Problems/LruCacheTest.cpp) | List/map-backed LRU recency promotion, updates, misses, and capacity eviction. |
| `hackystl_test_Problems_PortfolioReconciliationTest` | [Problems/PortfolioReconciliationTest.cpp](Problems/PortfolioReconciliationTest.cpp) | Trade validation, position/cash updates, cost basis, JSON quotes, and realized/unrealized P&L reconciliation. |
| `hackystl_test_Problems_RoutePlannerTest` | [Problems/RoutePlannerTest.cpp](Problems/RoutePlannerTest.cpp) | Dijkstra route costs and reconstruction, same-node paths, unreachable nodes, and negative costs. |
| `hackystl_test_Problems_SlidingWindowMaximumTest` | [Problems/SlidingWindowMaximumTest.cpp](Problems/SlidingWindowMaximumTest.cpp) | Monotonic-deque sliding maxima compared with a standard-library reference across window edge cases. |
| `hackystl_test_Problems_TicTacToeReplayTest` | [Problems/TicTacToeReplayTest.cpp](Problems/TicTacToeReplayTest.cpp) | Bitset game replay with turn/occupancy validation, win detection, and draw detection. |
| `hackystl_test_Problems_UdpLoopbackTest` | [Problems/UdpLoopbackTest.cpp](Problems/UdpLoopbackTest.cpp) | Self-contained UDP request/reply over localhost using an ephemeral port. |
| `hackystl_test_Problems_WordIndexTest` | [Problems/WordIndexTest.cpp](Problems/WordIndexTest.cpp) | Case-insensitive positional index, multi-term ranking, phrase matching, and filtered hits. |
| `hackystl_test_Problems_WordLadderTest` | [Problems/WordLadderTest.cpp](Problems/WordLadderTest.cpp) | Word-ladder BFS compared with a standard-container reference for reachable, unreachable, and identical endpoints. |

### Regression Tests

Tests added with the fixes for the edge cases found while writing examples. Each
file fails against the code it covers before the fix, except `RandRangeEdgeTest`,
which checks bounds only: the upper-edge rounding it guards against occurs too
rarely to sample.

| CTest target | Source | Coverage |
| --- | --- | --- |
| `hackystl_test_Unicode_UniEdgeTest` | [Unicode/UniEdgeTest.cpp](Unicode/UniEdgeTest.cpp) | Every pair of UTF-8, UTF-16 and UTF-32 unit widths against an independent encoder, with exact, bounded and too-small destinations, empty and malformed input, and a guard region past each destination. |
| `hackystl_test_Unicode_UniInvalidEdgeTest` | [Unicode/UniInvalidEdgeTest.cpp](Unicode/UniInvalidEdgeTest.cpp) | Decoding with no bytes left, the length of a null string, and the length of UTF-8 input that does not decode, which counts each invalid byte as one unit. |
| `hackystl_test_String_StringConcatEdgeTest` | [String/StringConcatEdgeTest.cpp](String/StringConcatEdgeTest.cpp) | Concatenation with empty and unallocated operands, appends into reserved capacity, self-append and aliasing, and long appends compared with `std::string`. |
| `hackystl_test_String_StringViewRfindEdgeTest` | [String/StringViewRfindEdgeTest.cpp](String/StringViewRfindEdgeTest.cpp) | Single-character reverse search in constant evaluation and on empty views. |
| `hackystl_test_String_StringViewPrintEdgeTest` | [String/StringViewPrintEdgeTest.cpp](String/StringViewPrintEdgeTest.cpp) | An empty string view prints as nothing and does not read its null data pointer. |
| `hackystl_test_Io_IoLineEdgeTest` | [Io/IoLineEdgeTest.cpp](Io/IoLineEdgeTest.cpp) | Line reading keeps the final line without a newline, blank lines, CRLF endings, and lines longer than the first buffer; value reading ends at end of file; created files stay readable. |
| `hackystl_test_Io_IoErrorEdgeTest` | [Io/IoErrorEdgeTest.cpp](Io/IoErrorEdgeTest.cpp) | Error results of the file stream: flushing a file opened for reading, reading from a file opened for writing, a missing file, a value that is not a number, reading past the end, and a flush to `/dev/full` (Linux) that fails with the system message. |
| `hackystl_test_Io_IoFileHandleCloseTest` | [Io/IoFileHandleCloseTest.cpp](Io/IoFileHandleCloseTest.cpp) | A file handle closes its POSIX descriptor when it is destroyed, so the next open reuses the same descriptor number. |
| `hackystl_test_Filesystem_FSRenameTest` | [Filesystem/FSRenameTest.cpp](Filesystem/FSRenameTest.cpp) | Renaming files and directories, listing after a rename through the same path object, replacing a file, and `create_directory` on existing and missing parents, in a temporary directory. |
| `hackystl_test_Filesystem_PathStdioFreeTest` | [Filesystem/PathStdioFreeTest.cpp](Filesystem/PathStdioFreeTest.cpp) | Compile-time check that the error, string and filesystem headers do not define the `stdio` macros `BUFSIZ` and `stderr`. Path.hpp is checked on Windows only, because POSIX declares `rename` in `<stdio.h>`. |
| `hackystl_test_Result_ResTypeNameTest` | [Result/ResTypeNameTest.cpp](Result/ResTypeNameTest.cpp) | Type names in the `Expected X, got Y` panic message: the names of real types are checked at compile time, and the GCC, Clang and MSVC signature layouts are parsed from sample strings. |
| `hackystl_test_Random_RandStandardStreamTest` | [Random/RandStandardStreamTest.cpp](Random/RandStandardStreamTest.cpp) | Bounded integer ranges and [0, 1) floats match the `std::mt19937` and `std::mt19937_64` streams. Fails when a tempering step of the bounded draw shifts the wrong way. |
| `hackystl_test_List_Single_SListEdgeTest` | [List/Single/SListEdgeTest.cpp](List/Single/SListEdgeTest.cpp) | Erasing the tail of a forward list followed by appends, and a seeded random sequence of operations compared with `std::forward_list`. |
| `hackystl_test_Time_DateOrderTest` | [Time/DateOrderTest.cpp](Time/DateOrderTest.cpp) | Calendar ordering across months and years, December and the last day of a month, equality between literal formats, and the weekday printed by `to_text()`. |
| `hackystl_test_Time_ClockUnitsTest` | [Time/ClockUnitsTest.cpp](Time/ClockUnitsTest.cpp) | Whole milliseconds and microseconds convert exactly, with no truncation from floating-point error. |
| `hackystl_test_Random_RandRangeEdgeTest` | [Random/RandRangeEdgeTest.cpp](Random/RandRangeEdgeTest.cpp) | Ranged draws stay inside `[from, to)` for negative integer ranges and float ranges, and empty or reversed ranges are rejected. |
| `hackystl_test_Algorithm_SortPredicateEdgeTest` | [Algorithm/SortPredicateEdgeTest.cpp](Algorithm/SortPredicateEdgeTest.cpp) | Predicate sorts order records that have no `operator>`. |
| `hackystl_test_Algorithm_RadixSortTest` | [Algorithm/RadixSortTest.cpp](Algorithm/RadixSortTest.cpp) | `radix_sort` at compile time, and on random, sorted, reversed, constant, few-value, organ-pipe, sawtooth and near-maximum inputs of many sizes. Keys near 2^64 and near 10^19 sort correctly. Records with equal keys keep their input order. A single counting pass orders by one digit and keeps equal digits in input order. |
| `hackystl_test_Algorithm_SorterTest` | [Algorithm/SorterTest.cpp](Algorithm/SorterTest.cpp) | Insertion, heap, introsort and quicksort on a sub-range in both orders, leaving the elements outside it unchanged. The free sorts on whole containers agree with `std::sort` in both orders. Quicksort partitioning places the pivot, and the sorts work on `hsd::string` and `std::string` elements. Some sorts also run at compile time. |
| `hackystl_test_Tuple_TupleEdgeTest` | [Tuple/TupleEdgeTest.cpp](Tuple/TupleEdgeTest.cpp) | `tie` with several references writes through to the variables, `make_tuple` from a const lvalue, and pair equality. A file-scope concept named `ElementConstructible` compiles next to the library's, which lives in `hsd`. |
| `hackystl_test_Variant_VarLvalueTest` | [Variant/VarLvalueTest.cpp](Variant/VarLvalueTest.cpp) | A variant constructed from an lvalue stores a copy of it. |
| `hackystl_test_Variant_VarValuelessEdgeTest` | [Variant/VarValuelessEdgeTest.cpp](Variant/VarValuelessEdgeTest.cpp) | A variant left valueless by its default constructor: visiting it reports an error for value and void visitors, const and non-const, and never calls the visitor. |
| `hackystl_test_SharedPtr_SharedFactoryEdgeTest` | [SharedPtr/SharedFactoryEdgeTest.cpp](SharedPtr/SharedFactoryEdgeTest.cpp) | The shared factories accept lvalue constructor arguments, and an allocator still selects the allocator overload. |
| `hackystl_test_SharedPtr_SharedPtrCopyAssignTest` | [SharedPtr/SharedPtrCopyAssignTest.cpp](SharedPtr/SharedPtrCopyAssignTest.cpp) | Copy assignment of the unsafe and safe shared pointers makes the target share the source's value, and releases the value it held before, once. Each value is destroyed exactly once. |
| `hackystl_test_Gorbitsa_GorMemoryEdgeTest` | [Gorbitsa/GorMemoryEdgeTest.cpp](Gorbitsa/GorMemoryEdgeTest.cpp) | The memory-writing instructions `O`, `o` and `r` at compile time. |
| `hackystl_test_Bitset_BitsetProxyEdgeTest` | [Bitset/BitsetProxyEdgeTest.cpp](Bitset/BitsetProxyEdgeTest.cpp) | Assigning one bit proxy to another writes the bit value. |
| `hackystl_test_ArgParse_ArgParseEdgeTest` | [ArgParse/ArgParseEdgeTest.cpp](ArgParse/ArgParseEdgeTest.cpp) | A missing trailing value is not read past `argc`, unknown options and unregistered help flags return, and a registered help flag runs its callback. |
| `hackystl_test_Vector_VecReverseEdgeTest` | [Vector/VecReverseEdgeTest.cpp](Vector/VecReverseEdgeTest.cpp) | Reverse traversal of empty and non-empty vectors, reverse views, string views in constant evaluation, and const `data()` on vectors and fixed storage. |
| `hackystl_test_Vector_VecStringTest` | [Vector/VecStringTest.cpp](Vector/VecStringTest.cpp) | A vector of long strings keeps every element through repeated reallocation, and a push after growth still works. |
| `hackystl_test_VarTuple_VarTupleTest` | [VarTuple/VarTupleTest.cpp](VarTuple/VarTupleTest.cpp) | Aligned values and buffer byte size, lifetimes through pop, clear and resize, relocation of self-referencing values on growth, deep copy and move, `shrink_to_fit`, and `erase` and `erase_for` with positions from `to_value_span`, including realignment and rejected positions. |
| `hackystl_test_VarTuple_VarTupleAllocatorTest` | [VarTuple/VarTupleAllocatorTest.cpp](VarTuple/VarTupleAllocatorTest.cpp) | The allocator template parameter: default and given allocators, allocation on reserve and copy, moves that do not allocate, erase through the allocator, move assignment that takes over the source allocator, and every block released. Also the construct and destroy hooks of each value, counted in the tuple's own allocator through shrinking, copies, moves, erasure and resizing. An allocator does not convert implicitly to a tuple. |
| `hackystl_test_VarTuple_VarTupleEdgeTest` | [VarTuple/VarTupleEdgeTest.cpp](VarTuple/VarTupleEdgeTest.cpp) | Access errors and type mismatches between types of the same size, operations on an empty tuple, exact offsets, alignment of every value after each kind of change, empty and tail erase ranges, erasing values one at a time, resize at value boundaries, self assignment, lifetimes, and a seeded sequence of random operations checked against a model after each step. |
| `hackystl_test_VarTuple_VarTupleAliasTest` | [VarTuple/VarTupleAliasTest.cpp](VarTuple/VarTupleAliasTest.cpp) | Pushes and emplaces whose arguments are values of the same tuple, when the push has to grow the buffer. The allocator fills freed blocks with a poison pattern, so a copy from the old buffer fails. Covers the default allocator, two arguments, and an alias push that fits without moving the buffer. |
| `hackystl_test_VarTuple_VarTupleAlignmentTest` | [VarTuple/VarTupleAlignmentTest.cpp](VarTuple/VarTupleAlignmentTest.cpp) | A value with 16-byte alignment stays aligned after growth, copies and `shrink_to_fit`. The allocator returns byte storage 8 bytes past a 16-byte boundary on every other call, which the contract allows, and aligned storage for every other type. The test checks that fixture first. It fails if the tuple's byte buffer ever requests byte-aligned storage, because the buffer requests `storage_unit`. Covers the default allocator as a control. |
| `hackystl_test_VarTuple_VarTupleShrinkTest` | [VarTuple/VarTupleShrinkTest.cpp](VarTuple/VarTupleShrinkTest.cpp) | `shrink_to_fit` keeps the bytes in place when rounding the size up gives the current capacity, and moves them when a smaller capacity is possible; values read back in order in both cases. |
| `hackystl_test_VarTuple_VarTupleCrossTuTest` | [VarTuple/VarTupleCrossTuTest.cpp](VarTuple/VarTupleCrossTuTest.cpp) | Values built in one translation unit read, copied, relocated and destroyed in another, with type checks on both sides. Fails if the per-type table is not shared across units. |
| `hackystl_test_Ranges_RangeReverseEdgeTest` | [Ranges/RangeReverseEdgeTest.cpp](Ranges/RangeReverseEdgeTest.cpp) | Reverse views over string views, strings, vectors and empty sources. |
| `hackystl_test_Deque_DequeReverseEdgeTest` | [Deque/DequeReverseEdgeTest.cpp](Deque/DequeReverseEdgeTest.cpp) | Reverse traversal of empty, wrapped and const deques: it starts at the last element, ends after the first, and const access gives const elements. |
| `hackystl_test_Deque_DequeEraseTest` | [Deque/DequeEraseTest.cpp](Deque/DequeEraseTest.cpp) | `erase_for` on a middle range and on a suffix keeps the other values in order and destroys each erased value once. Iterators from different deques compare unequal. |
| `hackystl_test_Io_IoPrintGrowEdgeTest` | [Io/IoPrintGrowEdgeTest.cpp](Io/IoPrintGrowEdgeTest.cpp) | Output longer than the buffer it is written into: a dynamic stream with no storage yet, appends past its capacity, and an `io` file write longer than its 1024-character buffer. |
| `hackystl_test_Io_PrintBoundsEdgeTest` | [Io/PrintBoundsEdgeTest.cpp](Io/PrintBoundsEdgeTest.cpp) | `print_to` into a block of exactly the size it reports, for literals, numbers, floats, strings, bitsets, big integers, and styled and prefixed values. Each block is a heap allocation, so AddressSanitizer reports a write past its end. |
| `hackystl_test_Io_PrintTagEdgeTest` | [Io/PrintTagEdgeTest.cpp](Io/PrintTagEdgeTest.cpp) | Format tags a value cannot print, such as `{hex}` on a string, are rejected at compile time, for integers, floats, text, bitsets and big integers. Supported tags still print the expected text, including the eight-digit hex of a bitset. |
| `hackystl_test_Io_SStreamParseEdgeTest` | [Io/SStreamParseEdgeTest.cpp](Io/SStreamParseEdgeTest.cpp) | Integer and float parsing: decimal, `0x`/`0X` hexadecimal, signs, exponents, and hexadecimal floats with fraction digits in either letter case; single characters and character arrays; separator rules for values read from one line; too few tokens and failing tokens. |
| `hackystl_test_Json_JsonEdgeTest` | [Json/JsonEdgeTest.cpp](Json/JsonEdgeTest.cpp) | Lexer and parser error paths: unexpected characters, keyword mismatches, numbers with two points or an exponent, text that ends inside an array or object, a missing or malformed file, and numbers outside the requested type's range. |
| `hackystl_test_Filesystem_FSEdgeTest` | [Filesystem/FSEdgeTest.cpp](Filesystem/FSEdgeTest.cpp) | Missing paths for listing, permissions and status; rename into a missing directory or onto a directory; copies between directories, files and a named pipe (POSIX); `create_directory` with a separator; the extension of a file in a dotted directory; a write that the null device refuses (POSIX). |
