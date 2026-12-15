// Console overlay drawing (see console_draw.h).
#include "engine/render/console_draw.h"

#include <cmath>
#include <cstring>
#include <mutex>

#include "engine/core/string_util.h"

namespace grim {
namespace {

constexpr i32 kMaxWrapRows = 16;  // rows one scrollback line may occupy

// Splits `text` into rows no wider than `max_width` (greedy, breaking after
// the last space when possible). Writes row start offsets; returns the count.
i32 wrap_line(FontHandle font, f32 scale, std::string_view text, f32 max_width, usize* starts, i32 max_rows) {
    i32 rows = 0;
    usize row_start = 0;
    starts[rows++] = 0;
    f32 width = 0.0f;
    usize last_space = std::string_view::npos;
    usize pos = 0;
    while (pos < text.size()) {
        const usize char_start = pos;
        const u32 cp = utf8_decode(text, &pos);
        const f32 adv = font_glyph(font, cp).advance * scale;
        if (width + adv > max_width && char_start > row_start) {
            if (rows >= max_rows) break;
            usize brk = char_start;
            if (last_space != std::string_view::npos && last_space > row_start) brk = last_space + 1;
            starts[rows++] = brk;
            row_start = brk;
            last_space = std::string_view::npos;
            // Re-measure the carried-over part of the row.
            width = 0.0f;
            usize p = brk;
            while (p < pos) width += font_glyph(font, utf8_decode(text, &p)).advance * scale;
            continue;
        }
        if (cp == ' ') last_space = char_start;
        width += adv;
    }
    return rows;
}

}  // namespace

Rgba8 console_level_color(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return rgba8(130, 130, 140);
        case LogLevel::Debug: return rgba8(140, 185, 215);
        case LogLevel::Info: return rgba8(226, 224, 214);
        case LogLevel::Warn: return rgba8(255, 205, 80);
        case LogLevel::Error: return rgba8(255, 96, 84);
        case LogLevel::Fatal: return rgba8(255, 70, 255);
    }
    return kRgbaWhite;
}

void ConsoleOverlay::init(ConsoleBuffer* buffer, ConsoleInput* input, FontHandle font, f32 font_scale) {
    buffer_ = buffer;
    input_ = input;
    set_font(font, font_scale);
    seen_total_ = buffer ? buffer->total_lines() : 0;
}

void ConsoleOverlay::set_font(FontHandle font, f32 font_scale) {
    font_ = font;
    font_scale_ = font_scale > 0.0f ? font_scale : 1.0f;
}

void ConsoleOverlay::set_version(const char* text) { str_copy(version_, sizeof(version_), text ? text : ""); }

void ConsoleOverlay::set_open(bool open, bool instant) {
    open_ = open;
    if (instant) fraction_ = open ? 1.0f : 0.0f;
    if (!open) scroll_ = 0;
}

void ConsoleOverlay::update(f32 dt) {
    const f32 step = (slide_speed > 0.0f ? slide_speed : 1000.0f) * (dt > 0.0f ? dt : 0.0f);
    if (open_) {
        fraction_ = fraction_ + step >= 1.0f ? 1.0f : fraction_ + step;
    } else {
        fraction_ = fraction_ - step <= 0.0f ? 0.0f : fraction_ - step;
    }
}

void ConsoleOverlay::scroll(i32 lines) {
    i64 s = static_cast<i64>(scroll_) + lines;
    const i64 max_scroll = buffer_ ? static_cast<i64>(buffer_->line_count()) - 1 : 0;
    if (s > max_scroll) s = max_scroll;
    if (s < 0) s = 0;
    scroll_ = static_cast<i32>(s);
}

void ConsoleOverlay::scroll_page(i32 pages) { scroll(pages * (page_rows_ > 4 ? page_rows_ - 2 : 2)); }

