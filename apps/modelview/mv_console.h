// modelview: console input routing (a trimmed copy of the bootstrap client's
// pattern: backquote toggles, typing, history, tab completion, scrolling).
#pragma once

#include "engine/core/console.h"
#include "engine/platform/platform.h"
#include "engine/render/console_draw.h"

namespace mv {

class Console {
public:
    bool init_buffer();
    void init_overlay(grim::FontHandle font, const char* version);
    void shutdown();
    // True when the console consumed the event.
    bool handle_event(const grim::Event& e);
    void update(grim::f32 dt) { overlay_.update(dt); }
    void toggle();
    void set_open(bool open);
    bool is_open() const { return overlay_.is_open(); }
    grim::ConsoleOverlay& overlay() { return overlay_; }
    grim::ConsoleBuffer& buffer() { return buffer_; }

private:
    void submit();
    grim::ConsoleBuffer buffer_;
    grim::ConsoleInput input_;
    grim::ConsoleOverlay overlay_;
    grim::u32 stage_ = 0;
    bool swallow_text_ = false;
};

}  // namespace mv
