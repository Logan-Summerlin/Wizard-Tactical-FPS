#include "tools/grimc/light_grid.h"

#include <algorithm>
#include <atomic>
#include <thread>

namespace grimc {

namespace {

constexpr double kPi = 3.14159265358979323846;

DVec3 parse_color(const std::string& text) {
    double c[3];
    if (!parse_doubles(text, c, 3)) return DVec3(1, 1, 1);
    // 0-255 or 0-1 accepted (ericw); normalise so the max component is 1.
    const double m = std::max(c[0], std::max(c[1], c[2]));
    if (m <= 0) return DVec3(0, 0, 0);
    return DVec3(c[0] / m, c[1] / m, c[2] / m);
}

DVec3 mangle_direction(double yaw_deg, double pitch_deg) {
    const double y = yaw_deg * kPi / 180.0, p = pitch_deg * kPi / 180.0;
    return normalize(DVec3(std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)));
}

double num(const MapEntity& e, const char* key, double fallback) {
    double v = 0;
    const std::string s = e.get(key);
    return (!s.empty() && parse_double(s, &v)) ? v : fallback;
}

// Parses up to `n` leading numbers of an entity value into out[] (entries
// that are missing or malformed keep their defaults).
void parse_prefix(const std::string& text, double* out, size_t n) {
    const std::vector<std::string_view> parts = split_ws(text);  // views into `text`
    for (size_t i = 0; i < parts.size() && i < n; ++i) parse_double(parts[i], &out[i]);
}

double luminance(DVec3 c) { return 0.299 * c.x + 0.587 * c.y + 0.114 * c.z; }

u8 to_byte(double v) {
    if (!(v > 0)) return 0;
    if (v >= 255) return 255;
    return static_cast<u8>(std::lround(v));
}

// 16 directions over the upper hemisphere (golden spiral), for the sky dome.
std::vector<DVec3> dome_directions() {
    std::vector<DVec3> dirs;
    const int n = 16;
    const double golden = kPi * (3.0 - std::sqrt(5.0));
    for (int i = 0; i < n; ++i) {
        const double z = 1.0 - (i + 0.5) / n;  // (0, 1]
        const double r = std::sqrt(std::max(0.0, 1.0 - z * z));
        const double a = golden * i;
        dirs.push_back(DVec3(r * std::cos(a), r * std::sin(a), z));
    }
    return dirs;
}

}  // namespace

double light_value_at(const GridLight& l, double dist) {
    const double d = std::max(dist, 1.0);
    const double scaled = d * l.wait / 128.0;
    switch (l.delay) {
        case 0:
            if (l.falloff > 0) return l.light * std::max(0.0, 1.0 - d / l.falloff);
            return std::max(0.0, l.light - d * l.wait);
        case 1: return l.light / std::max(scaled, 1e-3);
        case 2: return l.light / std::max(scaled * scaled, 1e-6);
        case 3: return l.light;
        case 5: return l.light / ((scaled + 1.0) * (scaled + 1.0));
        default: return 0.0;  // 4 (local minlight) and unknown: not a grid light
    }
}

void encode_grid_direction(DVec3 dir, u8* lat, u8* lon) {
    dir = normalize(dir);
    if (length(dir) < 0.5) dir = DVec3(0, 0, 1);
    const double z = std::clamp(dir.z, -1.0, 1.0);
    *lat = static_cast<u8>(std::lround(std::acos(z) / kPi * 255.0));
    *lon = static_cast<u8>(std::lround((std::atan2(dir.y, dir.x) + kPi) / (2 * kPi) * 255.0) & 255);
}

