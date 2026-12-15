// modelc command line and reports (see modelc.h).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <sstream>

#include "engine/anim/model.h"
#include "engine/core/log.h"
#include "tools/modelc/modelc.h"

namespace modelc {

namespace {

const char* const kUsage =
    "usage: modelc <file.gqc> -o <out.gmdl> [--content <content_root>] [--quiet]\n"
    "       modelc --dump <file.gmdl>\n";

void write_file_atomic(const std::string& path, const std::vector<uint8_t>& bytes) {
    namespace fsys = std::filesystem;
    const fsys::path out(path);
    std::error_code ec;
    if (out.has_parent_path()) fsys::create_directories(out.parent_path(), ec);
    const fsys::path tmp = fsys::path(path + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) throw Error(path + ": cannot open for writing");
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!f) throw Error(path + ": write failed");
    }
    fsys::rename(tmp, out, ec);
    if (ec) {
        fsys::remove(tmp, ec);
        throw Error(path + ": cannot rename the temporary file");
    }
}

std::vector<uint8_t> read_binary(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw Error(path + ": cannot open");
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void dump_model(const std::string& path, std::ostream& out) {
    const std::vector<uint8_t> bytes = read_binary(path);
    grim::Model m;
    if (grim::Status st = m.load(std::span<const uint8_t>(bytes.data(), bytes.size()), grim::MemTag::Tools); !st) {
        throw Error(path + ": " + st.error().message);
    }
    const grim::gmdl::Header& h = m.header();
    out << path << ": " << bytes.size() << " bytes, " << (m.skinned() ? "skinned" : "rigid") << ", " << h.num_vertices
        << " vertices, " << h.num_indices / 3 << " triangles, " << h.index_size * 8 << "-bit indices\n";
    out << std::fixed << std::setprecision(2);
    out << "  bounds (" << h.bounds_min[0] << ", " << h.bounds_min[1] << ", " << h.bounds_min[2] << ") - ("
        << h.bounds_max[0] << ", " << h.bounds_max[1] << ", " << h.bounds_max[2] << ")\n";
    for (uint32_t l = 0; l < m.lod_count(); ++l) {
        out << "  lod " << l << " (screen height " << m.lod(l).screen_height << "):";
        for (const grim::gmdl::Mesh& mesh : m.lod_meshes(l)) {
            out << " [" << mesh.material << ": " << mesh.num_vertices << " v, " << mesh.num_indices / 3 << " t]";
        }
        out << "\n";
    }
    for (uint32_t b = 0; b < m.bone_count(); ++b) {
        const grim::gmdl::Bone& bone = m.bone(b);
        out << "  bone " << std::setw(2) << b << " " << std::left << std::setw(14) << bone.name << std::right
            << " parent " << std::setw(2) << bone.parent << "  t (" << bone.bind_translation[0] << ", "
            << bone.bind_translation[1] << ", " << bone.bind_translation[2] << ")\n";
    }
    for (uint32_t a = 0; a < m.anim_count(); ++a) {
        out << "  anim " << m.anim_name(a) << ": " << m.anim(a).num_frames << " frames @ " << m.anim(a).fps << " fps, "
            << m.anim_duration(a) << " s" << (m.anim_loops(a) ? ", loop" : "") << "\n";
    }
    for (uint32_t i = 0; i < m.hitbox_count(); ++i) {
        const grim::gmdl::Hitbox& hb = m.hitbox(i);
        out << "  hitbox " << i << " bone "
            << (hb.bone == grim::kModelOriginBone ? std::string("<origin>") : std::string(m.bone_name(hb.bone)))
            << " group " << hb.group << " (" << hb.mins[0] << ", " << hb.mins[1] << ", " << hb.mins[2] << ") - ("
            << hb.maxs[0] << ", " << hb.maxs[1] << ", " << hb.maxs[2] << ")\n";
    }
    for (uint32_t i = 0; i < m.attachment_count(); ++i) {
        const grim::gmdl::Attachment& at = m.attachment(i);
        out << "  attachment " << at.name << " bone "
            << (at.bone == grim::kModelOriginBone ? std::string("<origin>") : std::string(m.bone_name(at.bone))) << " ("
            << at.translation[0] << ", " << at.translation[1] << ", " << at.translation[2] << ")\n";
    }
    for (uint32_t i = 0; i < m.event_count(); ++i) {
        const grim::gmdl::Event& ev = m.event(i);
        out << "  event " << ev.name << " on " << m.anim_name(ev.anim) << " frame " << ev.frame << "\n";
    }
}

}  // namespace

