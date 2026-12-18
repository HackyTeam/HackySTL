#pragma once

/// @file Any.hpp
/// @brief Copyable type-erased value storage with a small inline buffer.
/// @details Owns one erased value, supports checked typed access, pointer
/// access, type queries, reset, swap, and in-place construction. Small
/// nothrow-movable values live inside the `any` itself. Larger ones live in one
/// heap block from the `Allocator` template parameter, which follows the same
/// allocator contract as `vector`. Holding an `int`, a pointer or a short string
/// view never allocates.

#include "../Base/Allocator.hpp"
#include "Reference.hpp"

/// @brief The HackySTL library namespace.
namespace hsd
{
    /// @brief Implementation details behind `any`: inline or heap storage and per-type operations.
    namespace any_detail
    {
        /// @brief Bytes of inline storage inside every `any`.
        inline constexpr usize buffer_size = 3 * sizeof(void*);

        /// @brief Tells whether a value of type `T` is stored inside the `any`.
        /// @details The value must fit, be no more aligned than a pointer and
        ///          relocate without throwing, because moving an `any` moves
        ///          its inline value.
        template <typename T>
        inline constexpr bool stored_inline = (
            sizeof(T) <= buffer_size
            && alignof(T) <= alignof(void*)
            && hsd::is_nothrow_constructible<T, T&&>::value
        );

        /// @brief Inline bytes or the owning pointer of a heap-held value.
        union storage
        {
            /// @brief Heap allocation holding the value, for large types.
            void* heap;
            /// @brief Inline bytes holding the value, for small types.
            alignas(void*) unsigned char bytes[buffer_size];
        };

        /// @brief Type-specific operations behind one erased value.
        /// @details The address of the per-type table also identifies the
        ///          type, so typed access compares a single pointer. Heap blocks
        ///          are released through the owner's allocator, so each allocator
        ///          type has its own tables.
        /// @tparam Allocator - Allocator type that provides heap-held values.
        template <typename Allocator>
        struct vtable
        {
            /// @brief Destroys the value and releases its heap block, if any.
            void (*destroy)(storage&, Allocator& alloc) noexcept;
            /// @brief Copy-constructs the value into empty storage, allocating through `alloc`.
            void (*copy)(const storage& from, storage& to, Allocator& alloc);
            /// @brief Relocates the value into empty storage through `alloc` and empties `from`.
            void (*move)(storage& from, storage& to, Allocator& alloc) noexcept;
        };

        /// @brief Address of the value of type `T` held in `s`.
        template <typename T>
        constexpr T* address(storage& s) noexcept
        {
            if constexpr (stored_inline<T>)
            {
                return hsd::launder(reinterpret_cast<T*>(s.bytes));
            }
            else
            {
                return static_cast<T*>(s.heap);
            }
        }

        /// @brief Const overload of `address`.
        template <typename T>
        constexpr const T* address(const storage& s) noexcept
        {
            if constexpr (stored_inline<T>)
            {
                return hsd::launder(reinterpret_cast<const T*>(s.bytes));
            }
            else
            {
                return static_cast<const T*>(s.heap);
            }
        }

        /// @brief Constructs a `T` in empty storage from `args`, through `alloc`.
        /// @details Inline values are constructed in place. A heap-held value gets
        ///          its block from `alloc` first. Construction goes through
        ///          `allocator_traits`, as in `vector`.
        template <typename T, typename Allocator, typename... Args>
        constexpr T* construct_in(storage& s, Allocator& alloc, Args&&... args)
        {
            if constexpr (stored_inline<T>)
            {
                // No launder before construction: no T exists yet, and the
                // pointer returned by construct is the new object.
                return allocator_traits<Allocator, T>::construct(
                    alloc, reinterpret_cast<T*>(s.bytes), hsd::forward<Args>(args)...
                );
            }
            else
            {
                T* _block = allocator_traits<Allocator, T>::allocate(alloc, 1).unwrap();
                T* _value = allocator_traits<Allocator, T>::construct(
                    alloc, _block, hsd::forward<Args>(args)...
                );
                s.heap = _value;
                return _value;
            }
        }

        /// @brief Destroys the `T` in `s` and releases its heap block through `alloc`.
        template <typename T, typename Allocator>
        constexpr void destroy_in(storage& s, Allocator& alloc) noexcept
        {
            T* _value = address<T>(s);
            allocator_traits<Allocator, T>::destroy(alloc, _value);

            if constexpr (!stored_inline<T>)
            {
                allocator_traits<Allocator, T>::deallocate(alloc, _value, 1).unwrap();
            }
        }

