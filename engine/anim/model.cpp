// .gmdl loading and validation (see model.h and engine/formats/gmdl.h).
#include "engine/anim/model.h"

#include <bit>
#include <cmath>
#include <cstring>

#include "engine/core/bitstream.h"
#include "engine/core/log.h"
#include "engine/fs/fs.h"

namespace grim {

static_assert(std::endian::native == std::endian::little, ".gmdl sections are read as little-endian structs");
static_assert(sizeof(gmdl::Header) == 160, "gmdl::Header layout");
static_assert(sizeof(gmdl::Mesh) == 80, "gmdl::Mesh layout");
static_assert(sizeof(gmdl::Lod) == 16, "gmdl::Lod layout");
static_assert(sizeof(gmdl::Bone) == 32 + 4 + 12 + 16 + 12 + 48, "gmdl::Bone layout");
static_assert(sizeof(gmdl::Anim) == 48, "gmdl::Anim layout");
static_assert(sizeof(gmdl::Hitbox) == 32, "gmdl::Hitbox layout");
static_assert(sizeof(gmdl::Attachment) == 32 + 4 + 12 + 16, "gmdl::Attachment layout");
static_assert(sizeof(gmdl::Event) == 40, "gmdl::Event layout");

namespace {

constexpr f32 kInv65535 = 1.0f / 65535.0f;
constexpr f32 kInv32767 = 1.0f / 32767.0f;

bool finite_all(const f32* v, usize n) {
    for (usize i = 0; i < n; ++i) {
        if (!std::isfinite(v[i])) return false;
    }
    return true;
}

// A fixed-size name field must hold a NUL terminator.
template <usize N>
bool name_terminated(const char (&name)[N]) {
    return std::memchr(name, 0, N) != nullptr;
}

// Length of a NUL-terminated string stored in a fixed field of `cap` bytes.
usize field_length(const char* field, usize cap) {
    usize n = 0;
    while (n < cap && field[n] != '\0') ++n;
    return n;
}

bool name_equals(const char* field, usize cap, std::string_view name) {
    const usize len = field_length(field, cap);
    return len == name.size() && std::memcmp(field, name.data(), len) == 0;
}

// Reads `count` records of T at absolute offset `ofs` into `out`.
template <typename T>
bool read_section(ByteReader& reader, u32 ofs, u32 count, Array<T>& out) {
    out.clear();
    if (count == 0) return true;
    if (!reader.seek(ofs)) return false;
    return reader.read_array(out, count, 0xFFFFFFFFull);
}

// Checks the header fields that do not depend on the sections: magic, version,
// flags, limits and the bounds and quantisation constants.
Status validate_header(const gmdl::Header& h) {
    if (h.magic != gmdl::kMagic) return make_error(ErrorCode::Corrupt, "gmdl: bad magic");
    if (h.version != gmdl::kVersion) {
        return make_error(ErrorCode::Unsupported, "gmdl: version %u (expected %u)", h.version, gmdl::kVersion);
    }
    if ((h.flags & ~static_cast<u32>(gmdl::kFlagSkinned)) != 0) {
        return make_error(ErrorCode::Corrupt, "gmdl: unknown header flags 0x%x", h.flags);
    }
    if (h.index_size != 2 && h.index_size != 4)
        return make_error(ErrorCode::Corrupt, "gmdl: index size %u", h.index_size);
    if (h.num_indices % 3 != 0)
        return make_error(ErrorCode::Corrupt, "gmdl: %u indices is not a triangle list", h.num_indices);
    if (h.num_bones > gmdl::kMaxBones) {
        return make_error(ErrorCode::Corrupt, "gmdl: %u bones (max %u)", h.num_bones, gmdl::kMaxBones);
    }
    const bool skinned = (h.flags & gmdl::kFlagSkinned) != 0;
    if (skinned && h.num_bones == 0) return make_error(ErrorCode::Corrupt, "gmdl: skinned model without bones");
    if (h.num_meshes > 0 && (h.num_lods == 0 || h.num_lods > gmdl::kMaxLods)) {
        return make_error(ErrorCode::Corrupt, "gmdl: %u LODs (1..%u)", h.num_lods, gmdl::kMaxLods);
    }
    if (h.num_lods > gmdl::kMaxLods) return make_error(ErrorCode::Corrupt, "gmdl: %u LODs", h.num_lods);
    if (!finite_all(h.bounds_min, 3) || !finite_all(h.bounds_max, 3) || !finite_all(h.pos_scale, 3) ||
        !finite_all(h.pos_offset, 3) || !finite_all(h.uv_scale, 2) || !finite_all(h.uv_offset, 2)) {
        return make_error(ErrorCode::Corrupt, "gmdl: non-finite bounds or quantisation constants");
    }
    for (int i = 0; i < 3; ++i) {
        if (h.bounds_min[i] > h.bounds_max[i]) return make_error(ErrorCode::Corrupt, "gmdl: inverted bounds");
    }
    return {};
}

}  // namespace

Vec3 decode_oct_normal(i16 x, i16 y) {
    const f32 fx = clamp(static_cast<f32>(x) * kInv32767, -1.0f, 1.0f);
    const f32 fy = clamp(static_cast<f32>(y) * kInv32767, -1.0f, 1.0f);
    Vec3 n(fx, fy, 1.0f - std::fabs(fx) - std::fabs(fy));
    if (n.z < 0.0f) {
        const f32 ox = n.x;
        n.x = (1.0f - std::fabs(n.y)) * (ox >= 0.0f ? 1.0f : -1.0f);
        n.y = (1.0f - std::fabs(ox)) * (n.y >= 0.0f ? 1.0f : -1.0f);
    }
    return normalize_or(n, Vec3(0.0f, 0.0f, 1.0f));
}

Quat decode_snorm16_quat(const i16 q[4]) {
    return normalize(Quat(static_cast<f32>(q[0]) * kInv32767, static_cast<f32>(q[1]) * kInv32767,
                          static_cast<f32>(q[2]) * kInv32767, static_cast<f32>(q[3]) * kInv32767));
}

// ---------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------

void Model::reset() { *this = Model(); }

Status Model::load(std::span<const u8> data, MemTag tag, u32 flags) {
    reset();
    Status st = parse(data, tag, flags);
    if (!st) {
        reset();
        return st;
    }
    loaded_ = true;
    return {};
}

Status Model::load_file(std::string_view path, MemTag tag, u32 flags) {
    reset();
    Result<Blob> blob = fs_read(path, MemTag::Temp);
    if (!blob) return blob.error();
    Status st = load(blob.value().span(), tag, flags);
    if (!st) {
        char prefix[128];
        const usize n = path.size() < sizeof(prefix) - 1 ? path.size() : sizeof(prefix) - 1;
        std::memcpy(prefix, path.data(), n);
        prefix[n] = '\0';
        return error_with_context(st.error(), prefix);
    }
    return {};
}

Status Model::parse(std::span<const u8> data, MemTag tag, u32 flags) {
    if (data.empty() || data.data() == nullptr) return make_error(ErrorCode::InvalidArgument, "gmdl: empty input");
    ByteReader reader(data.data(), data.size());
    gmdl::Header h{};
    if (!reader.read(&h)) return make_error(ErrorCode::Corrupt, "gmdl: truncated header (%zu bytes)", data.size());
    GRIM_TRY(validate_header(h));
    adopt_header(h, tag);

    const bool want_geometry = (flags & MODEL_LOAD_NO_GEOMETRY) == 0;
    if (want_geometry) {
        GRIM_TRY(read_geometry(reader));
    }
    GRIM_TRY(read_meshes(reader, want_geometry));
    GRIM_TRY(read_lods(reader));
    GRIM_TRY(read_skeleton(reader));
    GRIM_TRY(read_animations(reader));
    GRIM_TRY(read_hitboxes(reader));
    GRIM_TRY(read_attachments(reader));
    GRIM_TRY(read_events(reader));
    if (reader.has_error()) return make_error(ErrorCode::Corrupt, "gmdl: truncated");
    return {};
}

void Model::adopt_header(const gmdl::Header& h, MemTag tag) {
    header_ = h;
    quant_.pos_scale = Vec3(h.pos_scale[0], h.pos_scale[1], h.pos_scale[2]);
    quant_.pos_offset = Vec3(h.pos_offset[0], h.pos_offset[1], h.pos_offset[2]);
    quant_.uv_scale = Vec2(h.uv_scale[0], h.uv_scale[1]);
    quant_.uv_offset = Vec2(h.uv_offset[0], h.uv_offset[1]);
    bounds_ = Bounds(Vec3(h.bounds_min[0], h.bounds_min[1], h.bounds_min[2]),
                     Vec3(h.bounds_max[0], h.bounds_max[1], h.bounds_max[2]));

    vertices_ = Array<gmdl::Vertex>(tag);
    indices_ = Array<u8>(tag);
    meshes_ = Array<gmdl::Mesh>(tag);
    lods_ = Array<gmdl::Lod>(tag);
    bones_ = Array<gmdl::Bone>(tag);
    inverse_bind_ = Array<Mat4>(tag);
    bind_rotation_ = Array<Quat>(tag);
    anims_ = Array<gmdl::Anim>(tag);
    anim_data_ = Array<u8>(tag);
    hitboxes_ = Array<gmdl::Hitbox>(tag);
    attachments_ = Array<gmdl::Attachment>(tag);
    events_ = Array<gmdl::Event>(tag);
    event_ids_ = Array<StringId>(tag);
}

Status Model::read_geometry(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_vertices, h.num_vertices, vertices_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: vertex section out of range (%u vertices at %u)", h.num_vertices,
                          h.ofs_vertices);
    }
    const u64 index_bytes = static_cast<u64>(h.num_indices) * h.index_size;
    if (index_bytes > 0) {
        if (!reader.seek(h.ofs_indices) || !reader.read_array(indices_, index_bytes, 0xFFFFFFFFull)) {
            return make_error(ErrorCode::Corrupt, "gmdl: index section out of range");
        }
    }
    const u32 bone_limit = skinned() ? h.num_bones : 1;
    for (u32 i = 0; i < h.num_vertices; ++i) {
        const gmdl::Vertex& v = vertices_[i];
        if (v.bones[0] >= bone_limit || v.bones[1] >= bone_limit) {
            return make_error(ErrorCode::Corrupt, "gmdl: vertex %u references bone %u/%u (%u bones)", i, v.bones[0],
                              v.bones[1], h.num_bones);
        }
        if (static_cast<u32>(v.weights[0]) + v.weights[1] != 255u) {
            return make_error(ErrorCode::Corrupt, "gmdl: vertex %u weights do not sum to 255", i);
        }
    }
    has_geometry_ = true;
    return {};
}

