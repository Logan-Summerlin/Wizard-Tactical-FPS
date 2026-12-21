// The settings pages of the menu (see cl_menu.h): video, audio, mouse, key
// rebinding, crosshair and HUD, and the controls help that lists the same
// actions. A setting is a row over a cvar (a slider or a list of choices)
// from kSettings, or one of the few special rows (preset, window mode and
// resolution, invert); every change goes through cvar_set like the console.
#include <cmath>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/string_util.h"
#include "engine/platform/platform.h"
#include "engine/render/presets.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_menu.h"

namespace game {

namespace {

struct Choice {
    const char* label;
    const char* value;
};

constexpr Choice kOnOff[] = {{"Off", "0"}, {"On", "1"}};
constexpr Choice kCrosshairStyles[] = {{"Cross", "0"}, {"Cross and dot", "1"}, {"Dot", "2"}, {"T", "3"}};
constexpr Choice kCrosshairColors[] = {{"Green", "120 255 140"}, {"Yellow", "255 230 80"},   {"Red", "255 80 80"},
                                       {"Cyan", "80 230 255"},   {"Magenta", "255 100 255"}, {"White", "255 255 255"}};
constexpr Choice kHudScales[] = {{"Auto", "0"}, {"1x", "1"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}};

enum class SettingKind : u8 { Slider, Choice, Preset, WindowMode, Resolution, ApplyVideo, Invert };

struct SettingDef {
    MenuScreen page;
    const char* label;
    SettingKind kind;
    const char* cvar = nullptr;
    f32 min = 0.0f, max = 1.0f, step = 0.1f;  // Slider
    i32 decimals = 0;                         // Slider: digits shown after the point
    bool percent = false;                     // Slider: 0..1 shown as 0..100%
    const Choice* choices = nullptr;          // Choice
    u32 choice_count = 0;
};

constexpr SettingDef special(MenuScreen page, const char* label, SettingKind kind) {
    return SettingDef{.page = page, .label = label, .kind = kind};
}

constexpr SettingDef slider(MenuScreen page, const char* label, const char* cvar, f32 min, f32 max, f32 step,
                            i32 decimals = 0) {
    return SettingDef{.page = page,
                      .label = label,
                      .kind = SettingKind::Slider,
                      .cvar = cvar,
                      .min = min,
                      .max = max,
                      .step = step,
                      .decimals = decimals};
}

// A 0..1 cvar shown as a percentage in steps of 5%.
constexpr SettingDef volume(MenuScreen page, const char* label, const char* cvar) {
    return SettingDef{
        .page = page, .label = label, .kind = SettingKind::Slider, .cvar = cvar, .step = 0.05f, .percent = true};
}

constexpr SettingDef choice(MenuScreen page, const char* label, const char* cvar, grim::Span<const Choice> choices) {
    return SettingDef{.page = page,
                      .label = label,
                      .kind = SettingKind::Choice,
                      .cvar = cvar,
                      .choices = choices.data(),
                      .choice_count = static_cast<u32>(choices.size())};
}

constexpr MenuScreen kVideo = MenuScreen::Video;
constexpr MenuScreen kAudio = MenuScreen::Audio;
constexpr MenuScreen kMouse = MenuScreen::Mouse;
constexpr MenuScreen kCross = MenuScreen::Crosshair;

// The pages in display order.
const SettingDef kSettings[] = {
    special(kVideo, "Graphics preset", SettingKind::Preset),
    special(kVideo, "Window mode", SettingKind::WindowMode),
    special(kVideo, "Resolution", SettingKind::Resolution),
    special(kVideo, "Apply window mode and resolution", SettingKind::ApplyVideo),
    slider(kVideo, "Field of view", "fov_desired", 60.0f, 110.0f, 5.0f),
    slider(kVideo, "Brightness", "r_gamma", 0.5f, 2.0f, 0.05f, 2),
    volume(kAudio, "Master volume", "volume"),
    volume(kAudio, "Effects volume", "snd_sfxvolume"),
    volume(kAudio, "Music volume", "snd_musicvolume"),
    volume(kAudio, "Voice volume", "snd_voicevolume"),
    choice(kAudio, "Character voices", "cl_voice", kOnOff),
    slider(kMouse, "Sensitivity", "sensitivity", 0.1f, 10.0f, 0.1f, 1),
    special(kMouse, "Invert mouse", SettingKind::Invert),
    choice(kMouse, "Raw input", "m_rawinput", kOnOff),
    choice(kCross, "Style", "cl_crosshair_style", kCrosshairStyles),
    slider(kCross, "Size", "cl_crosshair_size", 1.0f, 16.0f, 1.0f),
    slider(kCross, "Gap", "cl_crosshair_gap", 0.0f, 10.0f, 1.0f),
    slider(kCross, "Thickness", "cl_crosshair_thickness", 1.0f, 4.0f, 1.0f),
    choice(kCross, "Colour", "cl_crosshair_color", kCrosshairColors),
    choice(kCross, "Outline", "cl_crosshair_outline", kOnOff),
    choice(kCross, "HUD scale", "cl_hud_scale", kHudScales),
    choice(kCross, "Captions", "cl_captions", kOnOff),
};
constexpr u32 kSettingCount = sizeof(kSettings) / sizeof(kSettings[0]);

// The rebindable actions (Keys page) and the controls help, in display order.
struct KeyAction {
    const char* command;
    const char* title;
};
constexpr KeyAction kKeyActions[] = {
    {"+forward", "Move forward"},
    {"+back", "Move back"},
    {"+moveleft", "Strafe left"},
    {"+moveright", "Strafe right"},
    {"+jump", "Jump"},
    {"+duck", "Crouch"},
    {"+walk", "Walk (silent)"},
    {"+attack", "Primary cast"},
    {"+attack2", "Alt cast / zoom"},
    {"+reload", "Recharge"},
    {"+use", "Use, plant, seal"},
    {"+spell", "Signature spell"},
    {"slot1", "Focus"},
    {"slot2", "Wand"},
    {"slot3", "Melee"},
    {"slot4", "Scrolls and runes"},
    {"slot5", "Rift Seed"},
    {"lastinv", "Last item"},
    {"invnext", "Next item"},
    {"invprev", "Previous item"},
    {"drop", "Drop item"},
    {"buymenu", "Buy menu"},
    {"+showscores", "Scoreboard"},
    {"+inspect", "Inspect item"},
    {"toggleconsole", "Console"},
    {"screenshot", "Screenshot"},
};
constexpr u32 kKeyActionCount = sizeof(kKeyActions) / sizeof(kKeyActions[0]);
constexpr u32 kKeysPerAction = 2;

// The window mode and resolution chosen on the Video page until Apply.
struct VideoChoice {
    i32 mode = 0;  // vid_mode: 0 windowed, 1 fullscreen, 2 borderless
    i32 width = 1280;
    i32 height = 720;
};

VideoChoice& video_choice() {
    static VideoChoice v;
    return v;
}

const grim::Cvar* find(const char* name) { return name ? grim::cvar_find(name) : nullptr; }

void set_cvar(const char* name, std::string_view value) { grim::cvar_set(name, value, grim::CvarSource::Console); }

void set_cvar_f(const char* name, f32 value) {
    char text[32];
    grim::str_format_float(text, sizeof(text), value);
    set_cvar(name, text);
}

// ---- Sliders and choices --------------------------------------------------------------------------

// The index of the choice the cvar holds (text, else numeric equality); -1 for none.
i32 choice_index(const SettingDef& def) {
    const grim::Cvar* c = find(def.cvar);
    if (!c) return -1;
    for (u32 i = 0; i < def.choice_count; ++i) {
        f32 v = 0.0f;
        const bool numeric = c->is_numeric() && grim::parse_f32(def.choices[i].value, &v);
        if (numeric ? std::fabs(c->f() - v) < 1e-4f : grim::str_iequal(c->view(), def.choices[i].value)) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

void slider_row(const SettingDef& def, MenuRow* row) {
    const grim::Cvar* c = find(def.cvar);
    const f32 v = c ? c->f() : def.min;
    row->fraction = grim::clamp((v - def.min) / (def.max - def.min), 0.0f, 1.0f);
    row->value.format("%.*f%s", def.decimals, static_cast<double>(def.percent ? v * 100.0f : v),
                      def.percent ? "%" : "");
}

// Sets a slider `steps` whole steps above its minimum, rounded to the digits it
// shows (so the config says "2.1", not "2.0999999").
void set_slider(const SettingDef& def, f32 steps) {
    const f32 v = grim::clamp(def.min + steps * def.step, def.min, def.max);
    const f32 unit = std::pow(10.0f, static_cast<f32>(def.percent ? def.decimals + 2 : def.decimals));
    set_cvar_f(def.cvar, std::round(v * unit) / unit);
}

// Steps a slider, landing on whole steps from the minimum.
void slider_step(const SettingDef& def, i32 direction) {
    const grim::Cvar* c = find(def.cvar);
    if (!c) return;
    const f32 steps = std::round((c->f() - def.min) / def.step) + static_cast<f32>(direction);
    set_slider(def, steps);
}

void choice_step(const SettingDef& def, i32 direction) {
    const i32 n = static_cast<i32>(def.choice_count);
    const i32 now = choice_index(def);
    const i32 next = now < 0 ? 0 : (now + n + direction) % n;
    set_cvar(def.cvar, def.choices[next].value);
}

// ---- Video --------------------------------------------------------------------------------------------

constexpr struct {
    i32 mode;
    const char* label;
} kWindowModes[] = {{0, "Windowed"}, {2, "Borderless"}, {1, "Fullscreen"}};

const char* window_mode_label(i32 mode) {
    for (const auto& m : kWindowModes) {
        if (m.mode == mode) return m.label;
    }
    return "?";
}

// The resolutions to choose from: the display's modes, or common sizes without a display (tests).
u32 resolutions(grim::DisplaySize* out, u32 capacity) {
    const u32 n = grim::display_mode_sizes(out, capacity);
    if (n > 0) return n;
    constexpr grim::DisplaySize kCommon[] = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}};
    u32 i = 0;
    for (; i < capacity && i < sizeof(kCommon) / sizeof(kCommon[0]); ++i) out[i] = kCommon[i];
    return i;
}

void step_resolution(i32 direction) {
    VideoChoice& v = video_choice();
    grim::DisplaySize sizes[64];
    const u32 n = resolutions(sizes, 64);
    if (n == 0) return;
    // The current size, or the first one larger than it.
    u32 at = 0;
    while (at < n && sizes[at].width * sizes[at].height < v.width * v.height) ++at;
    const bool exact = at < n && sizes[at].width == v.width && sizes[at].height == v.height;
    i32 next = static_cast<i32>(at) + (direction > 0 ? (exact ? 1 : 0) : -1);
    next = grim::clamp(next, 0, static_cast<i32>(n) - 1);
    v.width = sizes[next].width;
    v.height = sizes[next].height;
}

bool video_changed() {
    const VideoChoice& v = video_choice();
    return v.mode != grim::vid_mode.i() ||
           (v.mode != 2 && (v.width != grim::vid_width.i() || v.height != grim::vid_height.i()));
}

void apply_video() {
    const VideoChoice& v = video_choice();
    char text[96];
    grim::str_format(text, sizeof(text), "vid_mode %d\nvid_width %d\nvid_height %d\nvid_apply\n", v.mode, v.width,
                     v.height);
    grim::cbuf_add_text(text);
}

void preset_row(MenuRow* row) {
    grim::GraphicsPreset p = grim::GraphicsPreset::Medium;
    if (!grim::preset_matching(&p)) {
        row->value.assign("Custom");
        return;
    }
    row->value.assign(grim::preset_name(p));
    if (!row->value.empty()) row->value.data()[0] = grim::to_upper_ascii(row->value[0]);
}

void preset_step(i32 direction) {
    grim::GraphicsPreset p = grim::GraphicsPreset::Medium;
    const i32 n = static_cast<i32>(grim::GraphicsPreset::Count);
    const i32 now = grim::preset_matching(&p) ? static_cast<i32>(p) : -1;
    const i32 next = now < 0 ? static_cast<i32>(grim::GraphicsPreset::Medium) : (now + n + direction) % n;
    const auto preset = static_cast<grim::GraphicsPreset>(next);
    // r_preset applies the table when its value changes; the same name again re-applies it here.
    if (grim::str_iequal(grim::r_preset.view(), grim::preset_name(preset))) {
        grim::preset_apply(preset);
    } else {
        set_cvar("r_preset", grim::preset_name(preset));
    }
}

// ---- Rows ---------------------------------------------------------------------------------------------

void special_row(const SettingDef& def, MenuRow* row) {
    const VideoChoice& v = video_choice();
    switch (def.kind) {
        case SettingKind::Preset: preset_row(row); break;
        case SettingKind::WindowMode: row->value.assign(window_mode_label(v.mode)); break;
        case SettingKind::Resolution:
            if (v.mode == 2) {
                row->value.assign("Desktop");
                row->enabled = false;  // borderless always covers the desktop
            } else {
                row->value.format("%d x %d", v.width, v.height);
            }
            break;
        case SettingKind::ApplyVideo:
            row->kind = MenuRowKind::Button;
            row->enabled = video_changed();
            break;
        case SettingKind::Invert: {
            const grim::Cvar* pitch = find("m_pitch");
            row->value.assign(pitch && pitch->f() < 0.0f ? "On" : "Off");
            break;
        }
        default: break;
    }
}

void setting_row(const SettingDef& def, u8 id, MenuRows* out) {
    MenuRow& row = out->add(def.kind == SettingKind::Slider ? MenuRowKind::Slider : MenuRowKind::Value, id, def.label);
    if (def.kind == SettingKind::Slider) {
        slider_row(def, &row);
    } else if (def.kind == SettingKind::Choice) {
        // A value of no choice (set in the console) is shown as it is.
        const i32 i = choice_index(def);
        const grim::Cvar* c = find(def.cvar);
        if (i >= 0) {
            row.value.assign(def.choices[i].label);
        } else if (c) {
            row.value.assign(c->view());
        }
    } else {
        special_row(def, &row);
    }
}

// "W, UPARROW" (the key names of binds), or "---" when nothing is bound.
void format_keys(const char* command, grim::FixedString<48>* out) {
    grim::Key keys[kKeysPerAction];
    const u32 n = grim::min(binds_find(command, keys, kKeysPerAction), kKeysPerAction);
    out->clear();
    for (u32 i = 0; i < n; ++i) {
        if (i > 0) out->append(", ");
        for (const char* p = grim::key_name(keys[i]); p && *p; ++p) {
            out->append_char(grim::to_upper_ascii(*p));
        }
    }
    if (n == 0) out->assign("---");
}

void key_rows(MenuRows* out) {
    for (u32 i = 0; i < kKeyActionCount; ++i) {
        const bool waiting = menu_capturing_key() && menu_cursor() == out->count;
        MenuRow& row = out->add(MenuRowKind::Bind, static_cast<u8>(i), kKeyActions[i].title);
        if (waiting) {
            row.value.assign("press a key (Esc cancels)");
        } else {
            format_keys(kKeyActions[i].command, &row.value);
        }
    }
}

// "Move forward       W" (the font is monospaced, so the keys line up).
template <usize N>
void help_entry(u32 action, grim::FixedString<N>* out) {
    grim::FixedString<48> keys;
    format_keys(kKeyActions[action].command, &keys);
    out->format("%-18s %s", kKeyActions[action].title, keys.c_str());
}

// Two actions per line, so the whole list fits on one page.
void help_rows(MenuRows* out) {
    for (u32 i = 0; i < kKeyActionCount; i += 2) {
        MenuRow& row = out->add(MenuRowKind::Text, 0, "");
        help_entry(i, &row.label);
        if (i + 1 < kKeyActionCount) help_entry(i + 1, &row.value);
    }
    MenuRow& esc = out->add(MenuRowKind::Text, 0, "");
    esc.label.format("%-18s %s", "Menu, back", "ESCAPE");
    out->add(MenuRowKind::Text, 0, "Change the keys in Settings > Keys.");
}

const SettingDef* setting_of(MenuScreen page, const MenuRow& row) {
    if (row.id >= kSettingCount || kSettings[row.id].page != page) return nullptr;
    return &kSettings[row.id];
}

}  // namespace

void settings_rows(MenuScreen page, MenuRows* out) {
    if (page == MenuScreen::Keys) {
        key_rows(out);
        return;
    }
    if (page == MenuScreen::Help) {
        help_rows(out);
        return;
    }
    for (u32 i = 0; i < kSettingCount; ++i) {
        if (kSettings[i].page == page) setting_row(kSettings[i], static_cast<u8>(i), out);
    }
}

void settings_adjust(MenuScreen page, const MenuRow& row, i32 direction) {
    const SettingDef* def = setting_of(page, row);
    if (!def) return;
    VideoChoice& v = video_choice();
    switch (def->kind) {
        case SettingKind::Slider: slider_step(*def, direction); break;
        case SettingKind::Choice: choice_step(*def, direction); break;
        case SettingKind::Preset: preset_step(direction); break;
        case SettingKind::Resolution: step_resolution(direction); break;
        case SettingKind::WindowMode: {
            constexpr i32 kModeCount = sizeof(kWindowModes) / sizeof(kWindowModes[0]);
            i32 i = 0;
            while (i < kModeCount && kWindowModes[i].mode != v.mode) ++i;
            v.mode = kWindowModes[(i + kModeCount + direction) % kModeCount].mode;
            break;
        }
        case SettingKind::Invert: {
            const grim::Cvar* pitch = find("m_pitch");
            if (pitch) set_cvar_f("m_pitch", -pitch->f());
            break;
        }
        case SettingKind::ApplyVideo: break;
    }
}

void settings_activate(MenuScreen page, const MenuRow& row) {
    const SettingDef* def = setting_of(page, row);
    if (def && def->kind == SettingKind::ApplyVideo) {
        apply_video();
        return;
    }
    settings_adjust(page, row, 1);
}

void settings_set_fraction(MenuScreen page, const MenuRow& row, f32 fraction) {
    const SettingDef* def = setting_of(page, row);
    if (!def || def->kind != SettingKind::Slider) return;
    set_slider(*def, std::round(grim::clamp(fraction, 0.0f, 1.0f) * (def->max - def->min) / def->step));
}

void settings_video_begin() {
    VideoChoice& v = video_choice();
    v.mode = grim::vid_mode.i();
    v.width = grim::vid_width.i();
    v.height = grim::vid_height.i();
}

bool settings_bind_key(const MenuRow& row, grim::Key key) {
    if (row.kind != MenuRowKind::Bind || row.id >= kKeyActionCount) return false;
    if (key == grim::KEY_ESCAPE || key == grim::KEY_BACKQUOTE || !grim::key_is_valid(key)) return false;
    const char* command = kKeyActions[row.id].command;
    grim::Key keys[kKeysPerAction];
    if (binds_find(command, keys, kKeysPerAction) >= kKeysPerAction) settings_clear_binds(row);
    return binds_set(key, command);
}

void settings_clear_binds(const MenuRow& row) {
    if (row.kind != MenuRowKind::Bind || row.id >= kKeyActionCount) return;
    grim::Key key = grim::KEY_NONE;
    while (binds_find(kKeyActions[row.id].command, &key, 1) > 0) binds_set(key, nullptr);
}

}  // namespace game
