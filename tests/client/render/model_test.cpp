// Model renderer helpers on the CPU (engine/render/model.h, scene.h): LOD selection, dynamic light picking, the
// first-person viewmodel mapping, light-grid sampling at models, and the quality cvars and presets.
#include "engine/render/model.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <tuple>
#include <vector>

#include "engine/anim/model.h"
#include "engine/bsp/bsp_map.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/core/cvar.h"
#include "engine/render/lights.h"
#include "engine/render/presets.h"
#include "engine/render/scene.h"
#include "engine/render/view.h"
#include "unit/core/core_test_util.h"

using namespace grim;
using doctest::Approx;

namespace {

bool near(Vec3 a, Vec3 b, f32 eps = 1e-3f) { return length(a - b) <= eps; }

template <typename T>
u32 append(std::vector<u8>& out, const std::vector<T>& items) {
    out.resize((out.size() + 15) / 16 * 16);
    const u32 offset = static_cast<u32>(out.size());
    const u8* p = reinterpret_cast<const u8*>(items.data());
    out.insert(out.end(), p, p + items.size() * sizeof(T));
    return offset;
}

// One triangle with three LODs, switching at 30% and 10% of the screen height.
const Model& lod_model() {
    static Model m;
    if (m.loaded()) return m;
    gmdl::Header h{};
    h.magic = gmdl::kMagic;
    h.version = gmdl::kVersion;
    std::fill(h.pos_scale, h.pos_scale + 3, 64.0f);
    std::fill(h.bounds_max, h.bounds_max + 3, 64.0f);
    h.uv_scale[0] = h.uv_scale[1] = 1.0f;
    std::vector<gmdl::Vertex> vertices(3);
    for (gmdl::Vertex& v : vertices) v.weights[0] = 255;
    std::vector<gmdl::Mesh> meshes(3);
    for (gmdl::Mesh& mesh : meshes) {
        mesh.num_indices = 3;
        mesh.num_vertices = 3;
        std::strncpy(mesh.material, "models/test", sizeof(mesh.material) - 1);
    }
    h.num_vertices = h.num_indices = h.num_meshes = h.num_lods = 3;
    h.index_size = 2;
    std::vector<u8> file(sizeof(h));
    h.ofs_vertices = append(file, vertices);
    h.ofs_indices = append(file, std::vector<u16>{0, 1, 2, 0});
    h.ofs_meshes = append(file, meshes);
    h.ofs_lods = append(file, std::vector<gmdl::Lod>{{0, 1, 0.0f, 0}, {1, 1, 0.3f, 0}, {2, 1, 0.1f, 0}});
    file.resize((file.size() + 15) / 16 * 16);
    h.ofs_bones = h.ofs_anims = h.ofs_anim_data = h.ofs_hitboxes = h.ofs_attachments = h.ofs_events =
        static_cast<u32>(file.size());
    std::memcpy(file.data(), &h, sizeof(h));
    const Status st = m.load(std::span<const u8>(file.data(), file.size()));
    REQUIRE_MESSAGE(st.ok(), (st.ok() ? "" : st.error().message));
    return m;
}

DynamicLight light(Vec3 origin, f32 radius, f32 brightness = 1.0f, u32 flags = kDLightNone) {
    DynamicLight l;
    l.origin = origin;
    l.radius = radius;
    l.color = Vec3(brightness, brightness, brightness);
    l.flags = flags;
    return l;
}

// Sets a scene cvar for one check and restores its automatic value.
template <typename Fn>
auto with_cvar(const char* name, const char* value, Fn read, const char* automatic = "-1") {
    REQUIRE(cvar_set(name, value, CvarSource::Code));
    const auto result = read();
    cvar_set(name, automatic, CvarSource::Code);
    return result;
}

}  // namespace