void print_report(const CompileReport& r, std::ostream& out) {
    out << "model " << r.model_name << " (" << r.gltf_path << ")\n";
    for (size_t l = 0; l < r.lods.size(); ++l) {
        out << "  lod " << l << ": " << r.lods[l].vertices << " verts, " << r.lods[l].triangles << " tris, "
            << r.lods[l].meshes << " mesh" << (r.lods[l].meshes == 1 ? "" : "es");
        if (l > 0) out << ", below " << r.lods[l].screen_height << " of the screen";
        out << "\n";
    }
    out << "  " << r.vertices << " vertices, " << r.indices / 3 << " triangles, " << r.index_size * 8
        << "-bit indices, max position quantisation error " << std::setprecision(3) << r.max_position_error
        << " units\n";
    out << "  bones " << r.bones << ", anims " << r.anims.size() << ", hitboxes " << r.hitboxes << ", attachments "
        << r.attachments << ", events " << r.events << "\n";
    for (const AnimReport& a : r.anims) {
        out << "    anim " << a.name << ": " << a.frames << " frames, " << std::setprecision(4) << a.duration << " s"
            << (a.loop ? ", loop" : "");
        if (a.duration - a.source_duration > 1e-6) out << " (source " << a.source_duration << " s, last frame held)";
        out << "\n";
    }
    out << std::setprecision(4) << "  bounds (" << r.bounds_min[0] << ", " << r.bounds_min[1] << ", " << r.bounds_min[2]
        << ") - (" << r.bounds_max[0] << ", " << r.bounds_max[1] << ", " << r.bounds_max[2] << "), bind pose ("
        << r.bind_bounds_min[0] << ", " << r.bind_bounds_min[1] << ", " << r.bind_bounds_min[2] << ") - ("
        << r.bind_bounds_max[0] << ", " << r.bind_bounds_max[1] << ", " << r.bind_bounds_max[2] << ")\n";
    out << "  " << r.file_bytes << " bytes\n";
}

int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err) {
    std::string input, output, content, dump;
    bool quiet = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](const char* opt) -> std::string {
            if (i + 1 >= argc) {
                err << "modelc: " << opt << " needs a value\n" << kUsage;
                return std::string("\x01");
            }
            return argv[++i];
        };
        if (a == "-o" || a == "--output") {
            output = next("-o");
            if (output == "\x01") return kExitUsage;
        } else if (a == "--content") {
            content = next("--content");
            if (content == "\x01") return kExitUsage;
        } else if (a == "--dump") {
            dump = next("--dump");
            if (dump == "\x01") return kExitUsage;
        } else if (a == "-q" || a == "--quiet") {
            quiet = true;
        } else if (a == "-h" || a == "--help") {
            out << kUsage;
            return kExitOk;
        } else if (!a.empty() && a[0] == '-') {
            err << "modelc: unknown option '" << a << "'\n" << kUsage;
            return kExitUsage;
        } else if (input.empty()) {
            input = a;
        } else {
            err << "modelc: unexpected argument '" << a << "'\n" << kUsage;
            return kExitUsage;
        }
    }
    try {
        if (!dump.empty()) {
            dump_model(dump, out);
            return kExitOk;
        }
        if (input.empty() || output.empty()) {
            err << kUsage;
            return kExitUsage;
        }
        CompileOptions options;
        options.gqc_path = input;
        options.content_root = content;
        CompileReport report;
        const std::vector<uint8_t> bytes = compile_model(options, &report);
        write_file_atomic(output, bytes);
        for (const std::string& w : report.warnings) err << "modelc: warning: " << w << "\n";
        if (!quiet) {
            out << "modelc: " << input << " -> " << output << "\n";
            print_report(report, out);
        }
        return kExitOk;
    } catch (const std::exception& e) {
        err << "modelc: error: " << e.what() << "\n";
        return kExitError;
    }
}

}  // namespace modelc