Status Model::read_meshes(ByteReader& reader, bool want_geometry) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_meshes, h.num_meshes, meshes_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: mesh section out of range");
    }
    for (u32 m = 0; m < h.num_meshes; ++m) {
        const gmdl::Mesh& mesh = meshes_[m];
        if (!name_terminated(mesh.material)) return make_error(ErrorCode::Corrupt, "gmdl: mesh %u material name", m);
        if (mesh.num_indices % 3 != 0 || static_cast<u64>(mesh.first_index) + mesh.num_indices > h.num_indices ||
            static_cast<u64>(mesh.base_vertex) + mesh.num_vertices > h.num_vertices) {
            return make_error(ErrorCode::Corrupt, "gmdl: mesh %u range out of bounds", m);
        }
        if (want_geometry) {
            for (u32 i = 0; i < mesh.num_indices; ++i) {
                if (index(mesh.first_index + i) >= mesh.num_vertices) {
                    return make_error(ErrorCode::Corrupt, "gmdl: mesh %u index %u out of range", m, i);
                }
            }
        }
    }
    return {};
}

Status Model::read_lods(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_lods, h.num_lods, lods_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: LOD section out of range");
    }
    for (u32 l = 0; l < h.num_lods; ++l) {
        const gmdl::Lod& lod = lods_[l];
        if (static_cast<u64>(lod.first_mesh) + lod.num_meshes > h.num_meshes || !std::isfinite(lod.screen_height)) {
            return make_error(ErrorCode::Corrupt, "gmdl: LOD %u out of range", l);
        }
    }
    return {};
}

