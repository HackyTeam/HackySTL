#pragma once

#include "Base/Result.hpp"
#include "Base/Types.hpp"
#include "Base/Utility.hpp"
#include "Vector.hpp"

/// @brief The HackySTL library namespace.
namespace hsd
{
    /// @brief Helpers behind `variable_tuple`: the per-type table, placement operations,
    /// and the handle header.
    namespace var_tuple_detail
    {
        /// @brief Type-specific operations behind one erased value.
        /// @details The address of the per-type table also identifies the
        ///          type, so typed access compares a single pointer. The table
        ///          is per allocator type, because its operations build and
        ///          destroy values through that allocator.
        /// @tparam Allocator - Allocator that builds and destroys the values.
        template <typename Allocator>
        struct vtable
        {
            /// @brief Destroys the value in `storage` through `alloc`.
            void (*destroy)(void* storage, Allocator& alloc) noexcept;
            /// @brief Copy-constructs the value into empty storage through `alloc`.
            void (*copy)(const void* from, void* to, Allocator& alloc);
            /// @brief Relocates the value into empty storage through `alloc` and
            /// destroys the source.
            void (*move)(void* from, void* to, Allocator& alloc) noexcept;
            /// @brief Size in bytes of the value type.
            usize size;
            /// @brief Alignment in bytes required by the value type.
            usize alignment;
        };

        /// @brief Constructs a `T` in empty storage through `alloc`, from `args`.
        /// @tparam T - Type of the value to construct.
        /// @tparam Allocator - Allocator that builds the value.
        /// @tparam Args - Constructor argument types.
        template <typename T, typename Allocator, typename... Args>
        constexpr T* construct_in(void* storage, Allocator& alloc, Args&&... args)
        {
            // No launder before construction: no T exists yet.
            return allocator_traits<Allocator, T>::construct(
                alloc, reinterpret_cast<T*>(storage), hsd::forward<Args>(args)...
            );
        }

        /// @brief Destroys the `T` in `storage` through `alloc`.
        /// @tparam T - Type of the value to destroy.
        /// @tparam Allocator - Allocator that destroys the value.
        template <typename T, typename Allocator>
        constexpr void destroy_in(void* storage, Allocator& alloc) noexcept
        {
            allocator_traits<Allocator, T>::destroy(
                alloc, hsd::launder(reinterpret_cast<T*>(storage))
            );
        }

        /// @brief Copies the `T` held in `from` into empty storage `to`, through `alloc`.
        /// @tparam T - Type of the value to copy.
        /// @tparam Allocator - Allocator that builds the copy.
        template <typename T, typename Allocator>
        constexpr void copy_in(const void* from, void* to, Allocator& alloc)
        {
            construct_in<T>(to, alloc, *hsd::launder(reinterpret_cast<const T*>(from)));
        }

        /// @brief Moves the `T` held in `from` into empty storage `to`, through `alloc`.
        /// @details The source is move-constructed into `to` and then destroyed.
        /// Declared `noexcept`, so a throw from the move or from the allocator's
        /// `construct` ends the program: a relocation cannot be undone.
        /// @tparam T - Type of the value to move.
        /// @tparam Allocator - Allocator that builds the new value and destroys the old one.
        template <typename T, typename Allocator>
        constexpr void move_in(void* from, void* to, Allocator& alloc) noexcept
        {
            T* _source = hsd::launder(reinterpret_cast<T*>(from));
            construct_in<T>(to, alloc, hsd::move(*_source));
            destroy_in<T>(from, alloc);
        }

        /// @brief The operation table, and identity, of `T` for one allocator type.
        /// @details Declared `inline` so every translation unit sees the same
        ///          table, and a value built in one is recognised in another.
        /// @tparam T - Value type the table describes.
        /// @tparam Allocator - Allocator that builds and destroys the values.
        template <typename T, typename Allocator>
        inline constexpr vtable<Allocator> vtable_of = {
            &destroy_in<T, Allocator>,
            &copy_in<T, Allocator>,
            &move_in<T, Allocator>,
            sizeof(T),
            alignof(T)
        };