TEST_CASE("models: screen fraction and LOD selection") {
    // 64 units tall, 64 units away, 90 degree vertical FOV: half the screen.
    CHECK(model_screen_fraction(64.0f, 64.0f, 1.0f) == Approx(0.5f));
    CHECK(model_screen_fraction(64.0f, 640.0f, 1.0f) == Approx(0.05f));
    CHECK(model_screen_fraction(0.0f, 64.0f, 1.0f) == 0.0f);
    CHECK(model_screen_fraction(64.0f, 0.5f, 1.0f) > 100.0f);  // inside the model

    const f32 nan = std::nanf("");
    struct Case {
        f32 fraction, bias, scale;  // the instance's bias; r_model_lod_scale multiplies the thresholds
        i32 steps;                  // r_model_lod_bias
        i32 lod;
    };
    for (const Case& c : {Case{0.5f, 0.0f, 1.0f, 0, 0}, Case{0.2f, 0.0f, 1.0f, 0, 1}, Case{0.05f, 0.0f, 1.0f, 0, 2},
                          Case{0.4f, 1.0f, 1.0f, 0, 1},    // +1 halves the fraction, -1 doubles it
                          Case{0.15f, -1.0f, 1.0f, 0, 0},  //
                          Case{0.15f, 1.0f, 1.0f, 0, 2},   //
                          Case{0.4f, 0.0f, 2.0f, 0, 1},    // doubled thresholds
                          Case{0.2f, 0.0f, 0.5f, 0, 0},    // halved thresholds
                          Case{0.9f, 0.0f, 1.0f, 1, 1},    // steps after the choice, clamped to the model's LODs
                          Case{0.2f, 0.0f, 1.0f, 1, 2},    //
                          Case{0.9f, 0.0f, 1.0f, 5, 2},    //
                          Case{0.01f, 0.0f, 1.0f, -5, 0},  //
                          Case{nan, 0.0f, 1.0f, 0, 2},     // garbage: the coarsest, or the setting's default
                          Case{0.5f, nan, 1.0f, 0, 0}, Case{0.4f, 0.0f, 0.0f, 0, 0}, Case{0.4f, 0.0f, nan, 0, 0}}) {
        CAPTURE(c.fraction);
        CAPTURE(c.bias);
        CAPTURE(c.scale);
        CAPTURE(c.steps);
        CHECK(model_select_lod(lod_model(), c.fraction, c.bias, c.scale, c.steps) == c.lod);
    }
}

TEST_CASE("models: the rim exponent widens the edge of far characters") {
    CHECK(model_rim_exponent(2.0f, 400.0f) == Approx(2.0f));
    CHECK(model_rim_exponent(4.0f, 800.0f) == Approx(2.0f));
    CHECK(model_rim_exponent(4.0f, 3200.0f) == Approx(1.0f));  // never under 1
    CHECK(model_rim_exponent(0.5f, 3200.0f) == Approx(0.5f));  // nor raised above a smaller exponent
    CHECK(model_rim_exponent(2.0f, std::nanf("")) == Approx(2.0f));
}

TEST_CASE("models: dynamic light picking") {
    using Picked = std::vector<u32>;
    const auto pick = [](const std::vector<DynamicLight>& lights, const Bounds& box, u32 max, bool viewmodel,
                         bool (*reaches)(Vec3, Vec3) = nullptr) {
        u32 out[kMaxModelDlights];
        const u32 n = model_pick_dlights(lights.data(), static_cast<u32>(lights.size()), box, max, viewmodel, Vec3(),
                                         out, reaches);
        return Picked(out, out + n);
    };
    const Bounds box(Vec3(-16.0f, -16.0f, 0.0f), Vec3(16.0f, 16.0f, 56.0f));
    const std::vector<DynamicLight> lights = {
        light(Vec3(100.0f, 0.0f, 28.0f), 200.0f),                       // 0: medium
        light(Vec3(20.0f, 0.0f, 28.0f), 200.0f),                        // 1: strongest
        light(Vec3(1000.0f, 0.0f, 28.0f), 200.0f),                      // 2: out of range
        light(Vec3(0.0f, 0.0f, 28.0f), 200.0f, 1.0f, kDLightNoModels),  // 3: skipped
        light(Vec3(150.0f, 0.0f, 28.0f), 200.0f),                       // 4: weak
        light(Vec3(20.0f, 0.0f, 28.0f), 200.0f, 0.0f),                  // 5: black
        light(Vec3(100.0f, 0.0f, 28.0f), 200.0f),                       // 6: tie with 0
    };
    CHECK(pick(lights, box, 8, false) == Picked{1, 0, 6, 4});  // ties keep the lower index first
    CHECK(pick(lights, box, 2, false) == Picked{1, 0});
    CHECK(pick(lights, box, 0, false).empty());
    CHECK(pick(lights, Bounds(), 4, false).empty());

    // The viewmodel takes only lights flagged for it, or whose radius reaches the eye (the origin).
    const Bounds vm_box(Vec3(5.0f, -5.0f, -10.0f), Vec3(30.0f, 5.0f, 0.0f));
    const std::vector<DynamicLight> vm_lights = {light(Vec3(200.0f, 0.0f, 0.0f), 190.0f),
                                                 light(Vec3(200.0f, 0.0f, 0.0f), 190.0f, 1.0f, kDLightViewmodel),
                                                 light(Vec3(100.0f, 0.0f, 0.0f), 300.0f)};
    CHECK(pick(vm_lights, vm_box, 8, true) == Picked{2, 1});
    CHECK(pick(vm_lights, vm_box, 8, false).size() == 3);

    // With a wall along x = 50 only the lights on the model's side (or that reach the eye) count. A light inside
    // something solid (it does not even reach its own position) is not tested.
    const auto wall = [](Vec3 from, Vec3 to) { return (from.x < 50.0f) == (to.x < 50.0f); };
    CHECK(pick(lights, box, 8, false, wall) == Picked{1});
    CHECK(pick(vm_lights, vm_box, 8, true, wall).empty());
    CHECK(pick(lights, box, 8, false, [](Vec3, Vec3) { return false; }).size() == 4);
}

