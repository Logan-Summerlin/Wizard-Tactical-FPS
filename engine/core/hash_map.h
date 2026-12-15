// HashMap<K, V, H>: open addressing with linear probing.
//
//   * Capacity is a power of two (minimum 16). Live entries plus tombstones
//     stay at or below 3/4 of the capacity; when an insert would exceed that,
//     the table is rehashed (doubling only when the live load requires it, so
//     churn that only creates tombstones never grows the table).
//   * Removal leaves a tombstone, unless the next slot is empty, in which case
//     the slot becomes empty directly.
//   * Keys: integers, enums, pointers and StringId out of the box; any type
//     with operator== and a Hash<K> specialisation (or custom H) works.
//   * Move-only; copy with copy_from(). Allocator-backed like Array.
//   * Iteration order is unspecified. Do not insert while iterating; removing
//     the current entry while iterating is allowed.
//
//   for (auto kv : map) { use(kv.key, kv.value); }
#pragma once

#include <new>
#include <type_traits>
#include <utility>

#include "engine/core/hash.h"
#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

template <typename K, typename V, typename H = Hash<K>>
class HashMap {
public:
    struct KeyValue {
        const K& key;
        V& value;
    };
    struct ConstKeyValue {
        const K& key;
        const V& value;
    };

    constexpr HashMap() = default;
    explicit HashMap(MemTag tag) : allocator_(&heap_allocator(tag)) {}
    explicit HashMap(Allocator& allocator) : allocator_(&allocator) {}
    ~HashMap() { release(); }

    HashMap(const HashMap&) = delete;
    HashMap& operator=(const HashMap&) = delete;
    HashMap(HashMap&& other) noexcept { steal(other); }
    HashMap& operator=(HashMap&& other) noexcept {
        if (this != &other) {
            release();
            steal(other);
        }
        return *this;
    }

    void copy_from(const HashMap& other) {
        clear();
        reserve(other.size_);
        for (usize i = 0; i < other.capacity_; ++i) {
            if (other.ctrl_[i] == kFull) insert(other.keys_[i], other.values_[i]);
        }
    }

    usize size() const { return size_; }
    bool empty() const { return size_ == 0; }
    usize capacity() const { return capacity_; }
    usize tombstone_count() const { return tombstones_; }

    // Ensures `count` entries fit without rehashing.
    void reserve(usize count) {
        usize needed = 16;
        while (needed * 3 < count * 4) needed *= 2;
        if (needed > capacity_) rehash(needed);
    }

    V* find(const K& key) {
        const usize slot = find_slot(key);
        return slot == kNotFound ? nullptr : &values_[slot];
    }
    const V* find(const K& key) const {
        const usize slot = find_slot(key);
        return slot == kNotFound ? nullptr : &values_[slot];
    }
    bool contains(const K& key) const { return find_slot(key) != kNotFound; }
    V find_or(const K& key, const V& fallback) const {
        const V* v = find(key);
        return v ? *v : fallback;
    }

    // Inserts if absent. Returns true if inserted, false if the key existed
    // (the stored value is left unchanged).
    bool insert(const K& key, const V& value) {
        bool inserted = false;
        const usize slot = insert_slot(key, &inserted);
        if (inserted) new (static_cast<void*>(&values_[slot])) V(value);
        return inserted;
    }
    bool insert(const K& key, V&& value) {
        bool inserted = false;
        const usize slot = insert_slot(key, &inserted);
        if (inserted) new (&values_[slot]) V(std::move(value));
        return inserted;
    }

    V& insert_or_assign(const K& key, const V& value) {
        bool inserted = false;
        const usize slot = insert_slot(key, &inserted);
        if (inserted) {
            new (&values_[slot]) V(value);
        } else {
            values_[slot] = value;
        }
        return values_[slot];
    }