        /// @brief Where one value lives in the buffer and how to operate on it.
        /// @tparam Allocator - Allocator that builds and destroys the value.
        template <typename Allocator>
        struct header
        {
            /// @brief Byte offset of the value from the start of the buffer.
            usize _data_vector_offset = 0;
            /// @brief Operations of the stored type, or `nullptr` when no value is held.
            const vtable<Allocator>* _vtable = nullptr;
        };

        ///
        /// @brief Returns the first offset, at or after `size`, whose address is aligned.
        ///
        /// @param data - Start of the buffer.
        /// @param size - Number of bytes already used in the buffer.
        /// @param alignment - Required alignment in bytes of the next value.
        /// @return Byte offset from `data` at which the next value starts.
        ///
        inline usize aligned_start(const uchar* data, usize size, usize alignment)
        {
            usize _address = reinterpret_cast<usize>(data + size);
            return size + (hsd::align_up(_address, alignment) - _address);
        }

        /// @brief Alignment of every byte buffer block: the larger of `max_align_t` and two
        /// pointers. MSVC's `max_align_t` is 8 bytes, but its allocator returns 16-byte aligned
        /// memory on 64-bit targets, so `max_align_t` alone would reject 16-byte types there.
        inline constexpr usize storage_alignment =
            alignof(max_align_t) > 2 * sizeof(void*) ? alignof(max_align_t) : 2 * sizeof(void*);

        /// @brief Block type that a byte buffer is allocated in, aligned for `storage_alignment`.
        struct alignas(storage_alignment) storage_unit
        {};

        ///
        /// @brief Byte allocator that asks its `Allocator` for whole `storage_unit` blocks.
        ///
        /// @details The allocator contract gives storage suitable for the requested type.
        /// A byte buffer requests `uchar`, which needs only 1-byte alignment, so a tuple
        /// would depend on whatever alignment the allocator happens to return. Requesting
        /// blocks makes the contract guarantee the alignment instead. A byte count is
        /// rounded up to whole blocks.
        ///
        /// @tparam Allocator - Allocator that provides the blocks.
        ///
        template <typename Allocator>
        class byte_buffer_allocator
        {
        private:
            /// @brief Allocator that provides the blocks.
            Allocator _inner{};

            /// @brief Number of whole blocks that hold `bytes` bytes.
            /// @param bytes - Number of bytes needed.
            /// @return Number of blocks.
            static constexpr usize blocks_for(usize bytes)
            {
                return (bytes + sizeof(storage_unit) - 1) / sizeof(storage_unit);
            }

        public:
            /// @brief Creates a byte allocator whose blocks come from a default `Allocator`.
            constexpr byte_buffer_allocator() = default;

            /// @brief Creates a byte allocator whose blocks come from a copy of `alloc`.
            /// @param alloc - Allocator copied into this byte allocator.
            constexpr byte_buffer_allocator(const Allocator& alloc)
                : _inner{alloc}
            {}

            ///
            /// @brief Allocates storage for `size` bytes, rounded up to whole blocks.
            ///
            /// @tparam T - Must be `uchar`.
            /// @param size - Number of bytes requested.
            /// @return Pointer to the bytes, started as `uchar` objects, or an allocation error.
            ///
            template <typename T>
            [[nodiscard]] constexpr auto allocate(usize size) -> result<T*, runtime_error>
            {
                static_assert(
                    is_same<T, uchar>::value, "byte_buffer_allocator allocates bytes only");

                if (size == 0)
                {
                    return static_cast<T*>(nullptr);
                }

                auto _blocks = allocator_traits<Allocator, storage_unit>::allocate(
                    _inner, blocks_for(size));

                if (_blocks.is_ok() == false)
                {
                    return _blocks.unwrap_err();
                }

                // The bytes start as `uchar` objects, so the buffer holds objects, not raw storage.
                return hsd::start_lifetime_as_array<T>(_blocks.unwrap(), size);
            }

