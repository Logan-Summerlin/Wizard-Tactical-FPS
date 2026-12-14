// Drop-down console overlay (PROJECT_PLAN 5.9): draws core's ConsoleBuffer
// (scrollback) and ConsoleInput (edit line) with draw2d. It owns only
// presentation state (open/closed slide, scroll position); keyboard handling
// lives with the client (see apps/spellstrike/app_console.cpp), which calls
// toggle(), scroll*() and edits the ConsoleInput directly.
//
//   ConsoleOverlay console;
//   console.init(&buffer, &input, font_load("fonts/ShareTechMono-Regular.ttf", 16));
//   console.set_version("Spellstrike 0.1.0 | GL ...");
//   // per frame (in a Main stage at kRenderStageConsole):
//   console.update(frame.dt);
//   console.draw(frame.width, frame.height, frame.time);
//
// Scrollback: line colours follow the log level; long lines wrap to the
// console width; while scrolled up the view stays on the same lines as new
// ones arrive and a marker row shows that there is more below.
#pragma once

#include "engine/core/console.h"
#include "engine/core/types.h"
#include "engine/render/draw2d.h"
#include "engine/render/font.h"

namespace grim {

class ConsoleOverlay {
public:
    void init(ConsoleBuffer* buffer, ConsoleInput* input, FontHandle font, f32 font_scale = 1.0f);
    void set_font(FontHandle font, f32 font_scale = 1.0f);
    // Right-aligned on the console's bottom edge (copied, max 127 chars).
    void set_version(const char* text);

    void toggle() { set_open(!open_); }
    void set_open(bool open, bool instant = false);
    bool is_open() const { return open_; }
    // 0 = fully closed .. 1 = fully open (animated by update()).
    f32 fraction() const { return fraction_; }
    bool visible() const { return fraction_ > 0.0f; }

    // Advances the slide animation.
    void update(f32 dt);

    // Scrolling in scrollback lines (positive = towards older lines).
    void scroll(i32 lines);
    void scroll_page(i32 pages);  // one page = the visible rows minus two
    void scroll_to_bottom() { scroll_ = 0; }
    i32 scroll_offset() const { return scroll_; }

    // Records the console with draw2d (native pixel canvas). `time` drives the
    // cursor blink.
    void draw(i32 width, i32 height, f64 time);

    // Layout options.
    f32 height_fraction = 0.5f;   // of the screen when fully open
    f32 slide_speed = 4.0f;       // screen fractions per second (0.25 s to open)
    Rgba8 background_top = rgba8(16, 14, 24, 235);
    Rgba8 background_bottom = rgba8(34, 26, 48, 235);
    Rgba8 accent = rgba8(226, 150, 52, 255);

private:
    ConsoleBuffer* buffer_ = nullptr;
    ConsoleInput* input_ = nullptr;
    FontHandle font_;
    f32 font_scale_ = 1.0f;
    bool open_ = false;
    f32 fraction_ = 0.0f;
    i32 scroll_ = 0;
    i32 page_rows_ = 10;
    u64 seen_total_ = 0;
    char version_[128] = {};
};

// Colour used for a log level in the console.
Rgba8 console_level_color(LogLevel level);

}  // namespace grim
