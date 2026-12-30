// Console front end: platform events onto the console model and overlay (see
// console_host.h).
#include "engine/render/console_host.h"

#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/render/render.h"

namespace grim {
namespace {

ConsoleHost* g_console = nullptr;

void stage_console(const RenderFrame& frame, void* user) {
    ConsoleHost* con = static_cast<ConsoleHost*>(user);
    con->overlay().draw(frame.width, frame.height, frame.time);
}

void cmd_toggleconsole(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (g_console) g_console->toggle();
}

// Render tests clear the start-up lines (driver strings) with it before they
// print deterministic console text.
void cmd_clear(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (g_console) g_console->buffer().clear();
}

bool ctrl_down() { return key_is_down(KEY_CTRL); }
bool shift_down() { return key_is_down(KEY_SHIFT); }

}  // namespace

ConsoleHost* console_host() { return g_console; }

bool ConsoleHost::init_buffer() {
    g_console = this;
    if (!buffer_.init(1024)) return false;
    buffer_.attach_to_log();
    return true;
}

void ConsoleHost::init_overlay(FontHandle font, f32 font_scale, const char* version) {
    overlay_.init(&buffer_, &input_, font, font_scale);
    overlay_.set_version(version);
    stage_ = render_register_stage("console", kRenderStageConsole, stage_console, this);
    if (!cmd_exists("toggleconsole")) cmd_register("toggleconsole", cmd_toggleconsole, "Opens or closes the console");
    if (!cmd_exists("clear")) cmd_register("clear", cmd_clear, "Clears the console scrollback");
}

void ConsoleHost::shutdown() {
    if (stage_) render_unregister_stage(stage_);
    stage_ = 0;
    buffer_.detach_from_log();
    buffer_.shutdown();
    if (g_console == this) g_console = nullptr;
}

void ConsoleHost::set_open(bool open) {
    if (open == overlay_.is_open()) return;
    overlay_.set_open(open);
    if (open) {
        if (on_open_) on_open_();  // keys held for gameplay must not stick
        set_relative_mouse(false);
        text_was_on_ = text_input_active();
        text_input_start();
    } else if (!text_was_on_) {  // else a menu field below is still being edited
        text_input_stop();
    }
}

void ConsoleHost::toggle() {
    set_open(!overlay_.is_open());
    swallow_text_ = true;
}

void ConsoleHost::update(f32 dt) { overlay_.update(dt); }

void ConsoleHost::submit() {
    const char* line = input_.submit();
    if (!console_sensitive(line)) log_info("] %s", line);
    if (line[0]) {
        cbuf_add_text(line, CmdSource::Console);
        cbuf_add_text("\n", CmdSource::Console);
    }
    overlay_.scroll_to_bottom();
}

void ConsoleHost::paste() {
    char text[ConsoleInput::kMaxLength + 1];
    if (!clipboard_get(text, sizeof(text))) return;
    // Printable ASCII only; newlines become command separators.
    for (char* p = text; *p; ++p) {
        if (*p == '\n' || *p == '\r') *p = ';';
    }
    input_.insert_text(text);
}

bool ConsoleHost::handle_key(Key key) {
    switch (key) {
        case KEY_ENTER:
        case KEY_KP_ENTER: submit(); return true;
        case KEY_TAB: input_.complete(); return true;
        case KEY_BACKSPACE:
            if (ctrl_down()) {
                input_.delete_word_left();
            } else {
                input_.backspace();
            }
            return true;
        case KEY_DEL: input_.delete_char(); return true;
        case KEY_LEFTARROW:
            if (ctrl_down()) {
                input_.move_word_left();
            } else {
                input_.move_left();
            }
            return true;
        case KEY_RIGHTARROW:
            if (ctrl_down()) {
                input_.move_word_right();
            } else {
                input_.move_right();
            }
            return true;
        case KEY_HOME:
            if (ctrl_down()) {
                overlay_.scroll(1 << 30);
            } else {
                input_.home();
            }
            return true;
        case KEY_END:
            if (ctrl_down()) {
                overlay_.scroll_to_bottom();
            } else {
                input_.end();
            }
            return true;
        case KEY_UPARROW: input_.history_prev(); return true;
        case KEY_DOWNARROW: input_.history_next(); return true;
        case KEY_PGUP: overlay_.scroll_page(1); return true;
        case KEY_PGDN: overlay_.scroll_page(-1); return true;
        case KEY_MWHEELUP: overlay_.scroll(ctrl_down() ? 12 : 3); return true;
        case KEY_MWHEELDOWN: overlay_.scroll(ctrl_down() ? -12 : -3); return true;
        case KEY_INS:
            if (shift_down()) paste();
            return true;
        default: break;
    }
    if (ctrl_down()) {
        if (key == key_from_char('v')) {
            paste();
        } else if (key == key_from_char('c')) {
            input_.clear();
        } else if (key == key_from_char('l')) {
            buffer_.clear();
        } else if (key == key_from_char('a')) {
            input_.home();
        } else if (key == key_from_char('e')) {
            input_.end();
        } else {
            return false;
        }
        return true;
    }
    return false;
}

bool ConsoleHost::handle_event(const Event& e) {
    switch (e.type) {
        case EventType::KeyDown:
            if (e.key == KEY_BACKQUOTE && !e.repeat) {
                toggle();
                return true;
            }
            // Any other key press means the toggle key's text (if any) has
            // already arrived; stop swallowing.
            swallow_text_ = false;
            if (!overlay_.is_open()) return false;
            if (e.key == KEY_ESCAPE) {
                set_open(false);
                return true;
            }
            handle_key(e.key);
            return true;  // gameplay never sees keys while the console is open
        case EventType::KeyUp:
            // Releases still reach the binds so +commands end even if the
            // console opened while the key was held.
            return false;
        case EventType::Text:
            if (swallow_text_) {
                // The character produced by the toggle key itself ('`', '~',
                // or whatever the layout puts there).
                swallow_text_ = false;
                return true;
            }
            if (!overlay_.is_open()) return false;
            if (ctrl_down()) return true;  // shortcuts handled as keys
            for (const char* p = e.text; *p; ++p) {
                const unsigned char c = static_cast<unsigned char>(*p);
                if (c >= 32 && c < 127) input_.insert_char(static_cast<char>(c));
            }
            return true;
        default: return false;
    }
}

}  // namespace grim