            ///
            /// @brief Releases bytes that `allocate` returned.
            ///
            /// @tparam T - Must be `uchar`.
            /// @param ptr - Start of the allocation, or `nullptr`.
            /// @param size - Number of bytes the allocation was made for.
            /// @return An empty error option, or the allocator's own error on failure.
            ///
            template <typename T>
            constexpr auto deallocate(T* ptr, usize size) -> option_err<runtime_error>
            {
                static_assert(
                    is_same<T, uchar>::value, "byte_buffer_allocator releases bytes only");

                if (ptr == nullptr)
                {
                    return {};
                }

                return allocator_traits<Allocator, storage_unit>::deallocate(
                    _inner, reinterpret_cast<storage_unit*>(ptr), blocks_for(size));
            }
        };

        /// @brief Byte buffer type of a `variable_tuple` that uses `Allocator`.
        template <typename Allocator>
        using byte_buffer = vector<uchar, byte_buffer_allocator<Allocator>>;
    }

    /// @brief Owning handle to one value stored in a `variable_tuple` buffer.
    /// @details The handle finds its value by offset into the buffer, so the
    ///          value keeps its place when the buffer is reallocated. A copy
    ///          would need a new buffer slot, so only `variable_tuple` copies.
    /// @tparam Allocator - Allocator of the tuple that holds the value.
    template <typename Allocator>
    struct value_wrapper
    {
    private:
        /// @brief Offset and operations of the value this handle refers to.
        var_tuple_detail::header<Allocator> _type_header = {};
        /// @brief Buffer that holds the value. `rebind` updates it when the tuple moves.
        var_tuple_detail::byte_buffer<Allocator>* _data = nullptr;
        /// @brief Allocator that builds and destroys the value. `rebind` updates it
        /// when the tuple moves.
        Allocator* _alloc = nullptr;

    public:
        /// @brief Creates a handle to a value that is already constructed.
        /// @param header - Offset and operations of the value.
        /// @param ref - Buffer that holds the value. It must outlive the handle, or
        /// the handle must be rebound to another buffer.
        /// @param alloc - Allocator that built the value. It must outlive the handle, or
        /// the handle must be rebound to another allocator.
        constexpr value_wrapper(
            var_tuple_detail::header<Allocator> header,
            var_tuple_detail::byte_buffer<Allocator>& ref,
            Allocator& alloc)
            : _type_header{hsd::move(header)}, _data{&ref}, _alloc{&alloc}
        {}

        /// @brief Copying is not allowed. `variable_tuple` copies its values.
        value_wrapper(const value_wrapper&) = delete;
        /// @brief Copy assignment is not allowed. See the copy constructor.
        value_wrapper& operator=(const value_wrapper&) = delete;

        /// @brief Takes over the value. `other` is left empty and destroys nothing.
        constexpr value_wrapper(value_wrapper&& other)
            : _type_header{other._type_header}, _data{other._data}, _alloc{other._alloc}
        {
            other._type_header._vtable = nullptr;
        }

        /// @brief Move assignment is not allowed; a handle keeps its buffer slot.
        value_wrapper& operator=(value_wrapper&&) = delete;

        /// @brief Destroys the held value through the allocator. A handle that holds
        /// no value destroys nothing.
        constexpr ~value_wrapper()
        {
            if (_type_header._vtable != nullptr)
            {
                _type_header._vtable->destroy(
                    _data->data() + _type_header._data_vector_offset, *_alloc
                );
            }
        }

        /// @brief Returns mutable access to the value when it has type `U`.
        /// @tparam U - Type the value is expected to have.
        /// @return Reference to the value, or `runtime_error` when the stored type differs.
        template <typename U>
        constexpr result<reference<U>, runtime_error> value_if()
        {
            if (_type_header._vtable != &var_tuple_detail::vtable_of<U, Allocator>)
            {
                return runtime_error{"Type mismatch"};
            }

            uchar* _value = _data->data() + _type_header._data_vector_offset;
            return {*hsd::launder(reinterpret_cast<U*>(_value))};
        }

