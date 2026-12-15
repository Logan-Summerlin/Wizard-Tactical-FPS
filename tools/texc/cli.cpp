// texc command line (see texc.h).
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>

#include "stb_image_write.h"
#include "tools/texc/texc.h"

namespace texc {

namespace {

const char* const kUsage =
    "usage: texc <in.png|in.tga> -o <out.gtex> [options]\n"
    "       texc --cubemap <ft> <bk> <lf> <rt> <up> <dn> -o <out.gtex> [options]\n"
    "       texc --info <file.gtex> [--png <preview.png>]\n"
    "options: --format auto|bc1|bc3|bc4|rgba8|r8  --max-size N  --palette N  --dither\n"
    "         --no-mip-palette  --no-mips  --alpha-test  --fullbright  --linear  --srgb\n"
    "         --level 0..18  -q|--quiet\n";

namespace fsys = std::filesystem;

void write_file_atomic(const std::string& path, const std::vector<uint8_t>& bytes) {
    const fsys::path out(path);
    std::error_code ec;
    if (out.has_parent_path()) fsys::create_directories(out.parent_path(), ec);
    const fsys::path tmp(path + ".tmp");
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

bool parse_int(const std::string& s, int* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (*end != '\0' || v < -1000000 || v > 1000000) return false;
    *out = static_cast<int>(v);
    return true;
}

bool parse_format(const std::string& s, Format* out) {
    static const struct {
        const char* name;
        Format f;
    } kFormats[] = {{"auto", Format::Auto}, {"bc1", Format::BC1},     {"bc3", Format::BC3},
                    {"bc4", Format::BC4},   {"rgba8", Format::RGBA8}, {"r8", Format::R8}};
    for (const auto& e : kFormats) {
        if (s == e.name) {
            *out = e.f;
            return true;
        }
    }
    return false;
}

// Reads and checks a .gtex file; prints its header and optionally writes a
// PNG preview of mip 0 (cube faces side by side).
void info(const std::string& path, const std::string& png, std::ostream& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw Error(path + ": cannot open");
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    grim::gtex::Header h{};
    if (bytes.size() < sizeof(h)) throw Error(path + ": truncated header");
    std::memcpy(&h, bytes.data(), sizeof(h));
    if (h.magic != grim::gtex::kMagic || h.version != grim::gtex::kVersion) throw Error(path + ": not a .gtex v1 file");
    const Format fmt = gtex_to_format(h.format);
    if (fmt == Format::Auto) throw Error(path + ": unknown format");
    if (h.width == 0 || h.height == 0 || h.mip_count == 0 || h.mip_count > mip_count_for(h.width, h.height) ||
        (h.face_count != 1 && h.face_count != 6)) {
        throw Error(path + ": bad header");
    }
    out << path << ": " << h.width << "x" << h.height << " " << format_name(fmt) << ", " << int(h.mip_count)
        << " mips, " << int(h.face_count) << " face(s), source " << h.source_width << "x" << h.source_height
        << ", flags";
    static const char* const kFlagNames[] = {"alpha_test", "cubemap", "fullbright", "srgb", "no_mips", "palettized"};
    for (int i = 0; i < 6; ++i) {
        if (h.flags & (1u << i)) out << " " << kFlagNames[i];
    }
    out << ", " << bytes.size() << " bytes\n";
    size_t pos = sizeof(h);
    std::vector<Image> mip0;
    for (int face = 0; face < h.face_count; ++face) {
        for (int mip = 0; mip < h.mip_count; ++mip) {
            const int mw = std::max(1, h.width >> mip), mh = std::max(1, h.height >> mip);
            uint32_t size = 0;
            if (pos + 4 > bytes.size()) throw Error(path + ": truncated");
            std::memcpy(&size, bytes.data() + pos, 4);
            pos += 4;
            if (size != mip_bytes(fmt, mw, mh) || pos + size > bytes.size()) throw Error(path + ": bad mip size");
            if (mip == 0) mip0.push_back(decode_level(bytes.data() + pos, size, fmt, mw, mh));
            pos += size;
        }
    }
    if (pos != bytes.size()) throw Error(path + ": trailing bytes");
    if (!png.empty()) {
        const int w = h.width, hh = h.height;
        const size_t uw = static_cast<size_t>(w);
        std::vector<uint8_t> sheet(uw * mip0.size() * static_cast<size_t>(hh) * 4);
        for (size_t face = 0; face < mip0.size(); ++face) {
            for (int y = 0; y < hh; ++y) {
                std::memcpy(&sheet[(static_cast<size_t>(y) * uw * mip0.size() + face * uw) * 4], mip0[face].px(0, y),
                            uw * 4);
            }
        }
        if (!stbi_write_png(png.c_str(), w * static_cast<int>(mip0.size()), hh, 4, sheet.data(),
                            w * static_cast<int>(mip0.size()) * 4)) {
            throw Error(png + ": cannot write");
        }
        out << "wrote " << png << "\n";
    }
}

}  // namespace

int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err) {
    Options opt;
    std::vector<std::string> inputs;
    std::string output, info_path, png;
    bool cubemap = false, quiet = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&](std::string* v) {
            if (i + 1 >= argc) {
                err << "texc: " << a << " needs a value\n" << kUsage;
                return false;
            }
            *v = argv[++i];
            return true;
        };
        std::string v;
        if (a == "-o" || a == "--output") {
            if (!value(&output)) return kExitUsage;
        } else if (a == "--cubemap") {
            cubemap = true;
        } else if (a == "--info") {
            if (!value(&info_path)) return kExitUsage;
        } else if (a == "--png") {
            if (!value(&png)) return kExitUsage;
        } else if (a == "--format") {
            if (!value(&v)) return kExitUsage;
            if (!parse_format(v, &opt.format)) {
                err << "texc: unknown format '" << v << "'\n";
                return kExitUsage;
            }
        } else if (a == "--max-size" || a == "--palette" || a == "--level") {
            int n = 0;
            if (!value(&v)) return kExitUsage;
            if (!parse_int(v, &n) || n < 0) {
                err << "texc: " << a << " expects a non-negative integer\n";
                return kExitUsage;
            }
            if (a == "--max-size") {
                if (n < 1) {
                    err << "texc: --max-size must be >= 1\n";
                    return kExitUsage;
                }
                opt.max_size = n;
            } else if (a == "--palette") {
                opt.palette = n;
            } else {
                opt.bc_level = n;
            }
        } else if (a == "--no-mips") {
            opt.mips = false;
        } else if (a == "--dither") {
            opt.dither = true;
        } else if (a == "--no-mip-palette") {
            opt.mip_palette = false;
        } else if (a == "--alpha-test") {
            opt.alpha_test = true;
        } else if (a == "--fullbright") {
            opt.fullbright = true;
        } else if (a == "--linear") {
            opt.linear = 1;
        } else if (a == "--srgb") {
            opt.linear = 0;
        } else if (a == "-q" || a == "--quiet") {
            quiet = true;
        } else if (a == "-h" || a == "--help") {
            out << kUsage;
            return kExitOk;
        } else if (a.size() > 1 && a[0] == '-') {
            err << "texc: unknown option '" << a << "'\n" << kUsage;
            return kExitUsage;
        } else {
            inputs.push_back(a);
        }
    }
    try {
        if (!info_path.empty()) {
            info(info_path, png, out);
            return kExitOk;
        }
        if (output.empty() || inputs.size() != (cubemap ? 6u : 1u)) {
            err << (cubemap ? "texc: --cubemap needs six inputs and -o\n" : "texc: need one input and -o\n") << kUsage;
            return kExitUsage;
        }
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<Image> faces;
        std::string name;
        if (cubemap) {
            std::array<Image, 6> sky;
            for (size_t f = 0; f < 6; ++f) sky[f] = load_image(inputs[f]);
            const std::array<Image, 6> cube = assemble_cubemap(sky);
            faces.assign(cube.begin(), cube.end());
            name = fsys::path(output).stem().string();
        } else {
            faces.push_back(load_image(inputs[0]));
            name = fsys::path(inputs[0]).stem().string();
        }
        const Texture tex = build_texture(faces, name, opt);
        const std::vector<uint8_t> bytes = serialize_gtex(tex);
        write_file_atomic(output, bytes);
        for (const std::string& w : tex.warnings)
            err << "texc: warning: " << (cubemap ? output : inputs[0]) << ": " << w << "\n";
        if (!quiet) {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            out << "texc: " << output << ": " << tex.header.width << "x" << tex.header.height << " "
                << format_name(tex.format) << ", " << int(tex.header.mip_count) << " mips" << (cubemap ? ", cube" : "");
            if (tex.palette_colors > 0) out << ", " << tex.palette_colors << " colours";
            out << ", " << bytes.size() << " bytes, " << static_cast<int>(ms) << " ms\n";
        }
        return kExitOk;
    } catch (const std::exception& e) {
        err << "texc: error: " << e.what() << "\n";
        return kExitError;
    }
}

}  // namespace texc
