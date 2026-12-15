// FixedArray<T, N>: array with inline storage for up to N elements; never
// allocates. push_back/emplace_back report failure when full instead of
// growing, so hard caps (PROJECT_PLAN 5.6) are explicit at every call site.
#pragma once

#include <new>
#include <span>
#include <type_traits>
#include <utility>

#include "engine/core/types.h"

namespace grim {

template <typename T, usize N>
class FixedArray {
    static_assert(N > 0, "FixedArray capacity must be positive");

public:
    using value_type = T;

    FixedArray() = default;
    ~FixedArray() { clear(); }

    FixedArray(const FixedArray& other) {
        for (usize i = 0; i < other.size_; ++i) new (ptr(i)) T(other[i]);
        size_ = other.size_;
    }
    FixedArray& operator=(const FixedArray& other) {
        if (this != &other) {
            clear();
            for (usize i = 0; i < other.size_; ++i) new (ptr(i)) T(other[i]);
            size_ = other.size_;
        }
        return *this;
    }
    FixedArray(FixedArray&& other) noexcept {
        for (usize i = 0; i < other.size_; ++i) new (ptr(i)) T(std::move(other[i]));
        size_ = other.size_;
        other.clear();
    }
    FixedArray& operator=(FixedArray&& other) noexcept {
        if (this != &other) {
            clear();
            for (usize i = 0; i < other.size_; ++i) new (ptr(i)) T(std::move(other[i]));
            size_ = other.size_;
            other.clear();
        }
        return *this;
    }

    static constexpr usize capacity() { return N; }
    usize size() const { return size_; }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == N; }

    // Returns false (and leaves the array unchanged) when full.
    bool push_back(const T& value) { return emplace_back(value) != nullptr; }
    bool push_back(T&& value) { return emplace_back(std::move(value)) != nullptr; }

    // Returns the new element, or nullptr when full.
    template <typename... Args>
    T* emplace_back(Args&&... args) {
        if (size_ == N) return nullptr;
        T* p = new (ptr(size_)) T(std::forward<Args>(args)...);
        ++size_;
        return p;
    }

    void pop_back() {
        GRIM_ASSERT(size_ > 0);
        --size_;
        ptr(size_)->~T();
    }

    // Removes `index` by moving the last element into it (order not kept).
    void erase_swap(usize index) {
        GRIM_ASSERTF(index < size_, "FixedArray index %zu out of range (size %zu)", index, size_);
        if (index != size_ - 1) (*this)[index] = std::move((*this)[size_ - 1]);
        pop_back();
    }

    // Removes `index` preserving order.
    void erase(usize index) {
        GRIM_ASSERTF(index < size_, "FixedArray index %zu out of range (size %zu)", index, size_);
        for (usize i = index; i + 1 < size_; ++i) (*this)[i] = std::move((*this)[i + 1]);
        pop_back();
    }

    void clear() {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (usize i = 0; i < size_; ++i) ptr(i)->~T();
        }
        size_ = 0;
    }

    T& operator[](usize index) {
        GRIM_ASSERTF(index < size_, "FixedArray index %zu out of range (size %zu)", index, size_);
        return *ptr(index);
    }
    const T& operator[](usize index) const {
        GRIM_ASSERTF(index < size_, "FixedArray index %zu out of range (size %zu)", index, size_);
        return *ptr(index);
    }
    T& front() { return (*this)[0]; }
    T& back() { return (*this)[size_ - 1]; }
    const T& front() const { return (*this)[0]; }
    const T& back() const { return (*this)[size_ - 1]; }

    T* data() { return ptr(0); }
    const T* data() const { return ptr(0); }
    T* begin() { return ptr(0); }
    T* end() { return ptr(size_); }
    const T* begin() const { return ptr(0); }
    const T* end() const { return ptr(size_); }
    std::span<T> span() { return std::span<T>(data(), size_); }
    std::span<const T> span() const { return std::span<const T>(data(), size_); }

    isize find_index(const T& value) const {
        for (usize i = 0; i < size_; ++i) {
            if (*ptr(i) == value) return static_cast<isize>(i);
        }
        return -1;
    }
    bool contains(const T& value) const { return find_index(value) >= 0; }

private:
    T* ptr(usize index) { return reinterpret_cast<T*>(storage_) + index; }
    const T* ptr(usize index) const { return reinterpret_cast<const T*>(storage_) + index; }

    alignas(T) unsigned char storage_[sizeof(T) * N];
    usize size_ = 0;
};

}  // namespace grim
