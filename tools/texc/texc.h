// texc: PNG / TGA -> .gtex (PROJECT_PLAN §6.5, §15.2, §16).
//
//   texc <in.png|in.tga> -o <out.gtex> [options]
//   texc --cubemap <ft> <bk> <lf> <rt> <up> <dn> -o <out.gtex> [options]
//   texc --info <file.gtex>
//
// Options
//   --format auto|bc1|bc3|bc4|rgba8|r8   (auto: BC1 opaque, BC3 with alpha or
//                                       alpha-test, BC4 for grayscale detail_*)
//   --max-size N        clamp the larger side (halving, keeps aspect; default 2048)
//   --palette N         quantise colour to N entries before compression
//                       (default 256, 0 disables) -- the period look
//   --dither            Floyd-Steinberg when mapping mip 0 to the palette
//   --no-mip-palette    do not map lower mips back to the palette
//   --no-mips           mip 0 only
//   --alpha-test        cut-out alpha (also implied by a '{' name prefix):
//                       colour bleeding, alpha-weighted mips, coverage-preserving
//                       alpha in every mip, BC3 by default
//   --fullbright        set the fullbright flag (material ignores lightmaps)
//   --linear / --srgb   treat colour as linear data (no gamma in filtering) or as
//                       sRGB; default: linear for detail_*, *_mp, *_n, *_mask
//   --level N           BC encoder quality 0..18 (rgbcx; default 16)
//   -q, --quiet
//
// Cube maps: the six inputs are the sky faces in the order ft (+X engine
// forward), bk (-X), lf (+Y left), rt (-Y), up (+Z), dn (-Z) with the image
// orientation of tools/content_gen/README.md. texc rotates/flips them so the
// stored faces (+X, -X, +Y, -Y, +Z, -Z) can be sampled with the ENGINE-space
// direction vector directly under the GL/D3D cube map rules. The math is in
// docs/design/content-tools.md.
//
// The library throws texc::Error on bad input; run() maps that to exit code 1.
#pragma once

#include <array>
#include <cstdint>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/formats/gtex.h"

namespace texc {

constexpr int kExitOk = 0;
constexpr int kExitError = 1;
constexpr int kExitUsage = 2;

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Row-major element index y * width + x, computed in size_t (x, y, width >= 0).
inline size_t pixel_index(int x, int y, int width) {
    return static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
}

// 8-bit RGBA image, rows top to bottom.
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
    int source_channels = 4;   // channels in the source file (1 = grayscale)

    uint8_t* px(int x, int y) { return rgba.data() + pixel_index(x, y, width) * 4; }
    const uint8_t* px(int x, int y) const { return rgba.data() + pixel_index(x, y, width) * 4; }
};

// Float RGBA image (linear-light colour when built from sRGB data).
struct ImageF {
    int width = 0;
    int height = 0;
    std::vector<float> rgba;
    float* px(int x, int y) { return rgba.data() + pixel_index(x, y, width) * 4; }
    const float* px(int x, int y) const { return rgba.data() + pixel_index(x, y, width) * 4; }
};

enum class Format { Auto, BC1, BC3, BC4, RGBA8, R8 };

struct Options {
    Format format = Format::Auto;
    int max_size = 2048;
    int palette = -1;              // -1 = default (256 for colour textures), 0 = no quantisation
    bool dither = false;
    bool mip_palette = true;
    bool mips = true;
    bool alpha_test = false;       // forced on by --alpha-test or a '{' prefix
    bool fullbright = false;
    int linear = -1;               // -1 auto from the name, 0 sRGB, 1 linear data
    int bc_level = 16;
};

// Compiled texture: data[face][mip] holds the encoded bytes.
struct Texture {
    grim::gtex::Header header{};
    std::vector<std::vector<std::vector<uint8_t>>> data;
    Format format = Format::BC1;
    int palette_colors = 0;        // colours actually used (0 when not quantised)
    std::vector<std::string> warnings;
};

// -- Images ---------------------------------------------------------------------
Image load_image(const std::string& path);                  // PNG/TGA/... via stb_image
float srgb_to_linear(uint8_t v);
uint8_t linear_to_srgb(float v);
ImageF to_float(const Image& img, bool srgb);
Image to_8bit(const ImageF& img, bool srgb);
bool is_grayscale(const Image& img);
bool has_alpha(const Image& img);
// Area-weighted resample to w x h (any ratio). With alpha_weighted the colour
// is averaged weighted by alpha (cut-out textures).
ImageF resize_area(const ImageF& img, int w, int h, bool alpha_weighted);
// 2x2 box reduction (a side of 1 stays 1).
ImageF downsample(const ImageF& img, bool alpha_weighted);
// Fraction of texels with alpha >= threshold (alpha in [0, 1]).
double alpha_coverage(const ImageF& img, float threshold);
double alpha_coverage(const Image& img, float threshold);
// Scales alpha so that alpha_coverage(img, threshold) matches `target`.
void preserve_alpha_coverage(ImageF& img, float threshold, double target);
// Fills the colour of texels with alpha < 0.5 from their opaque neighbours.
void bleed_colors(Image& img);
// Largest power of two <= v (v >= 1).
int floor_pow2(int v);
int mip_count_for(int w, int h);

// -- Palette ----------------------------------------------------------------------
struct Palette {
    std::vector<std::array<float, 3>> linear;   // linear RGB
    std::vector<std::array<uint8_t, 3>> srgb;   // the colours written to texels
};
// Median cut in linear RGB + k-means refinement over the opaque texels of
// every image. When the images already use <= max_colors colours the palette
// is exactly those colours.
Palette build_palette(const std::vector<const Image*>& images, int max_colors);
// Maps every texel's RGB to its nearest palette entry (alpha untouched).
void apply_palette(Image& img, const Palette& pal, bool dither);
size_t count_colors(const Image& img);   // distinct RGB triples

// -- Cube maps -------------------------------------------------------------------
// Reorients the six sky faces (ft, bk, lf, rt, up, dn) into gtex face order
// (+X, -X, +Y, -Y, +Z, -Z) for direct sampling with engine-space directions.
// Faces must be square and the same size.
std::array<Image, 6> assemble_cubemap(const std::array<Image, 6>& sky_faces);

// -- Encoding -----------------------------------------------------------------------
size_t mip_bytes(Format f, int w, int h);
std::vector<uint8_t> encode_level(const Image& img, Format f, int bc_level);
// Reference decoders (BC1/BC3/BC4) for tests and --info.
Image decode_level(const uint8_t* data, size_t size, Format f, int w, int h);
const char* format_name(Format f);
Format gtex_to_format(uint8_t gtex_format);

// Full pipeline. `faces` holds 1 image or 6 already-assembled cube faces;
// `name` (file stem) drives the prefix rules ('{', detail_, *_mp ...).
Texture build_texture(const std::vector<Image>& faces, const std::string& name, const Options& options);
std::vector<uint8_t> serialize_gtex(const Texture& tex);

int run(int argc, const char* const* argv, std::ostream& out, std::ostream& err);

}  // namespace texc