        /// @brief Returns const access to the value when it has type `U`.
        /// @tparam U - Type the value is expected to have.
        /// @return Const reference to the value, or `runtime_error` when the stored type differs.
        template <typename U>
        constexpr result<reference<const U>, runtime_error> value_if() const
        {
            if (_type_header._vtable != &var_tuple_detail::vtable_of<U, Allocator>)
            {
                return runtime_error{"Type mismatch"};
            }

            const uchar* _value = _data->data() + _type_header._data_vector_offset;
            return {*hsd::launder(reinterpret_cast<const U*>(_value))};
        }

        /// @brief Returns the offset just past the end of the value.
        constexpr usize end_offset() const
        {
            return _type_header._data_vector_offset + _type_header._vtable->size;
        }

        /// @brief Points the handle at the buffer and allocator that now belong to the tuple.
        /// @param ref - Buffer that now holds the value.
        /// @param alloc - Allocator that now builds and destroys the value.
        constexpr void rebind(var_tuple_detail::byte_buffer<Allocator>& ref, Allocator& alloc)
        {
            _data = &ref;
            _alloc = &alloc;
        }

        /// @brief Moves the value into `target` at `offset` and makes the handle refer to `target`.
        /// @details The source bytes are left destroyed. The caller must rebind the handle
        /// to the buffer that finally holds it.
        /// @param target - Buffer that receives the value.
        /// @param offset - Byte offset in `target` for the value.
        constexpr void relocate_to(var_tuple_detail::byte_buffer<Allocator>& target, usize offset)
        {
            _type_header._vtable->move(
                _data->data() + _type_header._data_vector_offset,
                target.data() + offset,
                *_alloc
            );
            _type_header._data_vector_offset = offset;
            _data = &target;
        }

        /// @brief Returns the byte offset of the value from the start of the buffer.
        /// @return Offset recorded in the handle.
        constexpr usize offset_at() const
        {
            return _type_header._data_vector_offset;
        }

        /// @brief Returns the operation table of the held value.
        /// @return The table, or `nullptr` when the handle holds no value.
        constexpr const var_tuple_detail::vtable<Allocator>* header_vtable() const
        {
            return _type_header._vtable;
        }
    };

    /// @brief Stores values of different types back to back in one byte buffer.
    /// @details Each value starts at an offset aligned for its type. `_buffer`
    ///          holds the bytes, and `_values` holds one handle per value, in the
    ///          order the values were added. The allocator builds and destroys every
    ///          value through `allocator_traits`, so its `construct` and `destroy`
    ///          hooks run for each value. The vectors draw their storage from their
    ///          own copies of the allocator.
    /// @tparam Allocator - Allocator that provides the buffer and handle storage,
    /// and builds the values.
    template <typename Allocator = allocator>
    class variable_tuple
    {
    private:
        /// @brief Allocator type that provides the storage and builds the values.
        using alloc_type = Allocator;
        /// @brief Allocator operations for the copy policy, applied to the byte buffer.
        using alloc_traits = allocator_traits<alloc_type, uchar>;
        /// @brief Byte buffer type, whose first byte is aligned for `storage_alignment`.
        using buffer_type = var_tuple_detail::byte_buffer<alloc_type>;
        /// @brief Builds and destroys every value. Handles point at it, so move
        /// operations rebind them.
        alloc_type _alloc{};
        /// @brief Raw bytes that hold every value, including alignment padding.
        /// The first byte is aligned for `storage_alignment`.
        /// @details Declared before `_values`. Members are destroyed in reverse
        /// declaration order, so the handles, which read this buffer while they
        /// destroy their values, are destroyed first.
        buffer_type _buffer{};
        /// @brief Handles, one per value, in the order the values were added.
        vector<value_wrapper<alloc_type>, alloc_type> _values{};

        /// @brief Points every handle at `_buffer` and `_alloc` after this tuple was moved.
        constexpr void _rebind_values()
        {
            for (usize _index = 0; _index < _values.size(); ++_index)
            {
                _values[_index].rebind(_buffer, _alloc);
            }
        }

