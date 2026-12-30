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
#include "engine/render/lightmap_queue.h"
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
constexpr u32 kNoItem = ~0u;

struct DynamicPage {
    i32 page = -1;
    u32 width = 0;
    u32 height = 0;
    Array<u8> cpu{MemTag::RenderLightmaps};  // RGBA8 RGBM, width * height * 4
};

struct DynamicFace {
    u32 face = 0;
    u32 dynamic_page = 0;
    u64 style_mask = 0;
    bool upload = false;  // the CPU copy is newer than the texture
};

struct PendingCopy {
    u32 dynamic_page = 0;
    LightmapRect rect;
    usize offset = 0;
};

constexpr u32 kMaxCopiesPerFrame = 512;
constexpr usize kMaxUploadBytes = 1024 * 1024;  // per frame; all faces ever in view at once take about half

struct LightmapState {
    const BspMap* map = nullptr;
    Array<TextureHandle> pages{MemTag::RenderLightmaps};
    Array<i32> page_dynamic{MemTag::RenderLightmaps};  // index into `dynamic`, -1 for static pages
    Array<DynamicPage> dynamic{MemTag::RenderLightmaps};
    Array<DynamicFace> faces{MemTag::RenderLightmaps};
    Array<u32> item_of_face{MemTag::RenderLightmaps};  // map face -> index into `faces`, kNoItem for static ones
    LightmapQueue queue;                               // of `faces`
    f32 style_values[kStyleCount] = {};
    u64 last_style_frame = 0;
    bool force_pending = false;
    sg_buffer staging{};
    usize staging_size = 0;
    Array<PendingCopy> copies{MemTag::RenderLightmaps};  // kMaxCopiesPerFrame
    Array<u8> packed{MemTag::RenderLightmaps};           // the pixels of a frame's copies, one after the other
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
            const u32 n = lightmap_build_page(map, p, s.style_values, dp.cpu.data());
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
    s.item_of_face.resize(faces.size(), kNoItem);
    for (u32 i = 0; i < s.faces.size(); ++i) s.item_of_face[s.faces[i].face] = i;
    s.queue.reset(static_cast<u32>(s.faces.size()));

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
        s.copies.resize(kMaxCopiesPerFrame);
        s.packed.resize(min(staging_bytes, kMaxUploadBytes));
        s.stats.cpu_bytes += staging_bytes + s.packed.size();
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
    s.item_of_face.clear();
    s.copies.clear();
    s.packed.clear();
    s.queue.reset(0);
    if (s.staging.id != SG_INVALID_ID) {
        sg_destroy_buffer(s.staging);
        mem_track_external(MemTag::RenderBuffers, -static_cast<i64>(s.staging_size));
    }
    s.staging = sg_buffer{};
    s.staging_size = 0;
    s.map = nullptr;
    s.force_pending = false;
    s.stats = LightmapStats{};
}

TextureHandle lightmap_page_texture(i32 page) {
    const LightmapState& s = lm();
    if (page < 0 || static_cast<usize>(page) >= s.pages.size()) return TextureHandle{};
    return s.pages[static_cast<usize>(page)];
}

