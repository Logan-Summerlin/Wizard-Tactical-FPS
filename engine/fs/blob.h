// Blob: RAII owner of a byte buffer allocated from the tracked heap with a
// MemTag (engine/core/memory.h). Returned by fs_read / fs_read_text and the
// pack reader.
//
//   grim::Result<grim::Blob> r = grim::fs_read("maps/test.gbsp", grim::MemTag::Map);
//   if (!r) { grim::log_error("%s", r.error().message); return; }
//   grim::Blob blob = std::move(r.value());
//   parse(blob.data(), blob.size());          // freed when `blob` goes out of scope
//
// Move-only. size() never counts the optional NUL terminator added by
// fs_read_text (data()[size()] == '\0' for such blobs). A default-constructed
// or moved-from Blob is empty (data() == nullptr, size() == 0); a successfully
// read empty file has size() == 0 but a valid data() pointer.
#pragma once

#include <span>
#include <string_view>
#include <utility>

#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

class Blob {
public:
    Blob() = default;
    ~Blob() { reset(); }

    Blob(const Blob&) = delete;
    Blob& operator=(const Blob&) = delete;
    Blob(Blob&& other) noexcept : data_(other.data_), size_(other.size_), tag_(other.tag_) {
        other.data_ = nullptr;
        other.size_ = 0;
    }
    Blob& operator=(Blob&& other) noexcept {
        if (this != &other) {
            reset();
            data_ = other.data_;
            size_ = other.size_;
            tag_ = other.tag_;
            other.data_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    // Allocates `size` bytes (+1 zeroed terminator byte when nul_terminate).
    // Returns an empty Blob (data() == nullptr) if the heap is exhausted.
    static Blob allocate(usize size, MemTag tag, bool nul_terminate = false) {
        Blob blob;
        const usize total = size + (nul_terminate ? 1 : 0);
        if (total < size) return blob;  // overflow
        void* p = mem_alloc(total, kMemMinAlign, tag);
        if (!p) return blob;
        blob.data_ = static_cast<u8*>(p);
        blob.size_ = size;
        blob.tag_ = tag;
        if (nul_terminate) blob.data_[size] = 0;
        return blob;
    }

    // Takes ownership of memory from mem_alloc (must hold at least `size` bytes).
    static Blob adopt(void* mem_alloc_ptr, usize size, MemTag tag) {
        Blob blob;
        blob.data_ = static_cast<u8*>(mem_alloc_ptr);
        blob.size_ = mem_alloc_ptr ? size : 0;
        blob.tag_ = tag;
        return blob;
    }

    u8* data() { return data_; }
    const u8* data() const { return data_; }
    usize size() const { return size_; }
    bool empty() const { return size_ == 0; }
    // True when the Blob owns memory (also for a zero-length file).
    bool valid() const { return data_ != nullptr; }
    MemTag tag() const { return tag_; }

    std::span<u8> span() { return std::span<u8>(data_, size_); }
    std::span<const u8> span() const { return std::span<const u8>(data_, size_); }
    // The bytes as text (does not include the NUL terminator).
    std::string_view text() const {
        return data_ ? std::string_view(reinterpret_cast<const char*>(data_), size_) : std::string_view();
    }
    // NUL-terminated only for blobs from fs_read_text / allocate(..., true).
    const char* c_str() const { return data_ ? reinterpret_cast<const char*>(data_) : ""; }

    // Gives up ownership; the caller frees the pointer with mem_free().
    u8* release() {
        u8* p = data_;
        data_ = nullptr;
        size_ = 0;
        return p;
    }
    // Frees the memory and becomes empty.
    void reset() {
        if (data_) mem_free(data_);
        data_ = nullptr;
        size_ = 0;
    }

private:
    u8* data_ = nullptr;
    usize size_ = 0;
    MemTag tag_ = MemTag::Temp;
};

}  // namespace grim