        ///
        /// @brief Moves the buffer into a new one of at least `new_cap` bytes.
        ///
        /// @details Each value is relocated with its vtable instead of copying
        /// raw bytes, so types that refer to their own address stay valid.
        /// Offsets do not change, and handles refer to `_buffer` itself, so
        /// they need no update.
        ///
        constexpr void _relocate_buffer(usize new_cap)
        {
            buffer_type _fresh{_alloc};
            _fresh.reserve(new_cap);
            _fresh.resize(_buffer.size());

            _move_values_into(_fresh);
            hsd::swap(_buffer, _fresh);
        }

        ///
        /// @brief Relocates every value from `_buffer` into `target`, at the same offsets.
        ///
        /// @details `target` must already hold at least `_buffer.size()` bytes. Each
        /// value is moved with its vtable, so types that refer to their own address
        /// stay valid. The source bytes are left destroyed.
        ///
        /// @param target - Buffer that receives the values.
        ///
        constexpr void _move_values_into(buffer_type& target)
        {
            for (usize _index = 0; _index < _values.size(); ++_index)
            {
                const auto& _value = _values[_index];
                _value.header_vtable()->move(
                    _buffer.data() + _value.offset_at(),
                    target.data() + _value.offset_at(),
                    _alloc
                );
            }
        }

        /// @brief Removes the values in `[first, last)` and packs the others into a new buffer.
        /// @details Erased values are destroyed. Survivors are relocated in order with their
        /// vtable, at offsets aligned for their types in the new buffer, so every value keeps
        /// its alignment after the bytes before it are removed.
        /// @param first - Index of the first value to erase.
        /// @param last - Index one past the last value to erase.
        constexpr void _erase_values(usize first, usize last)
        {
            usize _worst = 0;

            for (usize _index = 0; _index < _values.size(); ++_index)
            {
                if (_index < first || _index >= last)
                {
                    const auto* _type = _values[_index].header_vtable();
                    _worst += _type->size + _type->alignment - 1;
                }
            }

            vector<value_wrapper<alloc_type>, alloc_type> _survivors{_alloc};
            _survivors.reserve(_values.size() - (last - first));

            for (usize _index = 0; _index < _values.size(); ++_index)
            {
                if (_index < first || _index >= last)
                {
                    _survivors.emplace_back(hsd::move(_values[_index]));
                }
            }

            // Destroys the erased values. The survivors were emptied by the moves above.
            _values.clear();

            buffer_type _fresh{_alloc};
            _fresh.reserve(_worst);

            for (usize _index = 0; _index < _survivors.size(); ++_index)
            {
                auto& _handle = _survivors[_index];
                const auto* _type = _handle.header_vtable();
                usize _start = var_tuple_detail::aligned_start(
                    _fresh.data(), _fresh.size(), _type->alignment);

                _fresh.resize(_start + _type->size);
                _handle.relocate_to(_fresh, _start);
            }

            hsd::swap(_buffer, _fresh);
            _values = hsd::move(_survivors);
            _rebind_values();
        }

    public:
        /// @brief Iterator over the value handles, as returned by `to_value_span`.
        using iterator = span_detail::iterator<value_wrapper<alloc_type>*>;

        /// @brief Constructs an empty tuple with a default-constructed allocator.
        constexpr variable_tuple() = default;

        /// @brief Constructs an empty tuple whose storage and values use `alloc`.
        /// @param alloc - Allocator copied into the tuple and into its vectors.
        explicit constexpr variable_tuple(const alloc_type& alloc)
            : _alloc{alloc}, _buffer{alloc}, _values{alloc}
        {}