void collect_grid_lights(const MapFile& source, LightGridParams* params, int* skipped_styled) {
    *skipped_styled = 0;
    if (source.entities.empty()) return;
    const MapEntity& world = source.entities[0];
    const double minlight = num(world, "_minlight", 0.0);
    const DVec3 mincolor =
        world.get("_minlight_color").empty() ? DVec3(1, 1, 1) : parse_color(world.get("_minlight_color"));
    params->min_light = mincolor * (minlight * params->range_scale);

    for (const MapEntity& e : source.entities) {
        const std::string cls = e.classname();
        if (cls == "light" || cls == "light_spot") {
            const int style = static_cast<int>(num(e, "style", 0));
            if (style != 0 || !e.get("targetname").empty()) {
                ++*skipped_styled;
                continue;
            }
            double o[3];
            if (!parse_doubles(e.get("origin"), o, 3)) continue;
            GridLight l;
            l.origin = DVec3(o[0], o[1], o[2]);
            l.light = num(e, "light", 300.0);
            if (!e.get("_light").empty()) {  // some editors write _light "r g b i"
                double v[4];
                if (parse_doubles(e.get("_light"), v, 4)) {
                    l.light = v[3];
                    l.color = parse_color(format("%g %g %g", v[0], v[1], v[2]));
                }
            }
            if (!e.get("_color").empty()) l.color = parse_color(e.get("_color"));
            l.wait = num(e, "wait", 1.0);
            if (l.wait <= 0) l.wait = 1.0;
            l.delay = static_cast<int>(num(e, "delay", 0));
            l.falloff = num(e, "_falloff", 0.0);
            if (cls == "light_spot") {
                double m[3] = {0, -90, 0};
                parse_prefix(e.get("mangle"), m, 3);
                l.spot = true;
                l.spot_dir = mangle_direction(m[0], m[1]);
                const double cone = num(e, "_cone", 40.0);
                const double soft = num(e, "_softangle", 0.0);
                l.cone_outer_cos = std::cos(std::clamp(cone, 1.0, 179.0) * 0.5 * kPi / 180.0);
                l.cone_inner_cos = soft > 0 ? std::cos(std::clamp(soft, 0.5, cone) * 0.5 * kPi / 180.0) : -1.0;
            }
            if (l.light <= 0) continue;
            params->lights.push_back(l);
        } else if (cls == "light_environment") {
            GridSun& sun = params->sun;
            sun.enabled = true;
            sun.intensity = 200;
            const std::string light_text = e.get("_light");
            const auto light = split_ws(light_text);
            double v[4];
            if (light.size() == 1 && parse_double(light[0], &v[0])) {
                sun.intensity = v[0];
            } else if (light.size() == 4 && parse_doubles(light_text, v, 4)) {
                sun.intensity = v[3];
                sun.color = parse_color(format("%g %g %g", v[0], v[1], v[2]));
            }
            if (!e.get("_color").empty()) sun.color = parse_color(e.get("_color"));
            double yaw = num(e, "angle", 0.0), pitch = num(e, "pitch", -90.0);
            if (!e.get("mangle").empty()) {
                double m[3] = {0, -90, 0};
                parse_prefix(e.get("mangle"), m, 3);
                yaw = m[0];
                pitch = m[1];
            }
            sun.to_sun = -mangle_direction(yaw, pitch);
            sun.dome = num(e, "_ambient", 0.0);
            if (!e.get("_ambient_color").empty()) sun.dome_color = parse_color(e.get("_ambient_color"));
        }
    }
    // Worldspawn sun keys (maps authored directly for ericw).
    if (!params->sun.enabled && !world.get("_sunlight").empty()) {
        GridSun& sun = params->sun;
        sun.enabled = true;
        sun.intensity = num(world, "_sunlight", 0.0);
        if (!world.get("_sunlight_color").empty()) sun.color = parse_color(world.get("_sunlight_color"));
        double m[3] = {0, -90, 0};
        parse_prefix(world.get("_sun_mangle"), m, 3);
        sun.to_sun = -mangle_direction(m[0], m[1]);
        sun.dome = num(world, "_sunlight2", 0.0);
        if (!world.get("_sunlight2_color").empty()) sun.dome_color = parse_color(world.get("_sunlight2_color"));
    }
}