TEST_CASE("models: entity transform and viewmodel points in the main view") {
    // Yaw 90: model +X (forward) faces world +Y; scale 2.
    const Mat4 t = model_transform(Vec3(100.0f, 50.0f, 0.0f), Angles(0.0f, 90.0f, 0.0f), 2.0f);
    CHECK(near(transform_point(t, Vec3(10.0f, 0.0f, 5.0f)), Vec3(100.0f, 70.0f, 10.0f)));

    RenderView view;
    view.origin = Vec3(32.0f, -16.0f, 64.0f);
    view.angles = Angles(10.0f, 30.0f, 0.0f);
    view.fov_x_deg = 106.26f;
    render_view_compute(&view, 1280, 720, false);
    // A staff tip lands on the same pixel at the same view depth as in the narrower viewmodel projection.
    const Vec3 tip = view.origin + view.forward * 24.0f + view.right * 8.0f - view.up * 6.0f;
    const Vec3 world = model_viewmodel_to_world(view, tip, 68.0f);
    const Vec3 a = transform_point_projective(render_viewmodel_projection(view, 68.0f) * view.view, tip);
    const Vec3 b = transform_point_projective(view.view_proj, world);
    CHECK(near(Vec3(a.x, a.y, 0.0f), Vec3(b.x, b.y, 0.0f), 1e-4f));
    CHECK(transform_point(view.view, world).z == Approx(transform_point(view.view, tip).z).epsilon(1e-4));
    const Vec3 centre = view.origin + view.forward * 50.0f;
    CHECK(near(model_viewmodel_to_world(view, centre, 68.0f), centre, 1e-2f));  // the view axis stays
    // The client maps the tip before the renderer completes the view: origin, angles and field of view are enough.
    RenderView early;
    early.origin = view.origin;
    early.angles = view.angles;
    early.fov_x_deg = view.fov_x_deg;
    CHECK(near(model_viewmodel_to_world(early, tip, 68.0f), world, 1e-3f));
    const Vec3 behind = view.origin - view.forward * 10.0f;
    CHECK(near(model_viewmodel_to_world(view, behind, 68.0f), behind));
}