        ///
        /// @brief Deep-copies every value into a new buffer at the same offsets.
        ///
        /// @details The copy's allocator comes from `select_on_container_copy_construction`.
        ///
        /// @param other - Tuple whose values are copied.
        ///
        constexpr variable_tuple(const variable_tuple& other)
            : variable_tuple{alloc_traits::select_on_container_copy_construction(other._alloc)}
        {
            _buffer.reserve(other._buffer.size());
            _buffer.resize(other._buffer.size());

            for (usize _index = 0; _index < other._values.size(); ++_index)
            {
                const auto& _source = other._values[_index];
                usize _offset = _source.offset_at();

                _source.header_vtable()->copy(
                    other._buffer.data() + _offset, _buffer.data() + _offset, _alloc
                );
                _values.emplace_back(
                    var_tuple_detail::header<alloc_type>{
                        ._data_vector_offset = _offset,
                        ._vtable = _source.header_vtable()
                    }, _buffer, _alloc
                );
            }
        }

        ///
        /// @brief Takes over the values, buffer and allocator without copying the values.
        ///
        /// @param other - Tuple left empty.
        ///
        constexpr variable_tuple(variable_tuple&& other)
            : _alloc{other._alloc},
              _buffer{hsd::move(other._buffer)},
              _values{hsd::move(other._values)}
        {
            _rebind_values();
        }

        ///
        /// @brief Replaces the values with a deep copy of `rhs`.
        ///
        /// @param rhs - Tuple whose values are copied.
        /// @return Reference to this tuple.
        ///
        constexpr variable_tuple& operator=(const variable_tuple& rhs)
        {
            if (this != &rhs)
            {
                variable_tuple _copy{rhs};
                *this = hsd::move(_copy);
            }

            return *this;
        }

        ///
        /// @brief Destroys this tuple's values and takes over those, and the allocator, of `rhs`.
        ///
        /// @param rhs - Tuple left empty. It takes over this tuple's allocator.
        /// @return Reference to this tuple.
        ///
        constexpr variable_tuple& operator=(variable_tuple&& rhs)
        {
            if (this != &rhs)
            {
                clear();
                hsd::swap(_alloc, rhs._alloc);
                _values = hsd::move(rhs._values);
                _buffer = hsd::move(rhs._buffer);
                _rebind_values();
            }

            return *this;
        }

        /// @brief Destroys every value. The member vectors then release their storage.
        /// @details The members are destroyed in reverse declaration order, so the
        /// handles are destroyed, and their values with them, before `_buffer` is released.
        constexpr ~variable_tuple() = default;

        /// @brief Returns a copy of the allocator that provides the storage and builds the values.
        /// @return The allocator this tuple allocates through.
        constexpr alloc_type get_allocator() const
        {
            return _alloc;
        }

        /// @brief Returns the handle of the value at `index` without bounds checking.
        /// @param index - Zero-based position of the value.
        /// @return Mutable reference to the handle.
        /// @note Undefined behavior if `index` is out of range.
        constexpr auto& at_unchecked(usize index)
        {
            return _values[index];
        }

        /// @brief Returns the handle of the value at `index` without bounds checking.
        /// @param index - Zero-based position of the value.
        /// @return Const reference to the handle.
        /// @note Undefined behavior if `index` is out of range.
        constexpr const auto& at_unchecked(usize index) const
        {
            return _values[index];
        }

        /// @brief Returns the handle of the value at `index` without bounds checking.
        /// @param index - Zero-based position of the value.
        /// @return Mutable reference to the handle.
        /// @note Undefined behavior if `index` is out of range.
        constexpr auto& operator[](usize index)
        {
            return at_unchecked(index);
        }

        /// @brief Returns the handle of the value at `index` without bounds checking.
        /// @param index - Zero-based position of the value.
        /// @return Const reference to the handle.
        /// @note Undefined behavior if `index` is out of range.
        constexpr auto& operator[](usize index) const
        {
            return at_unchecked(index);
        }

        /// @brief Returns the handle of the first value.
        /// @return Mutable reference to the first handle.
        /// @note Undefined behavior when the tuple is empty.
        constexpr auto& front()
        {
            return _values.front();
        }

        /// @brief Returns the handle of the first value.
        /// @return Const reference to the first handle.
        /// @note Undefined behavior when the tuple is empty.
        constexpr auto& front() const
        {
            return _values.front();
        }

