// World lightmap pages on the GPU and the light style update (see lightmap.h).
#include "engine/render/lightmap.h"

#include <algorithm>
#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/core/array.h"
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/render/lightmap_build.h"
#include "engine/render/lights.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"

namespace grim {

Cvar r_lightstyles("r_lightstyles", "1", CVAR_CHEAT,
                   "Animate light styles (0 freezes the dynamic lightmap pages; debugging)", 0.0f, 1.0f);
Cvar r_lightstyle_budget("r_lightstyle_budget", "16384", CVAR_ARCHIVE,
                         "Luxels recomposited per frame for animated light styles (0 = unlimited); a 10 Hz "
                         "step larger than this is spread over the next frames",
                         0.0f, 16777216.0f);

namespace {

constexpr u32 kStyleCount = 64;

struct DynamicPage {
    i32 page = -1;
    u32 width = 0;
    u32 height = 0;
    Array<u8> cpu{MemTag::RenderLightmaps};  // RGBA8 RGBM, width * height * 4
    // Rows to upload: one flag per row, plus the range holding the flags.
    Array<u8> dirty_rows{MemTag::RenderLightmaps};
    u32 dirty_lo = 0;
    u32 dirty_hi = 0;  // exclusive; dirty_lo == dirty_hi: nothing to upload

