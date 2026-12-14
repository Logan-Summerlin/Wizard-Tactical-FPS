// modelview console routing (see mv_console.h).
#include "apps/modelview/mv_console.h"

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/render/render.h"

namespace mv {
namespace {

using namespace grim;

Console* g_console = nullptr;

void stage_console(const RenderFrame& frame, void* user) {
    static_cast<Console*>(user)->overlay().draw(frame.width, frame.height, frame.time);
}

void cmd_toggleconsole(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (g_console) g_console->toggle();
}

// As in the client: render tests clear the start-up lines (driver strings)
// before printing deterministic console text.
void cmd_clear(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (g_console) g_console->buffer().clear();
}

}  // namespace

bool Console::init_buffer() {
    g_console = this;
    if (!buffer_.init(1024)) return false;
    buffer_.attach_to_log();
    return true;
}

void Console::init_overlay(FontHandle font, const char* version) {
    overlay_.init(&buffer_, &input_, font, 1.0f);
    overlay_.set_version(version);
    stage_ = render_register_stage("console", kRenderStageConsole, stage_console, this);
    if (!cmd_exists("toggleconsole")) cmd_register("toggleconsole", cmd_toggleconsole, "Opens or closes the console");
    if (!cmd_exists("clear")) cmd_register("clear", cmd_clear, "Clears the console scrollback");
}

void Console::shutdown() {
    if (stage_) render_unregister_stage(stage_);
    stage_ = 0;
    buffer_.detach_from_log();
    buffer_.shutdown();
    if (g_console == this) g_console = nullptr;
}

void Console::set_open(bool open) {
    if (open == overlay_.is_open()) return;
    overlay_.set_open(open);
    if (open) {
        set_relative_mouse(false);
        text_input_start();
    } else {
        text_input_stop();
    }
}

void Console::toggle() {
    set_open(!overlay_.is_open());
    swallow_text_ = true;
}

void Console::submit() {
    const char* line = input_.submit();
    log_info("] %s", line);
    if (line[0]) {
        cbuf_add_text(line, CmdSource::Console);
        cbuf_add_text("\n", CmdSource::Console);
    }
    overlay_.scroll_to_bottom();
}

bool Console::handle_event(const Event& e) {
    switch (e.type) {
        case EventType::KeyDown:
            if (e.key == KEY_BACKQUOTE && !e.repeat) {
                toggle();
                return true;
            }
            swallow_text_ = false;
            if (!overlay_.is_open()) return false;
            switch (e.key) {
                case KEY_ESCAPE: set_open(false); break;
                case KEY_ENTER:
                case KEY_KP_ENTER: submit(); break;
                case KEY_TAB: input_.complete(); break;
                case KEY_BACKSPACE: input_.backspace(); break;
                case KEY_DEL: input_.delete_char(); break;
                case KEY_LEFTARROW: input_.move_left(); break;
                case KEY_RIGHTARROW: input_.move_right(); break;
                case KEY_HOME: input_.home(); break;
                case KEY_END: input_.end(); break;
                case KEY_UPARROW: input_.history_prev(); break;
                case KEY_DOWNARROW: input_.history_next(); break;
                case KEY_PGUP: overlay_.scroll_page(1); break;
                case KEY_PGDN: overlay_.scroll_page(-1); break;
                case KEY_MWHEELUP: overlay_.scroll(3); break;
                case KEY_MWHEELDOWN: overlay_.scroll(-3); break;
                default: break;
            }
            return true;
        case EventType::KeyUp: return false;
        case EventType::Text:
            if (swallow_text_) {
                swallow_text_ = false;
                return true;
            }
            if (!overlay_.is_open()) return false;
            for (const char* p = e.text; *p; ++p) {
                const unsigned char c = static_cast<unsigned char>(*p);
                if (c >= 32 && c < 127) input_.insert_char(static_cast<char>(c));
            }
            return true;
        default: return false;
    }
}

}  // namespace mv
