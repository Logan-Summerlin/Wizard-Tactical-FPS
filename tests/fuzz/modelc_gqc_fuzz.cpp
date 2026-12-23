// Fuzz target: modelc's .gqc parser (tools/modelc/gqc.cpp). Input: .gqc text. Accepted specs hold only finite numbers.
#include <string>

#include "tests/fuzz/fuzz_common.h"
#include "tools/modelc/modelc.h"

namespace {

using grim_fuzz::check;

bool finite(const modelc::DVec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return grim_fuzz::init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    modelc::GqcSpec spec;
    try {
        spec = modelc::parse_gqc(std::string(grim_fuzz::as_text(data, size)), "fuzz.gqc");
    } catch (const modelc::Error&) {
        return 0;
    }
    check(std::isfinite(spec.scale) && std::isfinite(spec.fps));
    for (const modelc::GqcHitbox& h : spec.hitboxes) check(finite(h.mins) && finite(h.maxs));
    for (const modelc::GqcAttachment& a : spec.attachments) check(finite(a.offset) && finite(a.angles));
    grim_fuzz::consume(modelc::hit_group_from_name(spec.name));
    return 0;
}