    void mark_rows(u32 y0, u32 y1) {
        if (y1 > height) y1 = height;
        if (y0 >= y1) return;
        std::memset(dirty_rows.data() + y0, 1, y1 - y0);
        if (dirty_lo == dirty_hi) {
            dirty_lo = y0;
            dirty_hi = y1;
        } else {
            dirty_lo = y0 < dirty_lo ? y0 : dirty_lo;
            dirty_hi = y1 > dirty_hi ? y1 : dirty_hi;
        }
    }
};

struct DynamicFace {
    u32 face = 0;
    u32 dynamic_page = 0;
    u64 style_mask = 0;
    bool pending = false;  // needs recompositing with the current style values
};

struct PendingCopy {
    u32 dynamic_page = 0;
    u32 y0 = 0, y1 = 0;  // full-width row range
    usize offset = 0;
};

constexpr u32 kMaxCopiesPerFrame = 16;
// Dirty row runs separated by at most this many clean rows are uploaded as
// one copy (fewer copy commands for a few extra bytes).
constexpr u32 kRowMergeGap = 4;

struct LightmapState {
    const BspMap* map = nullptr;
    Array<TextureHandle> pages{MemTag::RenderLightmaps};
    Array<i32> page_dynamic{MemTag::RenderLightmaps};  // index into `dynamic`, -1 for static pages
    Array<DynamicPage> dynamic{MemTag::RenderLightmaps};
    Array<DynamicFace> faces{MemTag::RenderLightmaps};
    f32 style_values[kStyleCount] = {};
    u64 last_style_frame = 0;
    bool force_pending = false;
    u32 pending_count = 0;  // faces marked pending
    u32 cursor = 0;         // next face to look at (round robin over frames)
    sg_buffer staging{};
    usize staging_size = 0;
    LightmapStats stats;
};

LightmapState& lm() {
    static LightmapState s;
    return s;
}

void read_style_values(f32 out[kStyleCount]) {
    for (u32 i = 0; i < kStyleCount; ++i) out[i] = render_lightstyle_value(i);
}

}  // namespace

Status lightmaps_load(const BspMap& map) {
    lightmaps_unload();
    LightmapState& s = lm();
    if (!render_initialized()) return make_error(ErrorCode::InvalidArgument, "lightmaps: renderer not initialised");
    const auto pages = map.lightmap_pages();
    const i32 max_size = render_caps().max_texture_size > 0 ? render_caps().max_texture_size : 4096;
    read_style_values(s.style_values);
    s.pages.resize(pages.size());
    s.page_dynamic.resize(pages.size(), -1);
    usize staging_bytes = 0;
    for (u32 p = 0; p < pages.size(); ++p) {
        const u32 w = pages[p].width, h = pages[p].height;
        if (w == 0 || h == 0 || static_cast<i32>(w) > max_size || static_cast<i32>(h) > max_size) {
            lightmaps_unload();
            return make_error(ErrorCode::Unsupported, "lightmaps: page %u is %ux%u (device limit %d)", p, w, h,
                              max_size);
        }
        const usize bytes = static_cast<usize>(w) * h * 4u;
        if (pages[p].flags & gbsp::kPageDynamic) {
            DynamicPage dp;
            dp.page = static_cast<i32>(p);
            dp.width = w;
            dp.height = h;
            dp.cpu.resize(bytes);
            dp.dirty_rows.resize(h, 0);
            const u32 n = lightmap_build_page(map, p, s.style_values, dp.cpu.data());
            dp.mark_rows(0, h);
            s.pages[p] = texture_create_dynamic(static_cast<i32>(w), static_cast<i32>(h), TexturePixelFormat::RGBA8,
                                                "lightmap.dynamic", MemTag::RenderLightmaps);
            if (!s.pages[p].valid()) {
                lightmaps_unload();
                return make_error(ErrorCode::OutOfMemory, "lightmaps: cannot create dynamic page %u", p);
            }
            s.page_dynamic[p] = static_cast<i32>(s.dynamic.size());
            s.dynamic.push_back(static_cast<DynamicPage&&>(dp));
            staging_bytes += bytes;
            ++s.stats.dynamic_pages;
            s.stats.cpu_bytes += bytes;
            log_debug("lightmaps: dynamic page %u %ux%u, %u faces", p, w, h, n);
        } else {
            Array<u8> pixels(MemTag::Temp);
            pixels.resize(bytes);
            const u32 n = lightmap_build_page(map, p, s.style_values, pixels.data());
            TextureCreateDesc d;
            d.name = nullptr;
            d.width = static_cast<i32>(w);
            d.height = static_cast<i32>(h);
            d.format = TexturePixelFormat::RGBA8;
            d.data = pixels.data();
            d.data_size = pixels.size();
            d.mip_count = 1;
            d.generate_mips = false;
            d.srgb_mips = false;
            d.flags = TEX_LINEAR_DATA | TEX_NO_MIPS;
            d.tag = MemTag::RenderLightmaps;
            s.pages[p] = texture_create(d);
            if (!s.pages[p].valid()) {
                lightmaps_unload();
                return make_error(ErrorCode::OutOfMemory, "lightmaps: cannot create page %u", p);
            }
            ++s.stats.static_pages;
            log_debug("lightmaps: static page %u %ux%u, %u faces", p, w, h, n);
        }
        s.stats.gpu_bytes += bytes;
    }

    // Faces of dynamic pages, recomposited when their styles change.
    const auto faces = map.faces();
    for (u32 f = 0; f < faces.size(); ++f) {
        const gbsp::Face& face = faces[f];
        if (face.lm_page < 0 || static_cast<usize>(face.lm_page) >= s.page_dynamic.size()) continue;
        const i32 dpi = s.page_dynamic[static_cast<usize>(face.lm_page)];
        if (dpi < 0) continue;
        DynamicFace df;
        df.face = f;
        df.dynamic_page = static_cast<u32>(dpi);
        df.style_mask = lightmap_face_style_mask(face);
        s.faces.push_back(df);
        s.stats.dynamic_luxels += static_cast<u32>(face.lm_w) * face.lm_h;
    }
    s.stats.dynamic_faces = static_cast<u32>(s.faces.size());
    // Page order (top to bottom): the round robin then recomposites a band of
    // neighbouring rows each frame, which keeps the uploaded rows few.
    std::sort(s.faces.data(), s.faces.data() + s.faces.size(), [&faces](const DynamicFace& a, const DynamicFace& b) {
        if (a.dynamic_page != b.dynamic_page) return a.dynamic_page < b.dynamic_page;
        const gbsp::Face& fa = faces[a.face];
        const gbsp::Face& fb = faces[b.face];
        if (fa.lm_y != fb.lm_y) return fa.lm_y < fb.lm_y;
        if (fa.lm_x != fb.lm_x) return fa.lm_x < fb.lm_x;
        return a.face < b.face;
    });

    if (staging_bytes > 0) {
        sg_buffer_desc bd{};
        bd.size = staging_bytes;
        bd.usage.vertex_buffer = false;
        bd.usage.staging_buffer = true;
        bd.usage.write_transient = true;
        bd.usage.copy_src = true;
        bd.label = "lightmap.staging";
        s.staging = sg_make_buffer(&bd);
        if (sg_query_buffer_state(s.staging) != SG_RESOURCESTATE_VALID) {
            sg_destroy_buffer(s.staging);
            s.staging = sg_buffer{};
            lightmaps_unload();
            return make_error(ErrorCode::OutOfMemory, "lightmaps: cannot create the staging buffer");
        }
        s.staging_size = staging_bytes;
        mem_track_external(MemTag::RenderBuffers, static_cast<i64>(staging_bytes));
        s.stats.cpu_bytes += staging_bytes;
    }
    s.map = &map;
    s.last_style_frame = render_lightstyle_frame();
    s.force_pending = !s.dynamic.empty();  // first upload of the dynamic pages
    return {};
}

void lightmaps_unload() {
    LightmapState& s = lm();
    for (TextureHandle& t : s.pages) {
        if (t.valid()) texture_release(t);
    }
    s.pages.clear();
    s.page_dynamic.clear();
    s.dynamic.clear();
    s.faces.clear();
    if (s.staging.id != SG_INVALID_ID) {
        sg_destroy_buffer(s.staging);
        mem_track_external(MemTag::RenderBuffers, -static_cast<i64>(s.staging_size));
    }
    s.staging = sg_buffer{};
    s.staging_size = 0;
    s.map = nullptr;
    s.force_pending = false;
    s.pending_count = 0;
    s.cursor = 0;
    s.stats = LightmapStats{};
}

TextureHandle lightmap_page_texture(i32 page) {
    const LightmapState& s = lm();
    if (page < 0 || static_cast<usize>(page) >= s.pages.size()) return TextureHandle{};
    return s.pages[static_cast<usize>(page)];
}

namespace {

// Reads the current style values and marks the faces whose styles changed
// value (every face when `full`) as pending.
void mark_changed_faces(LightmapState& s, bool full) {
    f32 values[kStyleCount];
    read_style_values(values);
    u64 changed = full ? ~0ull : 0ull;
    for (u32 i = 0; i < kStyleCount; ++i) {
        if (values[i] != s.style_values[i]) changed |= 1ull << i;
    }
    std::memcpy(s.style_values, values, sizeof(values));
    if (changed) {
        for (DynamicFace& df : s.faces) {
            if ((df.style_mask & changed) && !df.pending) {
                df.pending = true;
                ++s.pending_count;
            }
        }
        if (!full) ++s.stats.update_count;
    }
}

// Recomposites pending faces with the current style values, at most
// r_lightstyle_budget luxels per frame (0 = unlimited; the initial build
// after a load is never limited). Continues round robin where the last frame
// stopped and marks the rows it wrote for upload. Returns the faces done and
// stores their luxels in `luxels_done`.
u32 recomposite_pending_faces(LightmapState& s, bool full, u32* luxels_done) {
    const i32 budget_cvar = r_lightstyle_budget.i();
    const u64 budget = (full || budget_cvar <= 0) ? ~static_cast<u64>(0) : static_cast<u64>(budget_cvar);
    u32 faces_done = 0;
    u32 luxels = 0;
    const auto faces = s.map->faces();
    const auto data = s.map->lightmap_data();
    const u32 n = static_cast<u32>(s.faces.size());
    u32 i = s.cursor < n ? s.cursor : 0;
    for (u32 visited = 0; visited < n && s.pending_count > 0 && luxels < budget; ++visited, i = (i + 1) % n) {
        DynamicFace& df = s.faces[i];
        if (!df.pending) continue;
        df.pending = false;
        --s.pending_count;
        const gbsp::Face& face = faces[df.face];
        DynamicPage& dp = s.dynamic[df.dynamic_page];
        if (u32(face.lm_x) + face.lm_w > dp.width || u32(face.lm_y) + face.lm_h > dp.height) continue;
        f32 scale[gbsp::kMaxLightStyles];
        const u32 layers = lightmap_face_layer_scales(face, s.style_values, scale);
        const usize bytes = static_cast<usize>(face.lm_w) * face.lm_h * 3u * layers;
        if (layers > 0 && (face.lm_offset > data.size() || bytes > data.size() - face.lm_offset)) continue;
        u8* dst = dp.cpu.data() + (static_cast<usize>(face.lm_y) * dp.width + face.lm_x) * 4u;
        lightmap_composite_block(layers > 0 ? data.data() + face.lm_offset : nullptr, layers, scale, face.lm_w,
                                 face.lm_h, dst, static_cast<usize>(dp.width) * 4u);
        lightmap_fill_border(dp.cpu.data(), dp.width, dp.height, face.lm_x, face.lm_y, face.lm_w, face.lm_h);
        const LightmapRect r = lightmap_face_rect(face, dp.width, dp.height);
        dp.mark_rows(r.y0, r.y1);
        ++faces_done;
        luxels += static_cast<u32>(face.lm_w) * face.lm_h;
    }
    s.cursor = i;
    *luxels_done = luxels;
    return faces_done;
}

// Shrinks the page's dirty range to the rows still marked from row `y` on.
void keep_dirty_rows_from(DynamicPage& dp, u32 y) {
    u32 lo = y, hi = y;
    for (u32 k = y; k < dp.dirty_hi; ++k) {
        if (dp.dirty_rows[k]) {
            if (lo == hi) lo = k;
            hi = k + 1;
        }
    }
    dp.dirty_lo = lo;
    dp.dirty_hi = hi;
}

// Writes the dirty rows of the dynamic pages into the staging buffer as row
// runs, at most kMaxCopiesPerFrame of them, and clears their dirty flags.
// Lists the runs in `copies`, stores the bytes written in `staged_bytes` and
// returns the number of runs.
u32 stage_dirty_rows(LightmapState& s, PendingCopy* copies, usize* staged_bytes) {
    u32 copy_count = 0;
    usize offset = 0;
    for (u32 i = 0; i < s.dynamic.size(); ++i) {
        DynamicPage& dp = s.dynamic[i];
        if (dp.dirty_lo >= dp.dirty_hi) continue;
        const usize row = static_cast<usize>(dp.width) * 4u;
        u32 y = dp.dirty_lo;
        while (y < dp.dirty_hi && copy_count < kMaxCopiesPerFrame) {
            if (!dp.dirty_rows[y]) {
                ++y;
                continue;
            }
            // Run [y0, y1) of dirty rows, absorbing short clean gaps; the
            // last available copy takes everything left on the page.
            const u32 y0 = y;
            u32 y1 = y0;
            if (copy_count + 1 == kMaxCopiesPerFrame) {
                y1 = dp.dirty_hi;
            } else {
                u32 clean = 0;
                for (u32 k = y0; k < dp.dirty_hi; ++k) {
                    if (dp.dirty_rows[k]) {
                        y1 = k + 1;
                        clean = 0;
                    } else if (++clean > kRowMergeGap) {
                        break;
                    }
                }
            }
            const usize bytes = row * (y1 - y0);
            if (offset + bytes > s.staging_size) break;  // cannot happen (one page's worth per page)
            sg_write_buffer_desc wd{};
            wd.src.data = sg_range{dp.cpu.data() + static_cast<usize>(y0) * row, bytes};
            wd.dst.buffer = s.staging;
            wd.dst.offset = offset;
            sg_write_buffer_transient(&wd);
            copies[copy_count].dynamic_page = i;
            copies[copy_count].y0 = y0;
            copies[copy_count].y1 = y1;
            copies[copy_count].offset = offset;
            ++copy_count;
            offset += bytes;
            std::memset(dp.dirty_rows.data() + y0, 0, y1 - y0);
            y = y1;
        }
        // Rows not reached this frame (copy limit) stay marked for the next.
        keep_dirty_rows_from(dp, y);
    }
    *staged_bytes = offset;
    return copy_count;
}

// Copies the staged row runs from the staging buffer into the page textures.
void copy_staged_rows(const LightmapState& s, const PendingCopy* copies, u32 copy_count) {
    for (u32 c = 0; c < copy_count; ++c) {
        const DynamicPage& dp = s.dynamic[copies[c].dynamic_page];
        const u32 y0 = copies[c].y0, y1 = copies[c].y1;
        sg_copy_buffer_to_image_desc cd{};
        cd.src.buffer = s.staging;
        cd.src.offset = copies[c].offset;
        cd.src.bytes_per_row = static_cast<int>(dp.width * 4u);
        cd.src.bytes_per_slice = static_cast<int>(dp.width * 4u * (y1 - y0));
        cd.dst.image = texture_image(s.pages[static_cast<usize>(dp.page)]);
        cd.dst.mip_level = 0;
        cd.dst.x = 0;
        cd.dst.y = static_cast<int>(y0);
        cd.dst.slice = 0;
        cd.size.width = static_cast<int>(dp.width);
        cd.size.height = static_cast<int>(y1 - y0);
        cd.size.num_slices = 1;
        sg_copy_buffer_to_image(&cd);
    }
}

}  // namespace

void lightmaps_update(bool force) {
    LightmapState& s = lm();
    s.stats.frame_faces = 0;
    if (!s.map || s.dynamic.empty()) return;
    const u64 style_frame = render_lightstyle_frame();
    const bool full = force || s.force_pending;
    const u64 t0 = time_nanoseconds();

    // A new style step (or a pattern change) marks the faces whose styles
    // changed value; they are recomposited below, possibly over several
    // frames (r_lightstyle_budget).
    if (full || (r_lightstyles.b() && style_frame != s.last_style_frame)) {
        s.last_style_frame = style_frame;
        mark_changed_faces(s, full);
    }
    if (s.pending_count == 0) return;

    u32 luxels = 0;
    const u32 faces_done = recomposite_pending_faces(s, full, &luxels);
    const u64 t1 = time_nanoseconds();

    // Upload the dirty rows as full-width row runs (contiguous in the CPU
    // copy, so they go to the staging buffer without repacking): every write
    // into the staging buffer first (sokol forbids writes after its first use
    // as a copy source in a frame), then the copies.
    PendingCopy copies[kMaxCopiesPerFrame];
    usize offset = 0;
    const u32 copy_count = stage_dirty_rows(s, copies, &offset);
    copy_staged_rows(s, copies, copy_count);
    render_detail::stats_add_uploaded(offset);
    s.force_pending = false;

    const f64 ms = static_cast<f64>(time_nanoseconds() - t0) * 1e-6;
    s.stats.frame_faces = faces_done;
    s.stats.last_faces = faces_done;
    s.stats.last_upload_bytes = offset;
    s.stats.last_update_ms = ms;
    s.stats.last_composite_ms = static_cast<f64>(t1 - t0) * 1e-6;
    s.stats.last_luxels = luxels;
    if (!full) {  // the initial full build is not part of the steady-state budget
        ++s.stats.work_frames;
        s.stats.total_update_ms += ms;
        s.stats.total_composite_ms += s.stats.last_composite_ms;
        s.stats.total_luxels += luxels;
        s.stats.total_upload_bytes += offset;
        if (ms > s.stats.max_update_ms) s.stats.max_update_ms = ms;
        if (luxels > s.stats.max_luxels) s.stats.max_luxels = luxels;
    }
}

const LightmapStats& lightmap_stats() { return lm().stats; }

void lightmap_stats_reset_timing() {
    LightmapStats& st = lm().stats;
    st.update_count = 0;
    st.work_frames = 0;
    st.total_update_ms = 0.0;
    st.total_composite_ms = 0.0;
    st.total_luxels = 0;
    st.total_upload_bytes = 0;
    st.max_update_ms = 0.0;
    st.max_luxels = 0;
}

}  // namespace grim