TEST_CASE("scene: light samples come from the bound map's light grid") {
    const auto is_neutral = [](Vec3 p) {
        const LightSample s = render_scene_light_at(p);
        return near(s.ambient, kNeutralLightSample.ambient) && near(s.direction, kNeutralLightSample.direction);
    };
    render_scene_set_map(nullptr, nullptr);
    CHECK(is_neutral(Vec3(10.0f, 10.0f, 10.0f)));
    const Vec3 to(100.0f, 0.0f, 0.0f);
    CHECK((!render_scene_trace(Vec3(), to).hit && near(render_scene_trace(Vec3(), to).end_pos, to)));
    CHECK(render_scene_visible(Vec3(), to));

    // A map with only a 2 x 2 x 2 light grid: ambient 0.25 at x = 0 and 1.0 at x = 64, the light straight above.
    gbsp::LightGridHeader grid{};
    grid.cell_size[0] = grid.cell_size[1] = 64.0f;
    grid.cell_size[2] = 128.0f;
    grid.dims[0] = grid.dims[1] = grid.dims[2] = 2;
    gbsp::LightGridCell cells[8];
    for (u32 i = 0; i < 8; ++i) {
        const u8 ambient = (i & 1) ? 128 : 32;  // x fastest
        cells[i] = gbsp::LightGridCell{{ambient, ambient, ambient}, {64, 32, 16}, 0, 0};
    }
    gbsp::Model world{};
    world.head_node = -1;
    GbspWriter w;
    w.set_entities("{\n\"classname\" \"worldspawn\"\n}\n");
    w.set_models(Span<const gbsp::Model>(&world, 1));
    w.set_light_grid(grid, Span<const gbsp::LightGridCell>(cells, 8));
    Array<u8> file(MemTag::Temp);
    REQUIRE(w.write(file).ok());
    BspMap map;
    REQUIRE(map.load(file.span(), MemTag::Temp, "grid_test").ok());
    render_scene_set_map(&map, nullptr);
    CHECK(render_scene_map() == &map);
    const LightSample s = render_scene_light_at(Vec3());
    CHECK(near(s.ambient, Vec3(0.25f, 0.25f, 0.25f)));
    CHECK(near(s.directed, Vec3(0.5f, 0.25f, 0.125f)));
    CHECK(near(s.direction, Vec3(0.0f, 0.0f, 1.0f)));
    CHECK(render_scene_light_at(Vec3(32.0f, 10.0f, 60.0f)).ambient.x == Approx(0.625f));    // trilinear
    CHECK(render_scene_light_at(Vec3(500.0f, -500.0f, 900.0f)).ambient.z == Approx(1.0f));  // clamped to the border
    CHECK(is_neutral(Vec3(std::nanf(""), 0.0f, 0.0f)));
    render_scene_set_map(nullptr, nullptr);
    CHECK(is_neutral(Vec3()));
}

TEST_CASE("scene: quality settings from the cvars, automatic values from the preset") {
    CHECK(with_cvar("r_model_lighting", "0", render_scene_model_lighting) == ModelLighting::PerVertex);
    CHECK(with_cvar("r_model_lighting", "1", render_scene_model_lighting) == ModelLighting::PerPixel);
    CHECK(with_cvar("r_model_lighting", "2", render_scene_model_lighting) == ModelLighting::PerPixelSpecular);
    CHECK(with_cvar("r_shadows", "0", render_scene_shadow_mode) == ShadowMode::Blob);
    CHECK(with_cvar("r_shadows", "1", render_scene_shadow_mode) == ShadowMode::Planar);
    CHECK(with_cvar("r_drawshadows", "0", render_scene_shadow_mode, "1") == ShadowMode::Off);
    CHECK(with_cvar("r_particle_density", "0.25", render_scene_particle_density) == Approx(0.25f));
    CHECK(with_cvar("r_decal_time", "7", render_scene_decal_lifetime) == Approx(7.0f));
    CHECK(render_scene_model_dlights() <= kMaxModelDlights);

    // Every row of the table is a setting that exists.
    const grim_test::LogCapture log;
    // Classic and Low never draw LOD 0 and load half-size skies.
    for (const auto& [preset, lod_bias, sky_size] :
         {std::tuple(GraphicsPreset::Low, 1, 256), std::tuple(GraphicsPreset::Classic, 1, 256),
          std::tuple(GraphicsPreset::High, 0, 0), std::tuple(GraphicsPreset::Medium, 0, 0)}) {
        preset_apply(preset);
        CHECK(cvar_find("r_model_lod_bias")->i() == lod_bias);
        CHECK(cvar_find("r_sky_size")->i() == sky_size);
    }
    preset_apply(GraphicsPreset::Low);
    CHECK(cvar_find("r_max_texture_size")->i() == 256);
    CHECK(log.count_level(LogLevel::Error) == 0);
}
