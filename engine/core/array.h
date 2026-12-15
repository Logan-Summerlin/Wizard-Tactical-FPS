// Array<T>: growable contiguous array backed by a grim::Allocator.
//
//   * Default allocator: heap_allocator(MemTag::Core); pass a MemTag or an
//     Allocator& to attribute memory elsewhere.
//   * Move-only. Copy explicitly with copy_from() so accidental per-frame
//     copies cannot happen.
//   * Growth doubles the capacity (minimum 8). reserve() up front in
//     load-time code; per-frame code must not grow arrays.
//   * Bounds are checked with GRIM_ASSERT in operator[].
//   * Out of memory is fatal (mem_out_of_memory).
#pragma once

#include <cstring>
#include <new>
#include <span>
#include <type_traits>
#include <utility>

#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

template <typename T>
using Span = std::span<T>;

template <typename T>
class Array {
public:
    using value_type = T;

    constexpr Array() = default;
    explicit Array(MemTag tag) : allocator_(&heap_allocator(tag)) {}
    explicit Array(Allocator& allocator) : allocator_(&allocator) {}
    ~Array() { release(); }

    Array(const Array&) = delete;
    Array& operator=(const Array&) = delete;
    Array(Array&& other) noexcept { steal(other); }
    Array& operator=(Array&& other) noexcept {
        if (this != &other) {
            release();
            steal(other);
        }
        return *this;
    }

    void copy_from(Span<const T> items) {
        // `items` may be a slice of this array (or all of it): copy it out
        // before clear() destroys the elements it views.
        if (!items.empty() && items.data() >= data_ && items.data() < data_ + size_) {
            Array copy(*allocator_or_default());
            copy.copy_from(items);
            clear();
            append(copy.span());
            return;
        }
        clear();
        reserve(items.size());
        for (usize i = 0; i < items.size(); ++i) new (data_ + i) T(items[i]);
        size_ = items.size();
    }
    void copy_from(const Array& other) { copy_from(other.span()); }

    // -- Capacity --------------------------------------------------------
    usize size() const { return size_; }
    usize capacity() const { return capacity_; }
    bool empty() const { return size_ == 0; }
    usize size_bytes() const { return size_ * sizeof(T); }

    void reserve(usize new_capacity) {
        if (new_capacity <= capacity_) return;
        reallocate(new_capacity);
    }

    // Grows/shrinks to `new_size`; new elements are value-initialised.
    void resize(usize new_size) {
        if (new_size > capacity_) reallocate(grow_capacity(new_size));
        for (usize i = size_; i < new_size; ++i) new (data_ + i) T();
        destroy_range(new_size, size_);
        size_ = new_size;
    }
    void resize(usize new_size, const T& value) {
        if (new_size > capacity_) {
            // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): value may live inside this array
            T copy(value);
            reallocate(grow_capacity(new_size));
            for (usize i = size_; i < new_size; ++i) new (data_ + i) T(copy);
        } else {
            for (usize i = size_; i < new_size; ++i) new (data_ + i) T(value);
        }
        destroy_range(new_size, size_);
        size_ = new_size;
    }
    // Grows without initialising trivially constructible elements (for bulk
    // fills such as file reads).
    void resize_uninitialized(usize new_size) {
        static_assert(std::is_trivially_default_constructible_v<T> && std::is_trivially_destructible_v<T>,
                      "resize_uninitialized requires trivial T");
        if (new_size > capacity_) reallocate(grow_capacity(new_size));
        size_ = new_size;
    }

    void clear() {
        destroy_range(0, size_);
        size_ = 0;
    }
    // Frees the storage.
    void reset() { release(); }

    void shrink_to_fit() {
        if (size_ == capacity_) return;
        if (size_ == 0) {
            release();
            return;
        }
        reallocate(size_);
    }

    // -- Element access ----------------------------------------------------
    T& operator[](usize index) {
        GRIM_ASSERTF(index < size_, "Array index %zu out of range (size %zu)", index, size_);
        return data_[index];
    }
    const T& operator[](usize index) const {
        GRIM_ASSERTF(index < size_, "Array index %zu out of range (size %zu)", index, size_);
        return data_[index];
    }
    T& front() { return (*this)[0]; }
    const T& front() const { return (*this)[0]; }
    T& back() { return (*this)[size_ - 1]; }
    const T& back() const { return (*this)[size_ - 1]; }
    T* data() { return data_; }
    const T* data() const { return data_; }
    T* begin() { return data_; }
    T* end() { return data_ + size_; }
    const T* begin() const { return data_; }
    const T* end() const { return data_ + size_; }
    Span<T> span() { return Span<T>(data_, size_); }
    Span<const T> span() const { return Span<const T>(data_, size_); }
    // NOLINTBEGIN(google-explicit-constructor): implicit by design, an Array is passed where a Span is taken
    operator Span<T>() { return span(); }
    operator Span<const T>() const { return span(); }
    // NOLINTEND(google-explicit-constructor)

    // -- Modifiers -----------------------------------------------------------
    T& push_back(const T& value) { return emplace_back(value); }
    T& push_back(T&& value) { return emplace_back(std::move(value)); }