namespace grim {
namespace {

// Development: CPU cost of recompositing every dynamic face (no upload).
void cmd_lightmap_profile(const CmdArgs& args) {
    LightmapState& s = lm();
    if (!s.map || s.faces.empty()) {
        log_info("lightmap_profile: no dynamic lightmap faces loaded");
        return;
    }
    u32 runs = 50;
    if (args.argc() >= 2) parse_u32(args.argv(1), &runs);
    if (runs == 0 || runs > 10000) runs = 50;
    f32 values[kStyleCount];
    read_style_values(values);
    const auto faces = s.map->faces();
    const auto data = s.map->lightmap_data();
    u64 luxels = 0;
    const u64 t0 = time_nanoseconds();
    for (u32 r = 0; r < runs; ++r) {
        for (const DynamicFace& df : s.faces) {
            const gbsp::Face& face = faces[df.face];
            DynamicPage& dp = s.dynamic[df.dynamic_page];
            if (u32(face.lm_x) + face.lm_w > dp.width || u32(face.lm_y) + face.lm_h > dp.height) continue;
            f32 scale[gbsp::kMaxLightStyles];
            const u32 layers = lightmap_face_layer_scales(face, values, scale);
            const usize bytes = static_cast<usize>(face.lm_w) * face.lm_h * 3u * layers;
            if (layers > 0 && (face.lm_offset > data.size() || bytes > data.size() - face.lm_offset)) continue;
            u8* dst = dp.cpu.data() + (static_cast<usize>(face.lm_y) * dp.width + face.lm_x) * 4u;
            lightmap_composite_block(layers > 0 ? data.data() + face.lm_offset : nullptr, layers, scale, face.lm_w,
                                     face.lm_h, dst, static_cast<usize>(dp.width) * 4u);
            lightmap_fill_border(dp.cpu.data(), dp.width, dp.height, face.lm_x, face.lm_y, face.lm_w, face.lm_h);
            if (r == 0) luxels += static_cast<u64>(face.lm_w) * face.lm_h;
        }
    }
    const f64 ms = static_cast<f64>(time_nanoseconds() - t0) * 1e-6 / runs;
    log_info(
        "lightmap_profile: %zu dynamic faces, %llu luxels: %.4f ms per full recomposite (%.2f ns/luxel), "
        "%u runs; last update %.4f ms (composite %.4f ms, %u faces, %zu bytes uploaded)",
        s.faces.size(), static_cast<unsigned long long>(luxels), ms, luxels ? ms * 1e6 / static_cast<f64>(luxels) : 0.0,
        runs, s.stats.last_update_ms, s.stats.last_composite_ms, s.stats.last_faces, s.stats.last_upload_bytes);
    s.force_pending = true;  // re-upload the (unchanged) pages next frame
}

ConCommand g_lightmap_profile_cmd("lightmap_profile", cmd_lightmap_profile,
                                  "Times a full CPU recomposite of the dynamic lightmap pages: lightmap_profile [runs]",
                                  CMD_DEVELOPER);

}  // namespace
}  // namespace grim