Status Model::read_skeleton(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_bones, h.num_bones, bones_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: bone section out of range");
    }
    inverse_bind_.resize(h.num_bones);
    bind_rotation_.resize(h.num_bones);
    for (u32 b = 0; b < h.num_bones; ++b) {
        const gmdl::Bone& bone = bones_[b];
        if (!name_terminated(bone.name)) return make_error(ErrorCode::Corrupt, "gmdl: bone %u name", b);
        if (bone.parent < -1 || bone.parent >= static_cast<i32>(b)) {
            return make_error(ErrorCode::Corrupt, "gmdl: bone %u has parent %d (parents must precede children)", b,
                              bone.parent);
        }
        if (!finite_all(bone.bind_translation, 3) || !finite_all(bone.bind_rotation, 4) ||
            !finite_all(bone.bind_scale, 3) || !finite_all(bone.inverse_bind, 12)) {
            return make_error(ErrorCode::Corrupt, "gmdl: bone %u has non-finite bind data", b);
        }
        const Quat r(bone.bind_rotation[0], bone.bind_rotation[1], bone.bind_rotation[2], bone.bind_rotation[3]);
        if (dot(r, r) < 1e-6f) return make_error(ErrorCode::Corrupt, "gmdl: bone %u has a zero bind rotation", b);
        bind_rotation_[b] = normalize(r);
        // Row-major 3x4 -> column-major Mat4.
        Mat4& ib = inverse_bind_[b];
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col) ib.at(row, col) = bone.inverse_bind[row * 4 + col];
        }
        ib.at(3, 0) = 0.0f;
        ib.at(3, 1) = 0.0f;
        ib.at(3, 2) = 0.0f;
        ib.at(3, 3) = 1.0f;
    }
    return {};
}