namespace {

// Reads the current style values and marks the faces whose styles changed value.
void mark_changed_faces(LightmapState& s) {
    f32 values[kStyleCount];
    read_style_values(values);
    u64 changed = 0;
    for (u32 i = 0; i < kStyleCount; ++i) {
        if (values[i] != s.style_values[i]) changed |= 1ull << i;
    }
    if (!changed) return;
    std::memcpy(s.style_values, values, sizeof(values));
    for (u32 i = 0; i < s.faces.size(); ++i) {
        if (s.faces[i].style_mask & changed) s.queue.mark(i);
    }
    ++s.stats.update_count;
}

// Recomposites a face in the CPU copy of its page with the current style values. Returns its luxels.
u32 recomposite_face(LightmapState& s, u32 item) {
    const DynamicFace& df = s.faces[item];
    const gbsp::Face& face = s.map->faces()[df.face];
    const auto data = s.map->lightmap_data();
    DynamicPage& dp = s.dynamic[df.dynamic_page];
    if (u32(face.lm_x) + face.lm_w > dp.width || u32(face.lm_y) + face.lm_h > dp.height) return 0;
    f32 scale[gbsp::kMaxLightStyles];
    const u32 layers = lightmap_face_layer_scales(face, s.style_values, scale);
    const usize bytes = static_cast<usize>(face.lm_w) * face.lm_h * 3u * layers;
    if (layers > 0 && (face.lm_offset > data.size() || bytes > data.size() - face.lm_offset)) return 0;
    u8* dst = dp.cpu.data() + (static_cast<usize>(face.lm_y) * dp.width + face.lm_x) * 4u;
    lightmap_composite_block(layers > 0 ? data.data() + face.lm_offset : nullptr, layers, scale, face.lm_w, face.lm_h,
                             dst, static_cast<usize>(dp.width) * 4u);
    lightmap_fill_border(dp.cpu.data(), dp.width, dp.height, face.lm_x, face.lm_y, face.lm_w, face.lm_h);
    s.faces[item].upload = true;
    ++s.stats.frame_faces;
    return static_cast<u32>(face.lm_w) * face.lm_h;
}

// Copies pixels that lie in the staging buffer without gaps into their page's texture.
void copy_rect(const LightmapState& s, const PendingCopy& copy) {
    const u32 width = copy.rect.x1 - copy.rect.x0, height = copy.rect.y1 - copy.rect.y0;
    sg_copy_buffer_to_image_desc cd{};
    cd.src.buffer = s.staging;
    cd.src.offset = copy.offset;
    cd.src.bytes_per_row = static_cast<int>(width * 4u);
    cd.src.bytes_per_slice = static_cast<int>(width * 4u * height);
    cd.dst.image = texture_image(s.pages[static_cast<usize>(s.dynamic[copy.dynamic_page].page)]);
    cd.dst.mip_level = 0;
    cd.dst.x = static_cast<int>(copy.rect.x0);
    cd.dst.y = static_cast<int>(copy.rect.y0);
    cd.dst.slice = 0;
    cd.size.width = static_cast<int>(width);
    cd.size.height = static_cast<int>(height);
    cd.size.num_slices = 1;
    sg_copy_buffer_to_image(&cd);
}

// Whether one copy of both is better than two: when it carries few pixels that neither needs.
bool worth_joining(const LightmapRect& a, const LightmapRect& b, LightmapRect* joined) {
    const auto area = [](const LightmapRect& r) { return (r.x1 - r.x0) * (r.y1 - r.y0); };
    constexpr u32 kSparePixels = 64;
    *joined = {min(a.x0, b.x0), min(a.y0, b.y0), max(a.x1, b.x1), max(a.y1, b.y1)};
    return area(*joined) <= area(a) + area(b) + kSparePixels;
}

// The rectangles of the pages that hold the recomposited faces. What does not fit waits for the next frame.
u32 collect_copies(LightmapState& s) {
    u32 count = 0;
    usize bytes = 0;
    for (DynamicFace& df : s.faces) {
        if (!df.upload) continue;
        const DynamicPage& dp = s.dynamic[df.dynamic_page];
        const LightmapRect r = lightmap_face_rect(s.map->faces()[df.face], dp.width, dp.height);
        if (r.empty()) {
            df.upload = false;
            continue;
        }
        const auto bytes_of = [](const LightmapRect& q) {
            return static_cast<usize>(q.x1 - q.x0) * (q.y1 - q.y0) * 4u;
        };
        if (count > 0 && s.copies[count - 1].dynamic_page == df.dynamic_page) {
            PendingCopy& last = s.copies[count - 1];
            LightmapRect joined;
            if (worth_joining(last.rect, r, &joined) && last.offset + bytes_of(joined) <= s.packed.size()) {
                last.rect = joined;
                bytes = last.offset + bytes_of(joined);
                df.upload = false;
                continue;
            }
        }
        if (count == kMaxCopiesPerFrame || bytes + bytes_of(r) > s.packed.size()) break;
        s.copies[count++] = {df.dynamic_page, r, bytes};
        bytes += bytes_of(r);
        df.upload = false;
    }
    return count;
}

// Uploads the recomposited faces: their pixels go to the staging buffer in one write (sokol forbids writes after its
// first use as a copy source in a frame), then into the page textures. Returns the bytes.
usize upload_faces(LightmapState& s) {
    const u32 count = collect_copies(s);
    usize bytes = 0;
    for (u32 c = 0; c < count; ++c) {
        const PendingCopy& copy = s.copies[c];
        const DynamicPage& dp = s.dynamic[copy.dynamic_page];
        const usize row = static_cast<usize>(copy.rect.x1 - copy.rect.x0) * 4u;
        for (u32 y = copy.rect.y0; y < copy.rect.y1; ++y) {
            const u8* src = dp.cpu.data() + (static_cast<usize>(y) * dp.width + copy.rect.x0) * 4u;
            std::memcpy(s.packed.data() + bytes, src, row);
            bytes += row;
        }
    }
    if (bytes == 0) return 0;
    sg_write_buffer_desc wd{};
    wd.src.data = sg_range{s.packed.data(), bytes};
    wd.dst.buffer = s.staging;
    sg_write_buffer_transient(&wd);
    for (u32 c = 0; c < count; ++c) copy_rect(s, s.copies[c]);
    return bytes;
}

// Uploads every page as a whole.
usize upload_pages(LightmapState& s) {
    usize bytes = 0;
    for (const DynamicPage& dp : s.dynamic) {
        sg_write_buffer_desc wd{};
        wd.src.data = sg_range{dp.cpu.data(), dp.cpu.size()};
        wd.dst.buffer = s.staging;
        wd.dst.offset = bytes;
        sg_write_buffer_transient(&wd);
        bytes += dp.cpu.size();
    }
    usize offset = 0;
    for (u32 i = 0; i < s.dynamic.size(); ++i) {
        const DynamicPage& dp = s.dynamic[i];
        copy_rect(s, {i, LightmapRect{0, 0, dp.width, dp.height}, offset});
        offset += dp.cpu.size();
    }
    for (DynamicFace& df : s.faces) df.upload = false;
    return bytes;
}

}  // namespace

