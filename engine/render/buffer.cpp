// GPU buffers and per-frame streaming buffers (see buffer.h).
#include "engine/render/buffer.h"

#include <cstring>

#include "engine/core/log.h"
#include "engine/render/render_internal.h"

namespace grim {
namespace {

// Intrusive list of initialised StreamBuffers (main thread only).
StreamBuffer* g_streams = nullptr;

}  // namespace

GpuBuffer gpu_buffer_create(BufferKind kind, const void* data, usize size, const char* label, MemTag tag) {
    GpuBuffer out;
    if (!data || size == 0) {
        log_error("render: gpu_buffer_create('%s'): no data", label ? label : "?");
        return out;
    }
    sg_buffer_desc d{};
    d.usage.vertex_buffer = kind == BufferKind::Vertex;
    d.usage.index_buffer = kind == BufferKind::Index;
    d.data = sg_range{data, size};
    d.label = label;
    out.buffer = sg_make_buffer(&d);
    if (sg_query_buffer_state(out.buffer) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create buffer '%s' (%zu bytes)", label ? label : "?", size);
        sg_destroy_buffer(out.buffer);
        out.buffer = sg_buffer{};
        return out;
    }
    out.size = size;
    out.tag = tag;
    mem_track_external(tag, static_cast<i64>(size));
    render_detail::stats_add_uploaded(size);
    return out;
}

void gpu_buffer_destroy(GpuBuffer* buffer) {
    if (!buffer || buffer->buffer.id == SG_INVALID_ID) return;
    if (sg_isvalid()) sg_destroy_buffer(buffer->buffer);
    mem_track_external(buffer->tag, -static_cast<i64>(buffer->size));
    *buffer = GpuBuffer{};
}

bool StreamBuffer::init(BufferKind kind, usize capacity, const char* label, MemTag tag) {
    shutdown();
    capacity = (capacity + 15) & ~static_cast<usize>(15);
    if (capacity == 0) return false;
    sg_buffer_desc d{};
    d.size = capacity;
    d.usage.vertex_buffer = kind == BufferKind::Vertex;
    d.usage.index_buffer = kind == BufferKind::Index;
    d.usage.write_transient = true;
    d.label = label;
    buffer_ = sg_make_buffer(&d);
    if (sg_query_buffer_state(buffer_) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create stream buffer '%s' (%zu bytes)", label ? label : "?", capacity);
        sg_destroy_buffer(buffer_);
        buffer_ = sg_buffer{};
        return false;
    }
    shadow_ = static_cast<u8*>(mem_alloc(capacity, kMemMinAlign, tag));
    if (!shadow_) {
        sg_destroy_buffer(buffer_);
        buffer_ = sg_buffer{};
        return false;
    }
    capacity_ = capacity;
    used_ = 0;
    peak_ = 0;
    flushed_ = false;
    warned_ = false;
    tag_ = tag;
    label_ = label ? label : "stream";
    // sokol keeps one GPU copy per in-flight frame for write-transient buffers.
    mem_track_external(tag_, static_cast<i64>(capacity_ * SG_NUM_INFLIGHT_FRAMES));
    next_ = g_streams;
    prev_ = nullptr;
    if (g_streams) g_streams->prev_ = this;
    g_streams = this;
    return true;
}

void StreamBuffer::shutdown() {
    if (buffer_.id == SG_INVALID_ID) return;
    if (sg_isvalid()) sg_destroy_buffer(buffer_);
    buffer_ = sg_buffer{};
    mem_free(shadow_);
    shadow_ = nullptr;
    mem_track_external(tag_, -static_cast<i64>(capacity_ * SG_NUM_INFLIGHT_FRAMES));
    capacity_ = used_ = 0;
    if (prev_) {
        prev_->next_ = next_;
    } else if (g_streams == this) {
        g_streams = next_;
    }
    if (next_) next_->prev_ = prev_;
    next_ = prev_ = nullptr;
}

StreamAlloc StreamBuffer::alloc(usize size, usize align) {
    StreamAlloc out;
    if (buffer_.id == SG_INVALID_ID || size == 0) return out;
    if (align < 4) align = 4;
    const usize start = (used_ + align - 1) & ~(align - 1);
    if (flushed_ || start > capacity_ || size > capacity_ - start) {
        if (!warned_) {
            warned_ = true;
            if (flushed_) {
                log_warn("render: stream buffer '%s' allocated after its flush this frame", label_);
            } else {
                log_warn("render: stream buffer '%s' full (%zu of %zu bytes); geometry dropped", label_, used_,
                         capacity_);
            }
        }
        return out;
    }
    out.ptr = shadow_ + start;
    out.offset = static_cast<u32>(start);
    used_ = start + size;
    return out;
}

sg_buffer StreamBuffer::flush() {
    if (buffer_.id == SG_INVALID_ID || used_ == 0) return sg_buffer{};
    if (!flushed_) {
        sg_write_buffer_desc d{};
        d.src.data = sg_range{shadow_, (used_ + 3) & ~static_cast<usize>(3)};
        if (d.src.data.size > capacity_) d.src.data.size = capacity_;
        d.dst.buffer = buffer_;
        sg_write_buffer_transient(&d);
        flushed_ = true;
        render_detail::stats_add_streamed(d.src.data.size);
    }
    return buffer_;
}

void StreamBuffer::begin_frame() {
    if (used_ > peak_) peak_ = used_;
    used_ = 0;
    flushed_ = false;
    warned_ = false;
}

void stream_buffers_begin_frame() {
    for (StreamBuffer* s = g_streams; s; s = s->next_) s->begin_frame();
}

void stream_buffers_shutdown_all() {
    while (g_streams) g_streams->shutdown();
}

namespace render_detail {

void buffers_begin_frame() { stream_buffers_begin_frame(); }
void buffers_shutdown_all() { stream_buffers_shutdown_all(); }

}  // namespace render_detail

}  // namespace grim
