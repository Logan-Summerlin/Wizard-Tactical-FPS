// RingBuffer<T, N>: fixed-capacity FIFO with inline storage. Index 0 is the
// oldest element. push_back fails when full; push_back_overwrite discards the
// oldest element instead (history buffers, snapshot windows).
#pragma once

#include <new>
#include <type_traits>
#include <utility>

#include "engine/core/types.h"

namespace grim {

template <typename T, usize N>
// NOLINTNEXTLINE(cppcoreguidelines-special-member-functions): copy-only; elements live inline, so a move is a copy
class RingBuffer {
    static_assert(N > 0, "RingBuffer capacity must be positive");

public:
    RingBuffer() = default;
    ~RingBuffer() { clear(); }
    RingBuffer(const RingBuffer& other) { copy_from(other); }
    RingBuffer& operator=(const RingBuffer& other) {
        if (this != &other) {
            clear();
            copy_from(other);
        }
        return *this;
    }

    static constexpr usize capacity() { return N; }
    usize size() const { return size_; }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == N; }

    bool push_back(const T& value) {
        if (size_ == N) return false;
        new (slot(physical(size_))) T(value);
        ++size_;
        return true;
    }

    // Appends, dropping the oldest element when full. When full the oldest
    // slot is overwritten in place (copy assignment), so `value` may be an
    // element of this buffer, even the oldest one.
    void push_back_overwrite(const T& value) {
        if (size_ == N) {
            *slot(head_) = value;
            head_ = (head_ + 1) % N;
            return;
        }
        push_back(value);
    }

    // Removes the oldest element, optionally moving it to *out.
    bool pop_front(T* out = nullptr) {
        if (size_ == 0) return false;
        T* p = slot(head_);
        if (out) *out = std::move(*p);
        p->~T();
        head_ = (head_ + 1) % N;
        --size_;
        return true;
    }

    // Removes the newest element.
    bool pop_back(T* out = nullptr) {
        if (size_ == 0) return false;
        T* p = slot(physical(size_ - 1));
        if (out) *out = std::move(*p);
        p->~T();
        --size_;
        return true;
    }

    T& operator[](usize i) {
        GRIM_ASSERTF(i < size_, "RingBuffer index %zu out of range (size %zu)", i, size_);
        return *slot(physical(i));
    }
    const T& operator[](usize i) const {
        GRIM_ASSERTF(i < size_, "RingBuffer index %zu out of range (size %zu)", i, size_);
        return *slot(physical(i));
    }
    T& front() { return (*this)[0]; }
    T& back() { return (*this)[size_ - 1]; }
    const T& front() const { return (*this)[0]; }
    const T& back() const { return (*this)[size_ - 1]; }

    void clear() {
        while (size_ > 0) pop_back();
        head_ = 0;
    }

private:
    usize physical(usize i) const { return (head_ + i) % N; }
    T* slot(usize p) { return reinterpret_cast<T*>(storage_) + p; }
    const T* slot(usize p) const { return reinterpret_cast<const T*>(storage_) + p; }
    void copy_from(const RingBuffer& other) {
        for (usize i = 0; i < other.size_; ++i) push_back(other[i]);
    }

    alignas(T) unsigned char storage_[sizeof(T) * N];
    usize head_ = 0;
    usize size_ = 0;
};

}  // namespace grim