        /// @brief Returns the handle of the last value.
        /// @return Mutable reference to the last handle.
        /// @note Undefined behavior when the tuple is empty.
        constexpr auto& back()
        {
            return _values.back();
        }

        /// @brief Returns the handle of the last value.
        /// @return Const reference to the last handle.
        /// @note Undefined behavior when the tuple is empty.
        constexpr auto& back() const
        {
            return _values.back();
        }

        /// @brief Returns the handle of the value at `index`, with bounds checking.
        /// @param index - Zero-based position of the value.
        /// @return A reference to the handle, or an error when `index` is out of range.
        constexpr auto at(usize index)
        {
            return _values.at(index);
        }

        /// @brief Returns the handle of the value at `index`, with bounds checking.
        /// @param index - Zero-based position of the value.
        /// @return A const reference to the handle, or an error when `index` is out of range.
        constexpr auto at(usize index) const
        {
            return _values.at(index);
        }

        ///
        /// @brief Ensures the buffer can hold `new_cap` bytes without growing.
        ///
        /// @param new_cap - Minimum buffer capacity in bytes.
        /// @note Reallocates when `new_cap` exceeds the current capacity.
        ///
        constexpr void reserve(usize new_cap)
        {
            if (new_cap > _buffer.capacity())
            {
                _relocate_buffer(new_cap);
            }
        }

        ///
        /// @brief Sets the buffer size in bytes.
        ///
        /// @details Shrinking destroys every value that is not wholly inside
        /// the new size. Growing adds zeroed bytes and no values.
        ///
        /// @param new_size - New buffer size in bytes.
        ///
        constexpr void resize(usize new_size)
        {
            if (new_size < _buffer.size())
            {
                while (_values.size() > 0 && _values.back().end_offset() > new_size)
                {
                    _values.pop_back();
                }

                _buffer.resize(new_size);
            }
            else
            {
                reserve(new_size);
                _buffer.resize(new_size);
            }
        }

        ///
        /// @brief Releases spare buffer capacity.
        ///
        /// @details The new capacity is rounded up to a power of two, as in
        /// `reserve`, so it can be larger than the buffer size. The bytes move only
        /// when that rounded capacity is smaller than the current one, because a move
        /// invalidates references into the tuple.
        ///
        constexpr void shrink_to_fit()
        {
            _values.shrink_to_fit();

            const usize _rounded = _buffer.size() == 0 ? 0 : pow2_ceil(_buffer.size());

            if (_rounded < _buffer.capacity())
            {
                _relocate_buffer(_buffer.size());
            }
        }

        /// @brief Appends a value constructed from `val`.
        /// @tparam T - Type of the argument. Reference types are decayed to the stored type.
        /// @param val - Value to append, copied or moved according to its category.
        template <typename T>
        constexpr void push_back(T&& val)
        {
            emplace_back<decay_t<T>>(forward<T>(val));
        }

        ///
        /// @brief Constructs a `T` at the end of the buffer, aligned for `T`.
        ///
        /// @details When the buffer has room for the worst-case padding before `T`,
        /// `T` is built in place. Otherwise the buffer moves: `T` is built in the new
        /// buffer while the old one still holds the arguments, and only then are the
        /// existing values moved over. So `args` may refer to values of this tuple.
        ///
        /// @tparam T - Type of the value to construct.
        /// @tparam Args - Constructor argument types forwarded to `T`.
        /// @param args - Arguments forwarded to `T`'s constructor.
        ///
        template <typename T, typename... Args>
        constexpr void emplace_back(Args&&... args)
        {
            static_assert(alignof(T) <= var_tuple_detail::storage_alignment,
                "variable_tuple cannot store over-aligned types");

            const usize _worst = _buffer.size() + alignof(T) - 1 + sizeof(T);
            usize _start = 0;

            if (_worst <= _buffer.capacity())
            {
                _start = var_tuple_detail::aligned_start(
                    _buffer.data(), _buffer.size(), alignof(T));

                _buffer.resize(_start + sizeof(T));
                var_tuple_detail::construct_in<T>(
                    _buffer.data() + _start, _alloc, hsd::forward<Args>(args)...
                );
            }
            else
            {
                buffer_type _fresh{_alloc};
                _fresh.reserve(_worst);
                _fresh.resize(_buffer.size());

                _start = var_tuple_detail::aligned_start(
                    _fresh.data(), _fresh.size(), alignof(T));

                _fresh.resize(_start + sizeof(T));
                var_tuple_detail::construct_in<T>(
                    _fresh.data() + _start, _alloc, hsd::forward<Args>(args)...
                );

                _move_values_into(_fresh);
                hsd::swap(_buffer, _fresh);
            }

            _values.emplace_back(
                var_tuple_detail::header<alloc_type>{
                    ._data_vector_offset = _start,
                    ._vtable = &var_tuple_detail::vtable_of<T, alloc_type>
                }, _buffer, _alloc
            );
        }

