// `screenshot` console command: reads back the finished frame (after the
// 2D/UI stages, before present) and writes a PNG to
// <user dir>/screenshots/shot_NNNN.png (or screenshots/<name>.png) through
// the VFS (atomic write, UTF-8 safe on Windows).
#include <cstring>

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"
#include "engine/render/texture_codec.h"

namespace grim {
namespace {

struct ScreenshotState {
    bool pending = false;
    char name[64] = {};  // explicit file stem, or "" for the next shot_NNNN
    u32 next_index = 0;  // first index that may be free
};

ScreenshotState& ss() {
    static ScreenshotState s;
    return s;
}

// Keeps [A-Za-z0-9_-] so the name stays inside screenshots/.
void sanitize_name(std::string_view in, char* out, usize cap) {
    usize n = 0;
    for (char c : in) {
        if (n + 1 >= cap) break;
        const bool ok = is_alpha_ascii(c) || is_digit_ascii(c) || c == '_' || c == '-';
        out[n++] = ok ? c : '_';
    }
    out[n] = '\0';
}

void cmd_screenshot(const CmdArgs& args) {
    ScreenshotState& s = ss();
    s.name[0] = '\0';
    if (args.argc() > 1) sanitize_name(args.argv(1), s.name, sizeof(s.name));
    render_request_screenshot();
}

ConCommand screenshot_cmd("screenshot", cmd_screenshot,
                          "Saves the next frame as a PNG in <user dir>/screenshots/: screenshot [name]");

}  // namespace

void render_request_screenshot() {
    if (!render_initialized()) {
        log_warn("screenshot: renderer not running");
        return;
    }
    ss().pending = true;
}

namespace render_detail {

bool screenshot_init() {
    ss() = ScreenshotState{};
    return true;
}

void screenshot_shutdown() { ss().pending = false; }

bool screenshot_pending() { return ss().pending; }

void screenshot_capture(i32 width, i32 height) {
    ScreenshotState& s = ss();
    s.pending = false;
    if (width <= 0 || height <= 0) return;
    if (!fs_user_dir() || !fs_user_dir()[0]) {
        log_error("screenshot: no user directory");
        return;
    }
    const usize bytes = static_cast<usize>(width) * static_cast<usize>(height) * 4;
    u8* pixels = static_cast<u8*>(mem_alloc(bytes, kMemMinAlign, MemTag::Temp));
    if (!pixels) return;
    if (!backend_read_pixels(width, height, pixels)) {
        log_error("screenshot: reading the frame back failed");
        mem_free(pixels);
        return;
    }
    Array<u8> png(MemTag::Temp);
    const bool encoded = image_encode_png(pixels, width, height, 4, &png);
    mem_free(pixels);
    if (!encoded) {
        log_error("screenshot: PNG encoding failed");
        return;
    }

    char rel[128];
    if (s.name[0]) {
        str_format(rel, sizeof(rel), "screenshots/%s.png", s.name);
    } else {
        bool found = false;
        for (u32 i = s.next_index; i < 10000; ++i) {
            str_format(rel, sizeof(rel), "screenshots/shot_%04u.png", i);
            if (!fs_exists(rel)) {
                s.next_index = i + 1;
                found = true;
                break;
            }
        }
        if (!found) {
            log_error("screenshot: screenshots/shot_0000..9999 all exist");
            return;
        }
    }
    if (Status st = fs_write_user(rel, png.data(), png.size()); !st) {
        log_error("screenshot: %s", st.error().message);
        return;
    }
    char real[kFsMaxRealPath];
    if (!fs_user_path(rel, real, sizeof(real))) str_copy(real, sizeof(real), rel);
    log_info("Wrote %s (%dx%d, %zu KiB)", real, width, height, png.size() / 1024);
}

}  // namespace render_detail
}  // namespace grim