    template <typename... Args>
    T& emplace_back(Args&&... args) {
        if (size_ == capacity_) {
            // Construct into the new buffer before moving the old elements so
            // arguments that reference our own storage stay valid.
            const usize new_capacity = grow_capacity(size_ + 1);
            T* new_data = allocate(new_capacity);
            new (static_cast<void*>(new_data + size_)) T(std::forward<Args>(args)...);
            move_elements(new_data, data_, size_);
            free_storage();
            data_ = new_data;
            capacity_ = new_capacity;
        } else {
            new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
        }
        return data_[size_++];
    }

    void append(Span<const T> items) {
        if (items.empty()) return;
        // Guard against appending a slice of ourselves while reallocating.
        if (size_ + items.size() > capacity_ && items.data() >= data_ && items.data() < data_ + size_) {
            Array copy(*allocator_or_default());
            copy.copy_from(items);
            append(copy.span());
            return;
        }
        if (size_ + items.size() > capacity_) reserve(grow_capacity(size_ + items.size()));
        for (usize i = 0; i < items.size(); ++i) new (data_ + size_ + i) T(items[i]);
        size_ += items.size();
    }

    void pop_back() {
        GRIM_ASSERT(size_ > 0);
        --size_;
        data_[size_].~T();
    }

    // Inserts before `index` (index == size() appends), shifting the tail.
    T& insert(usize index, const T& value) {
        GRIM_ASSERTF(index <= size_, "Array insert index %zu out of range (size %zu)", index, size_);
        T copy(value);
        if (size_ == capacity_) reallocate(grow_capacity(size_ + 1));
        if (index == size_) {
            new (data_ + size_) T(std::move(copy));
        } else {
            new (data_ + size_) T(std::move(data_[size_ - 1]));
            for (usize i = size_ - 1; i > index; --i) data_[i] = std::move(data_[i - 1]);
            data_[index] = std::move(copy);
        }
        ++size_;
        return data_[index];
    }

    // Removes the element at `index`, preserving order.
    void erase(usize index) {
        GRIM_ASSERTF(index < size_, "Array erase index %zu out of range (size %zu)", index, size_);
        for (usize i = index; i + 1 < size_; ++i) data_[i] = std::move(data_[i + 1]);
        pop_back();
    }

    // Removes the element at `index` by moving the last element into it (O(1)).
    void erase_swap(usize index) {
        GRIM_ASSERTF(index < size_, "Array erase index %zu out of range (size %zu)", index, size_);
        if (index != size_ - 1) data_[index] = std::move(data_[size_ - 1]);
        pop_back();
    }

    // Index of the first element equal to `value`, or -1.
    isize find_index(const T& value) const {
        for (usize i = 0; i < size_; ++i) {
            if (data_[i] == value) return static_cast<isize>(i);
        }
        return -1;
    }
    bool contains(const T& value) const { return find_index(value) >= 0; }

    Allocator& allocator() const { return *allocator_or_default(); }

private:
    Allocator* allocator_or_default() const { return allocator_ ? allocator_ : &heap_allocator(MemTag::Core); }

    usize grow_capacity(usize required) const {
        usize capacity = capacity_ ? capacity_ * 2 : 8;
        while (capacity < required) capacity *= 2;
        return capacity;
    }

    // T may itself be a pointer (Array<Cvar*>): sizeof(T) of a pointer type is intended below.
    // NOLINTBEGIN(bugprone-sizeof-expression): see above
    T* allocate(usize count) {
        if (count > static_cast<usize>(-1) / sizeof(T)) mem_out_of_memory(static_cast<usize>(-1), MemTag::Core);
        void* p =
            allocator_or_default()->alloc(count * sizeof(T), alignof(T) < kMemMinAlign ? kMemMinAlign : alignof(T));
        if (!p) mem_out_of_memory(count * sizeof(T), MemTag::Core);
        return static_cast<T*>(p);
    }

    static void move_elements(T* dst, T* src, usize count) {
        if constexpr (std::is_trivially_copyable_v<T>) {
            if (count) std::memcpy(static_cast<void*>(dst), static_cast<const void*>(src), count * sizeof(T));
        } else {
            for (usize i = 0; i < count; ++i) {
                new (dst + i) T(std::move(src[i]));
                src[i].~T();
            }
        }
    }

    void reallocate(usize new_capacity) {
        T* new_data = allocate(new_capacity);
        move_elements(new_data, data_, size_);
        free_storage();
        data_ = new_data;
        capacity_ = new_capacity;
    }

    void destroy_range(usize begin, usize end) {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (usize i = begin; i < end; ++i) data_[i].~T();
        } else {
            GRIM_UNUSED(begin);
            GRIM_UNUSED(end);
        }
    }

    void free_storage() {
        if (data_) allocator_or_default()->free(data_);
    }
    // NOLINTEND(bugprone-sizeof-expression)

    void release() {
        destroy_range(0, size_);
        free_storage();
        data_ = nullptr;
        size_ = capacity_ = 0;
    }

    void steal(Array& other) {
        allocator_ = other.allocator_;
        data_ = other.data_;
        size_ = other.size_;
        capacity_ = other.capacity_;
        other.data_ = nullptr;
        other.size_ = other.capacity_ = 0;
    }

    Allocator* allocator_ = nullptr;  // nullptr = heap_allocator(MemTag::Core)
    T* data_ = nullptr;
    usize size_ = 0;
    usize capacity_ = 0;
};

}  // namespace grim