        /// @brief Destroys every value and empties the buffer. Capacity is kept.
        constexpr void clear()
        {
            _values.clear();
            _buffer.clear();
        }

        /// @brief Destroys the last value and removes its bytes. Does nothing when empty.
        constexpr void pop_back() noexcept
        {
            if (_values.size() == 0)
            {
                return;
            }

            usize _val_offset = _values.back().offset_at();
            _values.pop_back();
            _buffer.erase_for(_buffer.begin() + _val_offset, _buffer.end()).unwrap();
        }

        /// @brief Returns a non-owning mutable span over the value handles.
        /// @return Mutable span covering every handle.
        constexpr auto to_value_span()
        {
            return _values.to_span();
        }

        /// @brief Returns a non-owning const span over the value handles.
        /// @return Const span covering every handle.
        constexpr auto to_value_span() const
        {
            return _values.to_span();
        }

        /// @brief Returns a non-owning mutable span over the raw buffer bytes.
        /// @return Mutable span covering every byte, including padding.
        constexpr auto to_buffer_span()
        {
            return _buffer.to_span();
        }

        /// @brief Returns a non-owning const span over the raw buffer bytes.
        /// @return Const span covering every byte, including padding.
        constexpr auto to_buffer_span() const
        {
            return _buffer.to_span();
        }

        /// @brief Erases the value at `pos`. The values after it move down.
        /// @param pos - Iterator from `to_value_span()` of this tuple, at a value.
        /// @return An iterator to the value that followed the erased one, or a `runtime_error`
        /// error when `pos` is not at a value.
        /// @note Invalidates iterators, handles, and references into the tuple.
        constexpr auto erase(iterator pos) -> result<iterator, runtime_error>
        {
            isize _index = pos - to_value_span().begin();

            if (_index < 0 || static_cast<usize>(_index) >= _values.size())
            {
                return runtime_error{"Tried to access an element out of bounds"};
            }

            auto _next = pos;
            ++_next;
            return erase_for(pos, _next);
        }

        /// @brief Erases the values in the half-open range `[from, to)`.
        /// @param from - Iterator from `to_value_span()` of this tuple, at the first
        /// value to erase.
        /// @param to - Iterator from `to_value_span()` of this tuple, one past the
        /// last value to erase.
        /// @return An iterator to the value that followed the range, or a `runtime_error`
        /// when the range is reversed or lies outside the tuple.
        /// @note Invalidates iterators, handles, and references into the tuple.
        constexpr auto erase_for(iterator from, iterator to)
            -> result<iterator, runtime_error>
        {
            auto _begin = to_value_span().begin();
            isize _first = from - _begin;
            isize _last = to - _begin;

            if (_first < 0 || _last < _first || static_cast<usize>(_last) > _values.size())
            {
                return runtime_error{"Tried to access an element out of bounds"};
            }

            if (_first != _last)
            {
                _erase_values(static_cast<usize>(_first), static_cast<usize>(_last));
            }

            return iterator{_values.data() + _first};
        }
    };
} // namespace hsd