LightGridResult build_light_grid(const LightGridParams& params, const LightGridCallbacks& cb) {
    LightGridResult result;
    if (params.world_bounds.empty()) return result;
    const DVec3 size = params.world_bounds.maxs - params.world_bounds.mins;
    DVec3 cell = params.cell_size;
    // Counted in double, with enough steps for float-range bounds (~700): a cell
    // count above 2^32 must not reach the u32 cast, and the grid must fit.
    if (!std::isfinite(size.x) || !std::isfinite(size.y) || !std::isfinite(size.z)) return result;
    double dims_d[3];
    bool fits = false;
    for (int iter = 0; iter < 8192 && !fits; ++iter) {
        double total = 1.0;
        for (int k = 0; k < 3; ++k) {
            dims_d[k] = std::max(1.0, std::ceil(size[k] / cell[k]));
            total *= dims_d[k];
        }
        fits = total <= static_cast<double>(params.max_cells);
        if (!fits) cell = cell * 1.125;
    }
    if (!fits) return result;  // degenerate parameters (cell size or max_cells not positive)
    u32 dims[3];
    for (int k = 0; k < 3; ++k) dims[k] = static_cast<u32>(dims_d[k]);
    auto& h = result.header;
    for (int k = 0; k < 3; ++k) {
        h.origin[k] = static_cast<float>(params.world_bounds.mins[k] + cell[k] * 0.5);
        h.cell_size[k] = static_cast<float>(cell[k]);
        h.dims[k] = dims[k];
    }
    const size_t count = static_cast<size_t>(dims[0]) * dims[1] * dims[2];
    result.cells.assign(count, grim::gbsp::LightGridCell{});

    const std::vector<DVec3> dome = dome_directions();
    const DVec3 axes[6] = {DVec3(1, 0, 0),  DVec3(-1, 0, 0), DVec3(0, 1, 0),
                           DVec3(0, -1, 0), DVec3(0, 0, 1),  DVec3(0, 0, -1)};
    const double reach = length(size) + 256.0;
    const double rs = params.range_scale;

    std::atomic<size_t> next{0};
    std::atomic<size_t> solid{0}, nudged{0};
    auto worker = [&]() {
        for (;;) {
            const size_t index = next.fetch_add(1);
            if (index >= count) break;
            const u32 x = static_cast<u32>(index % dims[0]);
            const u32 y = static_cast<u32>((index / dims[0]) % dims[1]);
            const u32 z = static_cast<u32>(index / (static_cast<size_t>(dims[0]) * dims[1]));
            const DVec3 centre(h.origin[0] + x * cell.x, h.origin[1] + y * cell.y, h.origin[2] + z * cell.z);

            // Find an open sample point inside the cell.
            DVec3 p = centre;
            bool open = !cb.point_solid(centre);
            if (!open) {
                static const double kOffsets[] = {0.25, -0.25, 0.45, -0.45};
                for (double f : kOffsets) {
                    for (int axis = 0; axis < 3 && !open; ++axis) {
                        DVec3 q = centre;
                        q[axis] += f * cell[axis];
                        if (!cb.point_solid(q)) {
                            p = q;
                            open = true;
                        }
                    }
                    if (open) break;
                }
                if (open) nudged.fetch_add(1);
            }
            if (!open) {
                solid.fetch_add(1);
                continue;  // all-zero cell
            }

            DVec3 directed, dir_sum;
            for (const GridLight& l : params.lights) {
                const DVec3 to_light = l.origin - p;
                const double dist = length(to_light);
                double value = light_value_at(l, dist);
                if (value <= 0.5) continue;
                const DVec3 dir = dist > 1e-6 ? to_light * (1.0 / dist) : DVec3(0, 0, 1);
                if (l.spot) {
                    const double c = dot(l.spot_dir, -dir);
                    if (c < l.cone_outer_cos) continue;
                    if (l.cone_inner_cos > l.cone_outer_cos && c < l.cone_inner_cos) {
                        value *= (c - l.cone_outer_cos) / (l.cone_inner_cos - l.cone_outer_cos);
                    }
                }
                // Stop just short of the light so lights touching a wall still count.
                const DVec3 end = dist > 2.0 ? l.origin - dir * 1.0 : l.origin;
                if (cb.blocked(p, end)) continue;
                const DVec3 contrib = l.color * (value * rs);
                directed = directed + contrib;
                dir_sum = dir_sum + dir * luminance(contrib);
            }
            DVec3 ambient_extra;
            if (params.sun.enabled) {
                if (params.sun.intensity > 0 && cb.sees_sky(p, params.sun.to_sun)) {
                    const DVec3 contrib = params.sun.color * (params.sun.intensity * rs);
                    directed = directed + contrib;
                    dir_sum = dir_sum + params.sun.to_sun * luminance(contrib);
                }
                if (params.sun.dome > 0) {
                    int seen = 0;
                    for (const DVec3& d : dome) seen += cb.sees_sky(p, d) ? 1 : 0;
                    ambient_extra =
                        params.sun.dome_color * (params.sun.dome * rs * seen / static_cast<double>(dome.size()));
                }
            }
            // Bounce estimate from the surfaces around the cell.
            DVec3 bounce_sum;
            int hits = 0;
            for (const DVec3& a : axes) {
                DVec3 rgb;
                if (cb.surface_light(p, p + a * reach, &rgb)) {
                    bounce_sum = bounce_sum + rgb;
                    ++hits;
                }
            }
            DVec3 ambient = ambient_extra;
            if (hits > 0) ambient = ambient + bounce_sum * (params.bounce_scale / hits);
            ambient = vmax(ambient, params.min_light);

            grim::gbsp::LightGridCell& c = result.cells[index];
            c.ambient[0] = to_byte(ambient.x);
            c.ambient[1] = to_byte(ambient.y);
            c.ambient[2] = to_byte(ambient.z);
            c.directed[0] = to_byte(directed.x);
            c.directed[1] = to_byte(directed.y);
            c.directed[2] = to_byte(directed.z);
            encode_grid_direction(length(dir_sum) > 1e-9 ? dir_sum : DVec3(0, 0, 1), &c.dir_lat, &c.dir_lon);
            // Never write the all-zero "solid" pattern for open space.
            if ((c.ambient[0] | c.ambient[1] | c.ambient[2] | c.directed[0] | c.directed[1] | c.directed[2] |
                 c.dir_lat | c.dir_lon) == 0) {
                c.ambient[0] = c.ambient[1] = c.ambient[2] = 1;
            }
        }
    };
    int threads = params.threads > 0 ? params.threads : static_cast<int>(std::thread::hardware_concurrency());
    threads = std::clamp(threads, 1, 64);
    if (threads == 1 || count < 64) {
        worker();
    } else {
        std::vector<std::thread> pool;
        for (int i = 0; i < threads; ++i) pool.emplace_back(worker);
        for (std::thread& t : pool) t.join();
    }
    result.solid_cells = solid.load();
    result.nudged_cells = nudged.load();
    return result;
}

}  // namespace grimc
