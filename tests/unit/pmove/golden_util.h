// Golden trajectory files for pmove (tests/golden/pmove/<name>.golden).
//
// Text, one file per scenario, meant to be diffed by humans:
//
//   # comment lines
//   name jump_flat
//   description Standing jump on flat ground ...
//   movevars 0x<hash of the MoveVars used>
//   item_speed 250
//   ticks 64
//   final_origin <x> <y> <z> | <hex x> <hex y> <hex z>
//   final_velocity <x> <y> <z> | <hex x> <hex y> <hex z>
//   final_flags 0x<PmoveFlags>
//   state_hash 0x<xxHash64 over every tick's bit-exact PmoveState>
//   samples <count>
//   s <tick> <ox> <oy> <oz> <vx> <vy> <vz> <flags>     (every 8 ticks and the last tick)
//
// Comparison (check_golden): tick and sample counts must match; every
// sample and the final values must be within 1/64 unit (positions) and
// 1/64 u/s (velocities). A different state hash or flags are reported as a
// MESSAGE only (informational: a bit-level change that stays within the
// tolerance). `grim_tests_pmove --update-goldens` rewrites the files; only
// do that with a design sign-off (docs/design/pmove.md, "Goldens").
#pragma once

#include <doctest.h>

#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "engine/core/math.h"
#include "test_support.h"

namespace pmtest {

inline constexpr float kGoldenPosTolerance = 1.0f / 64.0f;
inline constexpr float kGoldenVelTolerance = 1.0f / 64.0f;

struct GoldenSample {
    unsigned tick = 0;
    grim::Vec3 origin;
    grim::Vec3 velocity;
    unsigned flags = 0;
};

struct GoldenRecord {
    std::string name;
    std::string description;
    unsigned long long movevars_hash = 0;
    float item_speed = 0.0f;
    unsigned ticks = 0;
    grim::Vec3 final_origin;
    grim::Vec3 final_velocity;
    unsigned final_flags = 0;
    unsigned long long state_hash = 0;
    std::vector<GoldenSample> samples;
};

inline std::string golden_format_vec(grim::Vec3 v) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%.6f %.6f %.6f | %a %a %a", static_cast<double>(v.x), static_cast<double>(v.y),
                  static_cast<double>(v.z), static_cast<double>(v.x), static_cast<double>(v.y),
                  static_cast<double>(v.z));
    return buf;
}

inline std::string golden_to_text(const GoldenRecord& g) {
    std::ostringstream o;
    char buf[512];
    o << "# Spellstrike pmove golden trajectory (tests/unit/pmove/pmove_golden_test.cpp).\n";
    o << "# Compared with a tolerance of 1/64 unit and 1/64 u/s per sample; the state hash is informational.\n";
    o << "# Regenerate ONLY with a design sign-off: grim_tests_pmove --update-goldens (docs/design/pmove.md).\n";
    o << "name " << g.name << "\n";
    o << "description " << g.description << "\n";
    std::snprintf(buf, sizeof(buf), "movevars 0x%016llx\n", g.movevars_hash);
    o << buf;
    std::snprintf(buf, sizeof(buf), "item_speed %g\n", static_cast<double>(g.item_speed));
    o << buf;
    o << "ticks " << g.ticks << "\n";
    o << "final_origin " << golden_format_vec(g.final_origin) << "\n";
    o << "final_velocity " << golden_format_vec(g.final_velocity) << "\n";
    std::snprintf(buf, sizeof(buf), "final_flags 0x%x\n", g.final_flags);
    o << buf;
    std::snprintf(buf, sizeof(buf), "state_hash 0x%016llx\n", g.state_hash);
    o << buf;
    o << "samples " << g.samples.size() << "\n";
    o << "#  tick     origin.x     origin.y     origin.z   velocity.x   velocity.y   velocity.z  flags\n";
    for (const GoldenSample& s : g.samples) {
        std::snprintf(buf, sizeof(buf), "s %5u %12.6f %12.6f %12.6f %12.6f %12.6f %12.6f 0x%x\n", s.tick,
                      static_cast<double>(s.origin.x), static_cast<double>(s.origin.y), static_cast<double>(s.origin.z),
                      static_cast<double>(s.velocity.x), static_cast<double>(s.velocity.y),
                      static_cast<double>(s.velocity.z), s.flags);
        o << buf;
    }
    return o.str();
}

// Parses "x y z | hx hy hz": the exact hex values win when present.
inline bool golden_parse_vec(std::istringstream& in, grim::Vec3* out) {
    std::string a, b, c, bar, ha, hb, hc;
    if (!(in >> a >> b >> c)) return false;
    *out =
        grim::Vec3(std::strtof(a.c_str(), nullptr), std::strtof(b.c_str(), nullptr), std::strtof(c.c_str(), nullptr));
    if (in >> bar >> ha >> hb >> hc) {
        if (bar == "|") {
            *out = grim::Vec3(std::strtof(ha.c_str(), nullptr), std::strtof(hb.c_str(), nullptr),
                              std::strtof(hc.c_str(), nullptr));
        }
    }
    return true;
}