Status Model::read_animations(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_anims, h.num_anims, anims_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: animation section out of range");
    }
    if (h.anim_data_size > 0) {
        if (!reader.seek(h.ofs_anim_data) || !reader.read_array(anim_data_, h.anim_data_size, 0xFFFFFFFFull)) {
            return make_error(ErrorCode::Corrupt, "gmdl: animation data out of range");
        }
    }
    for (u32 a = 0; a < h.num_anims; ++a) {
        const gmdl::Anim& anim = anims_[a];
        if (!name_terminated(anim.name)) return make_error(ErrorCode::Corrupt, "gmdl: animation %u name", a);
        if (anim.num_frames == 0 || !std::isfinite(anim.fps) || anim.fps <= 0.0f || anim.fps > 1000.0f) {
            return make_error(ErrorCode::Corrupt, "gmdl: animation %u has %u frames at %g fps", a, anim.num_frames,
                              static_cast<double>(anim.fps));
        }
        if ((anim.flags & ~static_cast<u32>(gmdl::kAnimLoop)) != 0) {
            return make_error(ErrorCode::Corrupt, "gmdl: animation %u has unknown flags", a);
        }
        const u64 bytes = static_cast<u64>(anim.num_frames) * h.num_bones * sizeof(gmdl::AnimKey);
        if (anim.data_offset % 4 != 0 || static_cast<u64>(anim.data_offset) + bytes > h.anim_data_size) {
            return make_error(ErrorCode::Corrupt, "gmdl: animation %u data out of range", a);
        }
        // Translations must be finite (rotations are snorm16, always decodable).
        const u64 keys = static_cast<u64>(anim.num_frames) * h.num_bones;
        const u8* base = anim_data_.data() + anim.data_offset;
        for (u64 k = 0; k < keys; ++k) {
            gmdl::AnimKey key;
            std::memcpy(&key, base + k * sizeof(gmdl::AnimKey), sizeof(key));
            if (!finite_all(key.translation, 3)) {
                return make_error(ErrorCode::Corrupt, "gmdl: animation %u has a non-finite translation", a);
            }
        }
    }
    return {};
}