void ConsoleOverlay::draw(i32 width, i32 height, f64 time) {
    if (!buffer_ || fraction_ <= 0.0f || width <= 0 || height <= 0) return;
    draw2d_set_canvas_native();
    draw2d_clear_scissor();
    draw2d_set_blend(Blend2D::Alpha);

    const f32 w = static_cast<f32>(width);
    const f32 full_h = std::floor(static_cast<f32>(height) * height_fraction);
    // Slide: the console is drawn at full size and moved up while closing.
    const f32 shift = std::floor(full_h * (1.0f - fraction_));
    const f32 bottom = full_h - shift;
    if (bottom <= 1.0f) return;

    const f32 scale = font_scale_;
    const f32 lh = std::floor(font_line_height(font_, scale));
    const f32 margin = std::floor(lh * 0.5f) + 2.0f;
    const f32 text_w = w - margin * 2.0f;

    draw2d_rect_gradient(0.0f, -shift, w, full_h, background_top, background_bottom);
    draw2d_rect(0.0f, bottom - 2.0f, w, 2.0f, accent);

    // Version string on the bottom edge (right-aligned).
    if (version_[0]) {
        const f32 vw = font_text_width(font_, version_, scale, TEXT_NONE);
        draw2d_text(font_, w - margin - vw, bottom - 2.0f - lh - 1.0f, version_, with_alpha(accent, 220), scale,
                    TEXT_NONE);
    }

    // Input line.
    const f32 input_y = bottom - 2.0f - lh * 2.0f - 2.0f;
    if (input_) {
        const char* prompt = "] ";
        const f32 prompt_w = font_text_width(font_, prompt, scale, TEXT_NONE);
        const std::string_view text = input_->view();
        const usize cursor = input_->cursor() <= text.size() ? input_->cursor() : text.size();
        // Scroll horizontally so the cursor stays visible.
        const f32 avail = text_w - prompt_w - font_metrics(font_).max_advance * scale;
        usize start = 0;
        while (start < cursor && font_text_width(font_, text.substr(start, cursor - start), scale, TEXT_NONE) > avail) {
            ++start;
        }
        draw2d_text(font_, margin, input_y, prompt, accent, scale, TEXT_NONE);
        const std::string_view visible = text.substr(start);
        draw2d_set_scissor(margin + prompt_w, input_y, text_w - prompt_w, lh);
        draw2d_text(font_, margin + prompt_w, input_y, visible, rgba8(240, 240, 230), scale, TEXT_NONE);
        draw2d_clear_scissor();
        // Blinking block cursor (2 Hz).
        if (std::fmod(time, 0.5) < 0.25 || !open_) {
            const f32 cx =
                margin + prompt_w + font_text_width(font_, text.substr(start, cursor - start), scale, TEXT_NONE);
            const f32 cw = std::fmax(2.0f, std::floor(font_glyph(font_, '_').advance * scale * 0.9f));
            draw2d_rect(cx, input_y + 1.0f, cw, lh - 2.0f, with_alpha(accent, 200));
        }
    }

    // Scrollback, newest at the bottom.
    const f32 area_top = 2.0f - shift;
    f32 y = input_y - lh;
    page_rows_ = static_cast<i32>((input_y - area_top) / lh);
    std::lock_guard<ConsoleBuffer> lock(*buffer_);
    const u32 count = buffer_->line_count();
    const u64 total = buffer_->total_lines();
    if (scroll_ > 0 && total > seen_total_) {
        // Keep the view on the same lines while new ones arrive.
        scroll(static_cast<i32>(total - seen_total_));
    }
    seen_total_ = total;
    if (count == 0) return;

    draw2d_set_scissor(0.0f, area_top < 0.0f ? 0.0f : area_top, w, input_y - (area_top < 0.0f ? 0.0f : area_top));
    if (scroll_ > 0) {
        // "more below" marker row.
        const f32 step = lh * 2.0f;
        for (i32 i = 0; step > 0.0f && margin + static_cast<f32>(i) * step < w - margin; ++i) {
            draw2d_text(font_, margin + static_cast<f32>(i) * step, y, "^", accent, scale, TEXT_NONE);
        }
        y -= lh;
    }
    usize starts[kMaxWrapRows];
    for (i64 i = static_cast<i64>(count) - 1 - scroll_; i >= 0 && y + lh > area_top; --i) {
        const u32 index = static_cast<u32>(i);
        const char* line = buffer_->line(index);
        const std::string_view text(line);
        const Rgba8 color = console_level_color(buffer_->level(index));
        const i32 rows = text.empty() ? 1 : wrap_line(font_, scale, text, text_w, starts, kMaxWrapRows);
        for (i32 r = rows - 1; r >= 0 && y + lh > area_top; --r) {
            const usize s0 = starts[r];
            const usize s1 = r + 1 < rows ? starts[r + 1] : text.size();
            if (s1 > s0) draw2d_text(font_, margin, y, text.substr(s0, s1 - s0), color, scale, TEXT_NONE);
            y -= lh;
        }
    }
    draw2d_clear_scissor();
}

}  // namespace grim