void lightmaps_update(Span<const u32> world_faces, Span<const u32> model_faces) {
    LightmapState& s = lm();
    s.stats.frame_faces = 0;
    if (!s.map || s.dynamic.empty()) return;
    const u64 style_frame = render_lightstyle_frame();
    const bool full = s.force_pending;
    const u64 t0 = time_nanoseconds();

    // A new style step (or a pattern change) marks the faces whose styles changed value; they are recomposited below,
    // when they are in view, possibly over several frames (r_lightstyle_budget).
    if (full || (r_lightstyles.b() && style_frame != s.last_style_frame)) {
        s.last_style_frame = style_frame;
        mark_changed_faces(s);
    }
    const auto recomposite = [&s](u32 item) { return recomposite_face(s, item); };
    u32 luxels = 0;
    if (full) {
        luxels = s.queue.run_all(recomposite);
    } else {
        s.queue.begin_frame();
        for (const Span<const u32>& in_view : {world_faces, model_faces}) {
            for (const u32 f : in_view) {
                if (s.item_of_face[f] != kNoItem) luxels += s.queue.see(s.item_of_face[f], recomposite);
            }
        }
        const i32 budget = r_lightstyle_budget.i();
        const u64 left = budget <= 0 ? ~0ull : static_cast<u64>(budget) - min(static_cast<u64>(budget), u64(luxels));
        luxels += s.queue.run_waiting(left, recomposite);
    }
    const u32 faces_done = s.stats.frame_faces;
    const u64 t1 = time_nanoseconds();
    const usize uploaded = full ? upload_pages(s) : upload_faces(s);
    if (uploaded == 0) return;
    render_detail::stats_add_uploaded(uploaded);
    s.force_pending = false;

    const f64 ms = static_cast<f64>(time_nanoseconds() - t0) * 1e-6;
    s.stats.last_faces = faces_done;
    s.stats.last_upload_bytes = uploaded;
    s.stats.last_update_ms = ms;
    s.stats.last_composite_ms = static_cast<f64>(t1 - t0) * 1e-6;
    s.stats.last_luxels = luxels;
    if (!full) {  // the initial full build is not part of the steady-state budget
        ++s.stats.work_frames;
        s.stats.total_update_ms += ms;
        s.stats.total_composite_ms += s.stats.last_composite_ms;
        s.stats.total_luxels += luxels;
        s.stats.total_upload_bytes += uploaded;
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
    u64 luxels = 0;
    const u64 t0 = time_nanoseconds();
    for (u32 r = 0; r < runs; ++r) {
        luxels = 0;
        for (u32 i = 0; i < s.faces.size(); ++i) luxels += recomposite_face(s, i);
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