        /// @brief Copies the `T` held in `from` into empty storage `to`, through `alloc`.
        template <typename T, typename Allocator>
        constexpr void copy_in(const storage& from, storage& to, Allocator& alloc)
        {
            construct_in<T>(to, alloc, *address<T>(from));
        }

        /// @brief Moves the `T` held in `from` into empty storage `to`, through `alloc`.
        /// @details Heap-held values keep their address. Inline values are
        ///          move-constructed and the source is destroyed, both through the
        ///          allocator's hooks, the same way `VarTuple` relocates a value.
        template <typename T, typename Allocator>
        constexpr void move_in(
            storage& from, storage& to, [[maybe_unused]] Allocator& alloc
        ) noexcept
        {
            if constexpr (stored_inline<T>)
            {
                construct_in<T>(to, alloc, hsd::move(*address<T>(from)));
                destroy_in<T, Allocator>(from, alloc);
            }
            else
            {
                to.heap = from.heap;
            }
        }

        /// @brief The operation table, and identity, of `T` for one allocator type.
        template <typename T, typename Allocator>
        inline constexpr vtable<Allocator> vtable_of = {
            &destroy_in<T, Allocator>, &copy_in<T, Allocator>, &move_in<T, Allocator>
        };
    } // namespace any_detail

    /// @brief Copyable container for one value of any copy-constructible type.
    /// @details Like `vector`, the `any` keeps its allocator with its storage.
    ///          Copies select an allocator through `allocator_traits`, while
    ///          moves and swaps carry the allocator along with the value.
    /// @tparam Allocator - Allocator that provides heap-held values.
    template <typename Allocator = allocator>
    class any
    {
    private:
        /// @brief Allocator type that provides heap-held values.
        using alloc_type = Allocator;
        /// @brief Allocator operations for the copy policy. The held object's type is applied per call.
        using alloc_traits = allocator_traits<alloc_type, uchar>;
        /// @brief Allocator that provides the heap block of the held value.
        HSD_NO_UNIQUE_ADDRESS alloc_type _alloc{};
        /// @brief Inline bytes or heap pointer of the held value.
        any_detail::storage _store;
        /// @brief Operation table of the held type, or null when empty.
        const any_detail::vtable<alloc_type>* _table = nullptr;

        /// @brief Gets the held value when it is a `U`.
        /// @return Pointer to the value, or null when empty or another type.
        template <typename U>
        constexpr U* _value_if()
        {
            if (_table != &any_detail::vtable_of<U, alloc_type>)
            {
                return nullptr;
            }

            return any_detail::address<U>(_store);
        }

        /// @brief Const overload of `_value_if`.
        /// @return Pointer to the value, or null when empty or another type.
        template <typename U>
        constexpr const U* _value_if() const
        {
            if (_table != &any_detail::vtable_of<U, alloc_type>)
            {
                return nullptr;
            }

            return any_detail::address<U>(_store);
        }

        /// @brief Takes over the value of `other`, which must leave empty.
        /// @details This must be empty. The value moves through `_alloc`, so the caller
        ///          first makes `_alloc` equal to the allocator of `other`.
        constexpr void _take(any& other) noexcept
        {
            if (other._table != nullptr)
            {
                other._table->move(other._store, _store, _alloc);
                _table = hsd::exchange(other._table, nullptr);
            }
        }

    public:
        /// @brief Constructs an empty any with a default-constructed allocator.
        constexpr any() noexcept requires (DefaultConstructible<alloc_type>) = default;

        /// @brief Constructs an empty any whose heap blocks come from `alloc`.
        /// @param alloc - Allocator copied and used for heap-held values.
        explicit constexpr any(const alloc_type& alloc) noexcept
            : _alloc{alloc}
        {}

        /// @brief Stores a copy of `other`, using a default-constructed allocator.
        /// @tparam T Copy-constructible value type.
        /// @param other Value moved into the any.
        template <typename T>
        requires (
            !IsSame<T, any> && !IsSame<T, alloc_type>
            && CopyConstructible<T> && DefaultConstructible<alloc_type>
        )
        constexpr any(T other)
        {
            any_detail::construct_in<T>(_store, _alloc, hsd::move(other));
            _table = &any_detail::vtable_of<T, alloc_type>;
        }

        /// @brief Stores a copy of `other`, allocating heap blocks through `alloc`.
        /// @tparam T Copy-constructible value type.
        /// @param other Value moved into the any.
        /// @param alloc Allocator copied and used for heap-held values.
        template <typename T>
        requires (!IsSame<T, any> && CopyConstructible<T>)
        constexpr any(T other, const alloc_type& alloc)
            : _alloc{alloc}
        {
            any_detail::construct_in<T>(_store, _alloc, hsd::move(other));
            _table = &any_detail::vtable_of<T, alloc_type>;
        }

