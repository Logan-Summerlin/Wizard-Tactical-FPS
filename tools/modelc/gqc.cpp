// .gqc sidecar parsing (GDF; schema in tools/content_gen/README.md and
// docs/design/content-tools.md).
#include <cmath>
#include <cstdlib>
#include <string>

#include "engine/core/gdf.h"
#include "engine/core/string_util.h"
#include "engine/formats/gmdl.h"
#include "tools/modelc/modelc.h"

namespace modelc {

namespace {

[[noreturn]] void fail(const std::string& file, uint32_t line, const std::string& what) {
    throw Error(file + ":" + std::to_string(line) + ": " + what);
}

std::string str(std::string_view v) { return std::string(v.data(), v.size()); }

double number(const grim::GdfNode& node, size_t i, const std::string& file) {
    double v = 0.0;
    if (i >= node.values.size() || !grim::parse_f64(node.values[i], &v) || !std::isfinite(v)) {
        fail(file, node.line, "'" + str(node.key) + "' expects a number as value " + std::to_string(i + 1));
    }
    return v;
}

DVec3 vec3(const grim::GdfNode& node, const std::string& file) {
    if (node.values.size() != 3) fail(file, node.line, "'" + str(node.key) + "' expects 3 numbers");
    return DVec3(number(node, 0, file), number(node, 1, file), number(node, 2, file));
}

std::string single(const grim::GdfNode& node, const std::string& file) {
    if (node.values.size() != 1) fail(file, node.line, "'" + str(node.key) + "' expects one value");
    return str(node.values[0]);
}

uint32_t frame_number(const grim::GdfNode& node, const std::string& file) {
    uint32_t v = 0;
    if (node.values.size() != 1 || !grim::parse_u32(node.values[0], &v)) {
        fail(file, node.line, "'" + str(node.key) + "' expects a non-negative integer");
    }
    return v;
}

// 'lod <index> "<mesh>" [screen_height]'.
GqcLod parse_lod(const grim::GdfNode& n, const std::string& file) {
    if (n.values.size() < 2 || n.values.size() > 3) fail(file, n.line, "usage: lod <index> \"<mesh>\" [screen_height]");
    GqcLod lod;
    int32_t index = 0;
    if (!grim::parse_i32(n.values[0], &index) || index < 0 || index >= static_cast<int32_t>(grim::gmdl::kMaxLods)) {
        fail(file, n.line, "LOD index must be 0.." + std::to_string(grim::gmdl::kMaxLods - 1));
    }
    lod.index = index;
    lod.mesh = str(n.values[1]);
    if (n.values.size() == 3) {
        lod.screen_height = number(n, 2, file);
        if (lod.screen_height < 0.0) fail(file, n.line, "LOD screen height must be >= 0");
    }
    return lod;
}

// 'anim <name> [loop]'. A clip may be listed only once: `listed` holds the earlier ones.
GqcAnim parse_anim(const grim::GdfNode& n, const std::string& file, const std::vector<GqcAnim>& listed) {
    if (n.values.empty() || n.values.size() > 2) fail(file, n.line, "usage: anim <name> [loop]");
    GqcAnim a;
    a.name = str(n.values[0]);
    if (n.values.size() == 2) {
        if (n.values[1] != "loop") fail(file, n.line, "anim: unknown option '" + str(n.values[1]) + "'");
        a.loop = true;
    }
    for (const GqcAnim& other : listed) {
        if (other.name == a.name) fail(file, n.line, "animation '" + a.name + "' listed twice");
    }
    return a;
}

// 'hitbox { bone <name>  group <name>  mins x y z  maxs x y z }'; the group is optional.
GqcHitbox parse_hitbox(const grim::GdfNode& n, const std::string& file) {
    GqcHitbox hb;
    hb.line = static_cast<int>(n.line);
    bool have_bone = false, have_mins = false, have_maxs = false;
    for (const grim::GdfNode& c : n.children()) {
        const std::string ck = str(c.key);
        if (ck == "bone") {
            hb.bone = single(c, file);
            have_bone = true;
        } else if (ck == "group") {
            const int g = hit_group_from_name(single(c, file));
            if (g < 0) fail(file, c.line, "unknown hit group '" + single(c, file) + "'");
            hb.group = static_cast<uint32_t>(g);
        } else if (ck == "mins") {
            hb.mins = vec3(c, file);
            have_mins = true;
        } else if (ck == "maxs") {
            hb.maxs = vec3(c, file);
            have_maxs = true;
        } else {
            fail(file, c.line, "hitbox: unknown key '" + ck + "'");
        }
    }
    if (!have_bone || !have_mins || !have_maxs) fail(file, n.line, "hitbox needs bone, mins and maxs");
    for (int i = 0; i < 3; ++i) {
        if (hb.mins[i] > hb.maxs[i]) fail(file, n.line, "hitbox mins > maxs");
    }
    return hb;
}

// 'attachment { name <name>  bone <name>  offset x y z  angles p y r }'; offset and angles are
// optional. A name may be defined only once: `defined` holds the earlier attachments.
GqcAttachment parse_attachment(const grim::GdfNode& n, const std::string& file,
                               const std::vector<GqcAttachment>& defined) {
    GqcAttachment at;
    at.line = static_cast<int>(n.line);
    for (const grim::GdfNode& c : n.children()) {
        const std::string ck = str(c.key);
        if (ck == "name") {
            at.name = single(c, file);
        } else if (ck == "bone") {
            at.bone = single(c, file);
        } else if (ck == "offset") {
            at.offset = vec3(c, file);
        } else if (ck == "angles") {
            at.angles = vec3(c, file);
            at.has_angles = true;
        } else {
            fail(file, c.line, "attachment: unknown key '" + ck + "'");
        }
    }
    if (at.name.empty() || at.bone.empty()) fail(file, n.line, "attachment needs name and bone");
    if (at.name.size() >= sizeof(grim::gmdl::Attachment::name)) fail(file, n.line, "attachment name too long");
    for (const GqcAttachment& other : defined) {
        if (other.name == at.name) fail(file, n.line, "attachment '" + at.name + "' defined twice");
    }
    return at;
}

// 'event { anim <clip>  frame <n>  name <name> }'.
GqcEvent parse_event(const grim::GdfNode& n, const std::string& file) {
    GqcEvent ev;
    ev.line = static_cast<int>(n.line);
    bool have_frame = false;
    for (const grim::GdfNode& c : n.children()) {
        const std::string ck = str(c.key);
        if (ck == "anim") {
            ev.anim = single(c, file);
        } else if (ck == "frame") {
            ev.frame = frame_number(c, file);
            have_frame = true;
        } else if (ck == "name") {
            ev.name = single(c, file);
        } else {
            fail(file, c.line, "event: unknown key '" + ck + "'");
        }
    }
    if (ev.anim.empty() || ev.name.empty() || !have_frame) fail(file, n.line, "event needs anim, frame and name");
    if (ev.name.size() >= sizeof(grim::gmdl::Event::name)) fail(file, n.line, "event name too long");
    return ev;
}

// Applies one statement of the model block to `spec`. An unknown key is not an error: it is
// ignored with a warning.
void parse_statement(const grim::GdfNode& n, const std::string& file, GqcSpec& spec) {
    const std::string key = str(n.key);
    if (key == "source") {
        spec.source = single(n, file);
    } else if (key == "scale") {
        if (n.values.size() != 1) fail(file, n.line, "'scale' expects one number");
        spec.scale = number(n, 0, file);
        if (!(spec.scale > 0.0)) fail(file, n.line, "'scale' must be positive");
    } else if (key == "fps") {
        if (n.values.size() != 1) fail(file, n.line, "'fps' expects one number");
        spec.fps = number(n, 0, file);
        if (!(spec.fps >= 1.0 && spec.fps <= 240.0)) fail(file, n.line, "'fps' must be in [1, 240]");
    } else if (key == "lod") {
        spec.lods.push_back(parse_lod(n, file));
    } else if (key == "anim") {
        spec.anims.push_back(parse_anim(n, file, spec.anims));
    } else if (key == "hitbox") {
        spec.hitboxes.push_back(parse_hitbox(n, file));
    } else if (key == "attachment") {
        spec.attachments.push_back(parse_attachment(n, file, spec.attachments));
    } else if (key == "event") {
        spec.events.push_back(parse_event(n, file));
    } else {
        spec.warnings.push_back(file + ":" + std::to_string(n.line) + ": unknown key '" + key + "' ignored");
    }
}

}  // namespace

int hit_group_from_name(const std::string& name) {
    static const char* const kNames[] = {"generic", "head", "chest", "stomach", "arm", "leg"};
    for (int i = 0; i < 6; ++i) {
        if (name == kNames[i]) return i;
    }
    uint32_t v = 0;
    if (grim::parse_u32(name, &v) && v <= grim::gmdl::kHitLeg) return static_cast<int>(v);
    return -1;
}

GqcSpec parse_gqc(const std::string& text, const std::string& file) {
    grim::GdfDocument doc(grim::MemTag::Tools);
    if (grim::Status st = grim::gdf_parse(text, file.c_str(), doc); !st) throw Error(st.error().message);

    // The statements live in a 'model <name> { ... }' block; a bare list of
    // statements at the top level is accepted too.
    const grim::GdfNode* model = doc.root().find("model");
    GqcSpec spec;
    if (model) {
        if (!model->has_block) fail(file, model->line, "'model' needs a { ... } block");
        if (!model->values.empty()) spec.name = str(model->values[0]);
        if (doc.root().count("model") > 1) spec.warnings.push_back(file + ": several 'model' blocks; using the first");
    } else {
        model = &doc.root();
    }

    for (const grim::GdfNode& n : model->children()) parse_statement(n, file, spec);
    if (spec.source.empty()) fail(file, model->line, "missing 'source'");
    return spec;
}

}  // namespace modelc