    // Returns the existing value or inserts a value-initialised one.
    V& get_or_insert(const K& key) {
        bool inserted = false;
        const usize slot = insert_slot(key, &inserted);
        if (inserted) new (&values_[slot]) V();
        return values_[slot];
    }

    bool remove(const K& key) {
        const usize slot = find_slot(key);
        if (slot == kNotFound) return false;
        erase_slot(slot);
        return true;
    }

    void clear() {
        for (usize i = 0; i < capacity_; ++i) {
            if (ctrl_[i] == kFull) destroy_slot(i);
            ctrl_[i] = kEmpty;
        }
        size_ = 0;
        tombstones_ = 0;
    }

    // -- Iteration -----------------------------------------------------------
    template <bool Const>
    class IteratorT {
    public:
        using Map = std::conditional_t<Const, const HashMap, HashMap>;
        using Ref = std::conditional_t<Const, ConstKeyValue, KeyValue>;
        IteratorT(Map* map, usize index) : map_(map), index_(index) { skip(); }
        Ref operator*() const { return Ref{map_->keys_[index_], map_->values_[index_]}; }
        IteratorT& operator++() {
            ++index_;
            skip();
            return *this;
        }
        bool operator!=(const IteratorT& other) const { return index_ != other.index_; }
        bool operator==(const IteratorT& other) const { return index_ == other.index_; }

    private:
        void skip() {
            while (index_ < map_->capacity_ && map_->ctrl_[index_] != kFull) ++index_;
        }
        Map* map_;
        usize index_;
    };
    using Iterator = IteratorT<false>;
    using ConstIterator = IteratorT<true>;

    Iterator begin() { return Iterator(this, 0); }
    Iterator end() { return Iterator(this, capacity_); }
    ConstIterator begin() const { return ConstIterator(this, 0); }
    ConstIterator end() const { return ConstIterator(this, capacity_); }

    // fn(const K&, V&) for every entry.
    template <typename F>
    void for_each(F&& fn) {
        for (usize i = 0; i < capacity_; ++i) {
            if (ctrl_[i] == kFull) fn(keys_[i], values_[i]);
        }
    }

private:
    static constexpr u8 kEmpty = 0;
    static constexpr u8 kTombstone = 1;
    static constexpr u8 kFull = 2;
    static constexpr usize kNotFound = static_cast<usize>(-1);

    Allocator* allocator_or_default() const { return allocator_ ? allocator_ : &heap_allocator(MemTag::Core); }

    usize find_slot(const K& key) const {
        if (size_ == 0) return kNotFound;
        const usize mask = capacity_ - 1;
        usize i = static_cast<usize>(H{}(key)) & mask;
        for (usize probes = 0; probes < capacity_; ++probes) {
            const u8 c = ctrl_[i];
            if (c == kEmpty) return kNotFound;
            if (c == kFull && keys_[i] == key) return i;
            i = (i + 1) & mask;
        }
        return kNotFound;
    }

    // Finds the key or claims a slot for it (key constructed, value not).
    usize insert_slot(const K& key, bool* inserted) {
        if ((size_ + tombstones_ + 1) * 4 > capacity_ * 3) {
            usize new_capacity = capacity_ < 16 ? 16 : capacity_;
            while ((size_ + 1) * 2 > new_capacity) new_capacity *= 2;
            rehash(new_capacity);
        }
        const usize mask = capacity_ - 1;
        usize i = static_cast<usize>(H{}(key)) & mask;
        usize first_tombstone = kNotFound;
        for (;;) {
            const u8 c = ctrl_[i];
            if (c == kEmpty) break;
            if (c == kTombstone) {
                if (first_tombstone == kNotFound) first_tombstone = i;
            } else if (keys_[i] == key) {
                *inserted = false;
                return i;
            }
            i = (i + 1) & mask;
        }
        if (first_tombstone != kNotFound) {
            i = first_tombstone;
            --tombstones_;
        }
        ctrl_[i] = kFull;
        new (&keys_[i]) K(key);
        ++size_;
        *inserted = true;
        return i;
    }