        /// @brief Copies the value held by `other`, if any.
        /// @details The copy's allocator comes from `select_on_container_copy_construction`.
        /// @param other Source any.
        constexpr any(const any& other)
            : _alloc{alloc_traits::select_on_container_copy_construction(other._alloc)}
        {
            if (other._table != nullptr)
            {
                other._table->copy(other._store, _store, _alloc);
                _table = other._table;
            }
        }

        /// @brief Takes the allocator and value of `other`, leaving it empty.
        /// @param other Source any.
        constexpr any(any&& other) noexcept
            : _alloc{other._alloc}
        {
            _take(other);
        }

        /// @brief Destroys the held value.
        constexpr ~any()
        {
            reset();
        }

        /// @brief Replaces the held value with a copy of, or the value of, `rhs`.
        /// @param rhs Source passed by value, so it is already copied or moved.
        /// @return `*this`.
        constexpr any& operator=(any rhs) noexcept
        {
            this->swap(rhs);
            return *this;
        }

        /// @brief Returns a checked reference to the held `T`.
        /// @tparam T Requested type.
        /// @return A reference, or `runtime_error` when another type is held.
        template <typename T>
        constexpr auto cast_to()
            -> result<reference<T>, runtime_error>
        {
            using type = typename remove_pointer<T>::type;

            if (auto* p_value = _value_if<type>())
            {
                return reference<T>{*p_value};
            }
            else
            {
                return runtime_error{"Illegal casting:\nCannot cast into different type"};
            }
        }

        /// @brief Returns a checked const reference to the held `T`.
        /// @tparam T Requested type.
        /// @return A const reference, or `runtime_error` when another type is held.
        template <typename T>
        constexpr auto cast_to() const
            -> result<reference<const T>, runtime_error>
        {
            using type = typename remove_pointer<T>::type;

            if (auto* p_value = _value_if<type>())
            {
                return reference<const T>{*p_value};
            }
            else
            {
                return runtime_error{"Illegal casting:\nCannot cast into different type"};
            }
        }

        /// @brief Returns a pointer to the held `T`.
        /// @tparam T Requested type.
        /// @return The pointer, or null when another type or nothing is held.
        template <typename T>
        constexpr T* cast_if()
        {
            return _value_if<T>();
        }

        /// @brief Returns a pointer to the held `T` through a const `any`.
        /// @tparam T Requested type.
        /// @return A const pointer, or null when another type or nothing is held.
        template <typename T>
        constexpr const T* cast_if() const
        {
            return _value_if<T>();
        }

        /// @brief Tells whether the held value is exactly a `T`.
        /// @tparam T Type to test.
        /// @return True when a `T` is held.
        template <typename T>
        constexpr bool holds_type() const
        {
            return _value_if<T>() != nullptr;
        }

        /// @brief Exchanges the held values and allocators.
        /// @param other Any to exchange with.
        constexpr void swap(any& other) noexcept
        {
            if (this == &other)
            {
                return;
            }

            any _tmp{_alloc};
            _tmp._take(*this);
            _alloc = other._alloc;
            this->_take(other);
            other._alloc = _tmp._alloc;
            other._take(_tmp);
        }

        /// @brief Exchanges two any objects.
        friend void swap(any& lhs, any& rhs) noexcept
        {
            lhs.swap(rhs);
        }

        /// @brief Replaces the held value with a `T` built from `args`.
        /// @details The new value is built before the old one is released, so
        ///          `args` may refer to the old value.
        /// @tparam T Type to construct.
        /// @param args Constructor arguments.
        template <typename T, typename... Args>
        constexpr void emplace(Args&&... args)
        {
            any _fresh{_alloc};
            any_detail::construct_in<T>(
                _fresh._store, _fresh._alloc, hsd::forward<Args>(args)...
            );
            _fresh._table = &any_detail::vtable_of<T, alloc_type>;
            this->swap(_fresh);
        }

        /// @brief Tells whether a value is held.
        /// @return True unless empty.
        constexpr bool has_value() const
        {
            return _table != nullptr;
        }

        /// @brief Destroys the held value, if any.
        constexpr void reset()
        {
            if (_table != nullptr)
            {
                _table->destroy(_store, _alloc);
                _table = nullptr;
            }
        }

        /// @brief Returns a copy of the allocator that provides heap-held values.
        /// @return The allocator this any allocates through.
        constexpr alloc_type get_allocator() const
        {
            return _alloc;
        }
    };
}
