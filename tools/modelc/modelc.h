// modelc: glTF 2.0 + .gqc sidecar -> .gmdl (PROJECT_PLAN §6.6, §15.4, §16).
//
//   modelc <file.gqc> -o <out.gmdl> [--content <content_root>] [--quiet]
//   modelc --dump <file.gmdl>                 print a compiled model's contents
//
// Pipeline (details and math in docs/design/content-tools.md):
//   1. Parse the .gqc (GDF, engine/core/gdf.h) and load its glTF with cgltf
//      (embedded base64 buffers or external .bin files).
//   2. Axis conversion glTF -> engine: engine.x = gltf.z, engine.y = gltf.x,
//      engine.z = gltf.y (a proper rotation, so winding is preserved), then
//      positions times `scale` (metres -> inches).
//   3. Skeleton: the skin's joints (<= 48) ordered so parents precede
//      children; local bind TRS in engine space; inverse bind matrices
//      recomputed in engine space and checked against the glTF ones.
//   4. Meshes per LOD ('lod <i> "<mesh>" [screen_height]', default: every
//      mesh is LOD0), one gmdl mesh per (LOD, material); 2 strongest weights
//      per vertex renormalised to 255; positions/UVs quantised to u16 over
//      their range, normals octahedral snorm16; meshoptimizer vertex cache +
//      fetch optimisation; 16-bit indices when the model has <= 65535 vertices.
//   5. Clips ('anim <name> [loop]') sampled at 30 fps into per-frame local
//      translation + snorm16 rotation (LINEAR with slerp, STEP, CUBICSPLINE).
//   6. Hit boxes / attachments (model-space engine units at the bind pose)
//      converted to bone space; events; culling bounds over the bind pose and
//      every animation frame (skinned with the runtime, engine/anim).
//
// The library throws modelc::Error for bad input (tools may use exceptions);
// run() turns that into a message and a non-zero exit code.
#pragma once

#include <cstdint>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

#include "tools/modelc/dmath.h"

namespace modelc {

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitUsage = 2;

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// -- .gqc sidecar -------------------------------------------------------------

struct GqcLod {
    int index = 0;
    std::string mesh;             // glTF mesh (or node) name
    double screen_height = -1.0;  // < 0: default
};

struct GqcAnim {
    std::string name;
    bool loop = false;
};

struct GqcHitbox {
    std::string bone;
    uint32_t group = 0;           // gmdl::HitGroup
    DVec3 mins, maxs;             // engine units/axes, relative to the bone's bind origin
    int line = 0;
};

struct GqcAttachment {
    std::string name;
    std::string bone;
    DVec3 offset;                 // engine units/axes, relative to the bone's bind origin
    DVec3 angles;                 // optional pitch yaw roll (degrees, model space)
    bool has_angles = false;
    int line = 0;
};

struct GqcEvent {
    std::string anim;
    uint32_t frame = 0;
    std::string name;
    int line = 0;
};

struct GqcSpec {
    std::string name;             // model <name>
    std::string source;           // glTF path relative to the content root
    double scale = 1.0;
    double fps = 30.0;            // sampling rate (event frames use it)
    std::vector<GqcLod> lods;
    std::vector<GqcAnim> anims;
    std::vector<GqcHitbox> hitboxes;
    std::vector<GqcAttachment> attachments;
    std::vector<GqcEvent> events;
    std::vector<std::string> warnings;
};

// Parses .gqc text; throws Error("<file>:<line>: ...").
GqcSpec parse_gqc(const std::string& text, const std::string& file_name);

// Hit group name (generic|head|chest|stomach|arm|leg) -> gmdl::HitGroup; -1 if unknown.
int hit_group_from_name(const std::string& name);

// -- Compilation ----------------------------------------------------------------

struct CompileOptions {
    std::string gqc_path;
    std::string content_root;     // empty: resolve 'source' next to the .gqc
};

struct LodReport {
    uint32_t meshes = 0;
    uint32_t vertices = 0;
    uint32_t triangles = 0;
    double screen_height = 0.0;
};

struct AnimReport {
    std::string name;
    uint32_t frames = 0;
    double duration = 0.0;        // seconds (frames - 1) / fps
    double source_duration = 0.0; // glTF clip length
    bool loop = false;
};

struct CompileReport {
    std::string model_name;
    std::string gltf_path;
    std::vector<LodReport> lods;
    uint32_t bones = 0;
    uint32_t vertices = 0;
    uint32_t indices = 0;
    uint32_t index_size = 2;
    std::vector<AnimReport> anims;
    uint32_t hitboxes = 0;
    uint32_t attachments = 0;
    uint32_t events = 0;
    float bounds_min[3] = {0, 0, 0};
    float bounds_max[3] = {0, 0, 0};
    float bind_bounds_min[3] = {0, 0, 0};
    float bind_bounds_max[3] = {0, 0, 0};
    double max_position_error = 0.0;   // quantisation, engine units
    size_t file_bytes = 0;
    std::vector<std::string> warnings;
};

// Compiles the model described by options.gqc_path into .gmdl bytes.
// Throws Error on failure. The result has been re-loaded and validated with
// grim::Model.
std::vector<uint8_t> compile_model(const CompileOptions& options, CompileReport* report);

// Human-readable summary (one block, used by the CLI).
void print_report(const CompileReport& report, std::ostream& out);

// Command-line entry point (see the top of this file). Returns an exit code.
int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err);

}  // namespace modelc