    void destroy_slot(usize i) {
        if constexpr (!std::is_trivially_destructible_v<K>) keys_[i].~K();
        if constexpr (!std::is_trivially_destructible_v<V>) values_[i].~V();
    }

    void erase_slot(usize i) {
        destroy_slot(i);
        const usize next = (i + 1) & (capacity_ - 1);
        if (ctrl_[next] == kEmpty) {
            ctrl_[i] = kEmpty;
        } else {
            ctrl_[i] = kTombstone;
            ++tombstones_;
        }
        --size_;
    }

    void rehash(usize new_capacity) {
        // One block: ctrl bytes, keys, values.
        const usize ctrl_bytes = align_up(new_capacity, 16);
        const usize key_offset = align_up(ctrl_bytes, alignof(K));
        const usize value_offset = align_up(key_offset + sizeof(K) * new_capacity, alignof(V));
        // NOLINTNEXTLINE(bugprone-sizeof-expression): V may be a pointer type (HashMap<K, DirCache*>)
        const usize total = value_offset + sizeof(V) * new_capacity;
        usize align = kMemMinAlign;
        if (alignof(K) > align) align = alignof(K);
        if (alignof(V) > align) align = alignof(V);
        u8* block = static_cast<u8*>(allocator_or_default()->alloc(total, align));
        if (!block) mem_out_of_memory(total, MemTag::Core);

        u8* old_block = block_;
        u8* old_ctrl = ctrl_;
        K* old_keys = keys_;
        V* old_values = values_;
        const usize old_capacity = capacity_;

        block_ = block;
        ctrl_ = block;
        keys_ = reinterpret_cast<K*>(block + key_offset);
        values_ = reinterpret_cast<V*>(block + value_offset);
        capacity_ = new_capacity;
        size_ = 0;
        tombstones_ = 0;
        for (usize i = 0; i < new_capacity; ++i) ctrl_[i] = kEmpty;

        const usize mask = new_capacity - 1;
        for (usize s = 0; s < old_capacity; ++s) {
            if (old_ctrl[s] != kFull) continue;
            usize i = static_cast<usize>(H{}(old_keys[s])) & mask;
            while (ctrl_[i] != kEmpty) i = (i + 1) & mask;
            ctrl_[i] = kFull;
            new (&keys_[i]) K(std::move(old_keys[s]));
            new (static_cast<void*>(&values_[i])) V(std::move(old_values[s]));
            if constexpr (!std::is_trivially_destructible_v<K>) old_keys[s].~K();
            if constexpr (!std::is_trivially_destructible_v<V>) old_values[s].~V();
            ++size_;
        }
        if (old_block) allocator_or_default()->free(old_block);
    }

    void release() {
        if (!block_) return;
        for (usize i = 0; i < capacity_; ++i) {
            if (ctrl_[i] == kFull) destroy_slot(i);
        }
        allocator_or_default()->free(block_);
        block_ = ctrl_ = nullptr;
        keys_ = nullptr;
        values_ = nullptr;
        capacity_ = size_ = tombstones_ = 0;
    }

    void steal(HashMap& other) {
        allocator_ = other.allocator_;
        block_ = other.block_;
        ctrl_ = other.ctrl_;
        keys_ = other.keys_;
        values_ = other.values_;
        capacity_ = other.capacity_;
        size_ = other.size_;
        tombstones_ = other.tombstones_;
        other.block_ = other.ctrl_ = nullptr;
        other.keys_ = nullptr;
        other.values_ = nullptr;
        other.capacity_ = other.size_ = other.tombstones_ = 0;
    }

    Allocator* allocator_ = nullptr;
    u8* block_ = nullptr;
    u8* ctrl_ = nullptr;
    K* keys_ = nullptr;
    V* values_ = nullptr;
    usize capacity_ = 0;
    usize size_ = 0;
    usize tombstones_ = 0;
};

}  // namespace grim
