// GPU buffers with budget tracking (MemTag::RenderBuffers by default).
//
// Static geometry (the whole map's vertex and index buffers, model LODs) is
// immutable and created once at load:
//
//   GpuBuffer vb = gpu_buffer_create(BufferKind::Vertex, verts.data(), verts.size_bytes(), "world.vb");
//   ...
//   gpu_buffer_destroy(&vb);
//
// Dynamic geometry (sprites, particles, beams, decals, HUD) goes through a
// StreamBuffer, a per-frame streaming buffer (PROJECT_PLAN 6.12: one upload
// per buffer per frame). Producers reserve space on the CPU side during the
// frame, then the first consumer uploads everything at once and binds with
// offsets:
//
//   static StreamBuffer g_particles;          // init once: g_particles.init(BufferKind::Vertex, 512 * kKiB, "fx.particles");
//   StreamAlloc a = g_particles.alloc(n * sizeof(ParticleVertex), 4);
//   if (a.ptr) { fill(a.ptr); draw later with offset a.offset }
//   ...in the stage:
//   bindings.vertex_buffers[0] = g_particles.flush();     // uploads once (later calls return the same buffer)
//   bindings.vertex_buffer_offsets[0] = (int)a.offset;
//
// sokol_gfx write-transient semantics apply: after a StreamBuffer has been
// flushed (uploaded and bound) in a frame, further alloc() calls in the same
// frame fail (return a null pointer, logged once) until the next
// render_begin_frame, which resets every StreamBuffer automatically. Use a
// separate StreamBuffer per producer that flushes at a different time.
#pragma once

#include <sokol_gfx.h>

#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

enum class BufferKind : u8 { Vertex, Index };

struct GpuBuffer {
    sg_buffer buffer{};
    usize size = 0;
    MemTag tag = MemTag::RenderBuffers;
    bool valid() const { return buffer.id != SG_INVALID_ID; }
};

// Immutable buffer initialised with `data` (size > 0). Returns an invalid
// GpuBuffer (logged) on failure.
GpuBuffer gpu_buffer_create(BufferKind kind, const void* data, usize size, const char* label,
                            MemTag tag = MemTag::RenderBuffers);
void gpu_buffer_destroy(GpuBuffer* buffer);

struct StreamAlloc {
    void* ptr = nullptr;  // CPU memory to fill this frame (nullptr = out of space)
    u32 offset = 0;       // byte offset in the GPU buffer after flush()
};

class StreamBuffer {
public:
    StreamBuffer() = default;
    ~StreamBuffer() { shutdown(); }
    StreamBuffer(const StreamBuffer&) = delete;
    StreamBuffer& operator=(const StreamBuffer&) = delete;

    // Creates the GPU buffer (capacity bytes, rounded up to 16) and the CPU
    // shadow. Main thread, after render_init.
    bool init(BufferKind kind, usize capacity, const char* label, MemTag tag = MemTag::RenderBuffers);
    void shutdown();
    bool initialized() const { return buffer_.id != SG_INVALID_ID; }

    // Reserves `size` bytes aligned to `align` (power of two, >= 4) in this
    // frame's data. Returns {nullptr, 0} when full or already flushed.
    StreamAlloc alloc(usize size, usize align = 4);
    // Uploads this frame's data (once) and returns the GPU buffer to bind.
    // Returns an invalid buffer when nothing was allocated this frame.
    sg_buffer flush();

    usize used() const { return used_; }
    usize capacity() const { return capacity_; }
    bool flushed() const { return flushed_; }
    // Called by render_begin_frame for every live StreamBuffer.
    void begin_frame();

private:
    sg_buffer buffer_{};
    u8* shadow_ = nullptr;
    usize capacity_ = 0;
    usize used_ = 0;
    usize peak_ = 0;
    bool flushed_ = false;
    bool warned_ = false;
    MemTag tag_ = MemTag::RenderBuffers;
    const char* label_ = "stream";
    StreamBuffer* next_ = nullptr;  // registry for begin_frame
    StreamBuffer* prev_ = nullptr;
    friend void stream_buffers_begin_frame();
    friend void stream_buffers_shutdown_all();
};

}  // namespace grim
