// BitArray: dynamically sized bitset over 64-bit words (PVS rows, visited
// sets, live masks). Bits beyond size() are always kept clear.
#pragma once

#include <bit>

#include "engine/core/array.h"
#include "engine/core/types.h"

namespace grim {

class BitArray {
public:
    static constexpr usize kNotFound = static_cast<usize>(-1);

    BitArray() = default;
    explicit BitArray(MemTag tag) : words_(tag) {}
    BitArray(BitArray&&) noexcept = default;
    BitArray& operator=(BitArray&&) noexcept = default;
    BitArray(const BitArray&) = delete;  // move-only, like Array: copy explicitly with copy_from()
    BitArray& operator=(const BitArray&) = delete;
    ~BitArray() = default;

    void copy_from(const BitArray& other) {
        words_.copy_from(other.words_);
        size_ = other.size_;
    }

    // Resizes to `bit_count` bits; new bits are clear.
    void resize(usize bit_count) {
        words_.resize((bit_count + 63) / 64, 0);
        size_ = bit_count;
        trim_tail();
    }

    usize size() const { return size_; }
    bool empty() const { return size_ == 0; }

    bool test(usize i) const {
        GRIM_ASSERTF(i < size_, "BitArray index %zu out of range (size %zu)", i, size_);
        return (words_[i >> 6] >> (i & 63)) & 1u;
    }
    bool operator[](usize i) const { return test(i); }
    void set(usize i) {
        GRIM_ASSERTF(i < size_, "BitArray index %zu out of range (size %zu)", i, size_);
        words_[i >> 6] |= u64{1} << (i & 63);
    }
    void clear(usize i) {
        GRIM_ASSERTF(i < size_, "BitArray index %zu out of range (size %zu)", i, size_);
        words_[i >> 6] &= ~(u64{1} << (i & 63));
    }
    void toggle(usize i) {
        GRIM_ASSERTF(i < size_, "BitArray index %zu out of range (size %zu)", i, size_);
        words_[i >> 6] ^= u64{1} << (i & 63);
    }
    void assign(usize i, bool value) {
        if (value) {
            set(i);
        } else {
            clear(i);
        }
    }

    void set_all() {
        for (u64& w : words_) w = ~u64{0};
        trim_tail();
    }
    void clear_all() {
        for (u64& w : words_) w = 0;
    }

    usize count_set() const {
        usize n = 0;
        for (u64 w : words_) n += static_cast<usize>(std::popcount(w));
        return n;
    }
    bool any() const {
        for (u64 w : words_) {
            if (w) return true;
        }
        return false;
    }
    bool none() const { return !any(); }

    // First set bit at or after `start`, or kNotFound.
    usize find_first_set(usize start = 0) const {
        if (start >= size_) return kNotFound;
        usize w = start >> 6;
        u64 bits = words_[w] & (~u64{0} << (start & 63));
        for (;;) {
            if (bits) {
                const usize i = w * 64 + static_cast<usize>(std::countr_zero(bits));
                return i < size_ ? i : kNotFound;
            }
            if (++w >= words_.size()) return kNotFound;
            bits = words_[w];
        }
    }

    // First clear bit at or after `start`, or kNotFound.
    usize find_first_clear(usize start = 0) const {
        if (start >= size_) return kNotFound;
        usize w = start >> 6;
        u64 bits = ~words_[w] & (~u64{0} << (start & 63));
        for (;;) {
            if (bits) {
                const usize i = w * 64 + static_cast<usize>(std::countr_zero(bits));
                return i < size_ ? i : kNotFound;
            }
            if (++w >= words_.size()) return kNotFound;
            bits = ~words_[w];
        }
    }

    // In-place bitwise ops with an equally sized array.
    void or_with(const BitArray& other) {
        GRIM_ASSERT(other.size_ == size_);
        for (usize i = 0; i < words_.size(); ++i) words_[i] |= other.words_[i];
    }
    void and_with(const BitArray& other) {
        GRIM_ASSERT(other.size_ == size_);
        for (usize i = 0; i < words_.size(); ++i) words_[i] &= other.words_[i];
    }

    u64* words() { return words_.data(); }
    const u64* words() const { return words_.data(); }
    usize word_count() const { return words_.size(); }

private:
    void trim_tail() {
        const usize tail = size_ & 63;
        if (tail && !words_.empty()) words_.back() &= (u64{1} << tail) - 1;
    }

    Array<u64> words_;
    usize size_ = 0;
};

}  // namespace grim