inline bool golden_parse(const std::string& text, GoldenRecord* g, std::string* error) {
    std::istringstream lines(text);
    std::string line;
    int line_no = 0;
    size_t expect_samples = 0;
    while (std::getline(lines, line)) {
        ++line_no;
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string key;
        in >> key;
        bool ok = true;
        if (key == "name") {
            ok = static_cast<bool>(in >> g->name);
        } else if (key == "description") {
            std::getline(in, g->description);
            if (!g->description.empty() && g->description[0] == ' ') g->description.erase(0, 1);
        } else if (key == "movevars") {
            std::string h;
            ok = static_cast<bool>(in >> h);
            g->movevars_hash = std::strtoull(h.c_str(), nullptr, 16);
        } else if (key == "item_speed") {
            ok = static_cast<bool>(in >> g->item_speed);
        } else if (key == "ticks") {
            ok = static_cast<bool>(in >> g->ticks);
        } else if (key == "final_origin") {
            ok = golden_parse_vec(in, &g->final_origin);
        } else if (key == "final_velocity") {
            ok = golden_parse_vec(in, &g->final_velocity);
        } else if (key == "final_flags") {
            std::string h;
            ok = static_cast<bool>(in >> h);
            g->final_flags = static_cast<unsigned>(std::strtoul(h.c_str(), nullptr, 16));
        } else if (key == "state_hash") {
            std::string h;
            ok = static_cast<bool>(in >> h);
            g->state_hash = std::strtoull(h.c_str(), nullptr, 16);
        } else if (key == "samples") {
            ok = static_cast<bool>(in >> expect_samples);
        } else if (key == "s") {
            GoldenSample s;
            std::string flags;
            ok = static_cast<bool>(in >> s.tick >> s.origin.x >> s.origin.y >> s.origin.z >> s.velocity.x >>
                                   s.velocity.y >> s.velocity.z >> flags);
            s.flags = static_cast<unsigned>(std::strtoul(flags.c_str(), nullptr, 16));
            if (ok) g->samples.push_back(s);
        } else {
            ok = false;
        }
        if (!ok) {
            *error = "line " + std::to_string(line_no) + ": cannot parse '" + line + "'";
            return false;
        }
    }
    if (g->samples.size() != expect_samples) {
        *error = "sample count " + std::to_string(g->samples.size()) + " != declared " + std::to_string(expect_samples);
        return false;
    }
    return true;
}

inline std::string golden_path(const std::string& name) {
    return grim_test::source_path("tests/golden/pmove/") + name + ".golden";
}

inline bool golden_vec_close(grim::Vec3 a, grim::Vec3 b, float tol) {
    return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol && std::fabs(a.z - b.z) <= tol;
}

// Compares `actual` with its committed golden file (or rewrites the file
// with --update-goldens).
inline void check_golden(const GoldenRecord& actual) {
    const std::string path = golden_path(actual.name);
    if (grim_test::g_update_goldens) {
        std::ofstream out(path, std::ios::binary);
        REQUIRE_MESSAGE(static_cast<bool>(out), "cannot write " << path);
        out << golden_to_text(actual);
        MESSAGE("golden updated: " << path);
        return;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        FAIL_CHECK("missing golden " << path << " (run grim_tests_pmove --update-goldens with a design sign-off)");
        return;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    GoldenRecord expect;
    std::string error;
    if (!golden_parse(ss.str(), &expect, &error)) {
        FAIL_CHECK("corrupt golden " << path << ": " << error);
        return;
    }
    CHECK_MESSAGE(expect.ticks == actual.ticks, actual.name << ": tick count");
    REQUIRE_MESSAGE(expect.samples.size() == actual.samples.size(), actual.name << ": sample count");
    int bad = 0;
    for (size_t i = 0; i < expect.samples.size(); ++i) {
        const GoldenSample& e = expect.samples[i];
        const GoldenSample& a = actual.samples[i];
        const bool same = e.tick == a.tick && golden_vec_close(e.origin, a.origin, kGoldenPosTolerance) &&
                          golden_vec_close(e.velocity, a.velocity, kGoldenVelTolerance);
        if (!same && bad++ < 5) {
            FAIL_CHECK(actual.name << " tick " << a.tick << ": origin (" << a.origin.x << ", " << a.origin.y << ", "
                                   << a.origin.z << ") expected (" << e.origin.x << ", " << e.origin.y << ", "
                                   << e.origin.z << "), velocity (" << a.velocity.x << ", " << a.velocity.y << ", "
                                   << a.velocity.z << ") expected (" << e.velocity.x << ", " << e.velocity.y << ", "
                                   << e.velocity.z << ")");
        }
    }
    CHECK_MESSAGE(bad == 0, actual.name << ": " << bad << " samples outside the 1/64 tolerance");
    CHECK_MESSAGE(golden_vec_close(expect.final_origin, actual.final_origin, kGoldenPosTolerance),
                  actual.name << ": final origin");
    CHECK_MESSAGE(golden_vec_close(expect.final_velocity, actual.final_velocity, kGoldenVelTolerance),
                  actual.name << ": final velocity");
    if (expect.state_hash != actual.state_hash) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%s: state hash 0x%016llx differs from golden 0x%016llx (informational)",
                      actual.name.c_str(), actual.state_hash, expect.state_hash);
        MESSAGE(buf);
    }
    if (expect.movevars_hash != actual.movevars_hash) MESSAGE(actual.name << ": MoveVars differ from the golden's");
    if (expect.final_flags != actual.final_flags) MESSAGE(actual.name << ": final flags differ (informational)");
    for (size_t i = 0; i < expect.samples.size(); ++i) {
        if (expect.samples[i].flags != actual.samples[i].flags) {
            MESSAGE(actual.name << " tick " << actual.samples[i].tick << ": flags 0x" << std::hex
                                << actual.samples[i].flags << " expected 0x" << expect.samples[i].flags << std::dec
                                << " (informational)");
            break;
        }
    }
}

}  // namespace pmtest