Status Model::read_hitboxes(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_hitboxes, h.num_hitboxes, hitboxes_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: hitbox section out of range");
    }
    for (u32 i = 0; i < h.num_hitboxes; ++i) {
        const gmdl::Hitbox& hb = hitboxes_[i];
        if (hb.bone >= h.num_bones && hb.bone != kModelOriginBone) {
            return make_error(ErrorCode::Corrupt, "gmdl: hitbox %u bone %u out of range", i, hb.bone);
        }
        if (hb.group > gmdl::kHitLeg) return make_error(ErrorCode::Corrupt, "gmdl: hitbox %u group %u", i, hb.group);
        if (!finite_all(hb.mins, 3) || !finite_all(hb.maxs, 3) || hb.mins[0] > hb.maxs[0] || hb.mins[1] > hb.maxs[1] ||
            hb.mins[2] > hb.maxs[2]) {
            return make_error(ErrorCode::Corrupt, "gmdl: hitbox %u has invalid extents", i);
        }
    }
    return {};
}

Status Model::read_attachments(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_attachments, h.num_attachments, attachments_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: attachment section out of range");
    }
    for (u32 i = 0; i < h.num_attachments; ++i) {
        const gmdl::Attachment& at = attachments_[i];
        if (!name_terminated(at.name)) return make_error(ErrorCode::Corrupt, "gmdl: attachment %u name", i);
        if (at.bone >= h.num_bones && at.bone != kModelOriginBone) {
            return make_error(ErrorCode::Corrupt, "gmdl: attachment %u bone %u out of range", i, at.bone);
        }
        if (!finite_all(at.translation, 3) || !finite_all(at.rotation, 4)) {
            return make_error(ErrorCode::Corrupt, "gmdl: attachment %u has non-finite data", i);
        }
    }
    return {};
}

Status Model::read_events(ByteReader& reader) {
    const gmdl::Header& h = header_;
    if (!read_section(reader, h.ofs_events, h.num_events, events_)) {
        return make_error(ErrorCode::Corrupt, "gmdl: event section out of range");
    }
    event_ids_.resize(h.num_events);
    for (u32 i = 0; i < h.num_events; ++i) {
        const gmdl::Event& ev = events_[i];
        if (!name_terminated(ev.name)) return make_error(ErrorCode::Corrupt, "gmdl: event %u name", i);
        if (ev.anim >= h.num_anims || ev.frame >= anims_[ev.anim].num_frames) {
            return make_error(ErrorCode::Corrupt, "gmdl: event %u references animation %u frame %u", i, ev.anim,
                              ev.frame);
        }
        event_ids_[i] = make_string_id(std::string_view(ev.name, field_length(ev.name, sizeof(ev.name))));
    }
    return {};
}

void Model::release_geometry() {
    vertices_.reset();
    indices_.reset();
    has_geometry_ = false;
}

usize Model::memory_bytes() const {
    return vertices_.capacity() * sizeof(gmdl::Vertex) + indices_.capacity() + meshes_.capacity() * sizeof(gmdl::Mesh) +
           lods_.capacity() * sizeof(gmdl::Lod) + bones_.capacity() * sizeof(gmdl::Bone) +
           inverse_bind_.capacity() * sizeof(Mat4) + bind_rotation_.capacity() * sizeof(Quat) +
           anims_.capacity() * sizeof(gmdl::Anim) + anim_data_.capacity() +
           hitboxes_.capacity() * sizeof(gmdl::Hitbox) + attachments_.capacity() * sizeof(gmdl::Attachment) +
           events_.capacity() * sizeof(gmdl::Event) + event_ids_.capacity() * sizeof(StringId);
}

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

