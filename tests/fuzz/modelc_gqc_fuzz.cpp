// Fuzz target: modelc's .gqc sidecar parser (tools/modelc/gqc.cpp): the model
// description modelc reads next to a glTF (name, source, scale, fps, LODs,
// clips, hit boxes, attachments, events). The glTF side is cgltf (third
// party) and is not fuzzed here.
//
// Input: .gqc text. modelc::Error is the expected rejection; any other
// exception escapes and is a finding. Accepted specs must hold only finite
// numbers and known hit groups.
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "engine/formats/gmdl.h"
#include "tests/fuzz/fuzz_common.h"
#include "tools/modelc/modelc.h"

namespace {

void check(bool ok) {
    if (!ok) std::abort();
}

bool finite(const modelc::DVec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    modelc::GqcSpec spec;
    try {
        spec = modelc::parse_gqc(text, "fuzz.gqc");
    } catch (const modelc::Error&) {
        return 0;
    }
    check(std::isfinite(spec.scale) && std::isfinite(spec.fps));
    for (const modelc::GqcHitbox& h : spec.hitboxes) {
        check(finite(h.mins) && finite(h.maxs));
        grim_fuzz::consume(h.group);
    }
    for (const modelc::GqcAttachment& a : spec.attachments) check(finite(a.offset) && finite(a.angles));
    for (const modelc::GqcLod& l : spec.lods) grim_fuzz::consume(l.screen_height);
    for (const modelc::GqcEvent& e : spec.events) grim_fuzz::consume(e.frame);
    grim_fuzz::consume(modelc::hit_group_from_name(spec.name));
    return 0;
}