u32 Model::index(u32 i) const {
    GRIM_ASSERT(static_cast<usize>(i) * header_.index_size < indices_.size());
    if (header_.index_size == 2) {
        u16 v;
        std::memcpy(&v, indices_.data() + static_cast<usize>(i) * 2, 2);
        return v;
    }
    u32 v;
    std::memcpy(&v, indices_.data() + static_cast<usize>(i) * 4, 4);
    return v;
}

std::span<const gmdl::Mesh> Model::lod_meshes(u32 lod) const {
    if (lod >= lods_.size()) return {};
    return std::span<const gmdl::Mesh>(meshes_.data() + lods_[lod].first_mesh, lods_[lod].num_meshes);
}

u32 Model::select_lod(f32 screen_fraction) const {
    u32 best = 0;
    for (u32 i = 1; i < lods_.size(); ++i) {
        if (screen_fraction < lods_[i].screen_height) best = i;
    }
    return best;
}

Vec3 Model::vertex_position(const gmdl::Vertex& v) const {
    return Vec3(static_cast<f32>(v.pos[0]) * kInv65535 * quant_.pos_scale.x + quant_.pos_offset.x,
                static_cast<f32>(v.pos[1]) * kInv65535 * quant_.pos_scale.y + quant_.pos_offset.y,
                static_cast<f32>(v.pos[2]) * kInv65535 * quant_.pos_scale.z + quant_.pos_offset.z);
}

Vec2 Model::vertex_uv(const gmdl::Vertex& v) const {
    return Vec2(static_cast<f32>(v.uv[0]) * kInv65535 * quant_.uv_scale.x + quant_.uv_offset.x,
                static_cast<f32>(v.uv[1]) * kInv65535 * quant_.uv_scale.y + quant_.uv_offset.y);
}

i32 Model::find_bone(std::string_view name) const {
    for (u32 i = 0; i < bones_.size(); ++i) {
        if (name_equals(bones_[i].name, sizeof(bones_[i].name), name)) return static_cast<i32>(i);
    }
    return -1;
}

Vec3 Model::bind_translation(u32 i) const {
    const gmdl::Bone& b = bones_[i];
    return Vec3(b.bind_translation[0], b.bind_translation[1], b.bind_translation[2]);
}

Vec3 Model::bind_scale(u32 i) const {
    const gmdl::Bone& b = bones_[i];
    return Vec3(b.bind_scale[0], b.bind_scale[1], b.bind_scale[2]);
}

i32 Model::find_anim(std::string_view name) const {
    for (u32 i = 0; i < anims_.size(); ++i) {
        if (name_equals(anims_[i].name, sizeof(anims_[i].name), name)) return static_cast<i32>(i);
    }
    return -1;
}

f32 Model::anim_duration(u32 i) const {
    const gmdl::Anim& a = anims_[i];
    return a.num_frames > 1 ? static_cast<f32>(a.num_frames - 1) / a.fps : 0.0f;
}

const gmdl::AnimKey* Model::anim_frame(u32 anim, u32 frame) const {
    const gmdl::Anim& a = anims_[anim];
    GRIM_ASSERT(frame < a.num_frames);
    const usize offset = a.data_offset + static_cast<usize>(frame) * bones_.size() * sizeof(gmdl::AnimKey);
    return reinterpret_cast<const gmdl::AnimKey*>(anim_data_.data() + offset);
}

i32 Model::find_attachment(std::string_view name) const {
    for (u32 i = 0; i < attachments_.size(); ++i) {
        if (name_equals(attachments_[i].name, sizeof(attachments_[i].name), name)) return static_cast<i32>(i);
    }
    return -1;
}

}  // namespace grim
