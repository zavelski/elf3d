#include "renderer_detail.h"

#include <string>

namespace elf3d::renderer {
std::string inspection_fragment_shader_source()
{
    // Share material coordinate/clipping helpers, but compile no PBR main path.
    // Unused samplers and optical helpers disappear at shader link time.
    const auto common = main_fragment_shader_source();
    std::string source{common.substr(0, common.find("void main()"))};
    source.insert(source.find('\n') + 1, "#define ELF3D_EXTENDED_MATERIALS 0\n");
    source += R"glsl(
uniform vec4 u_inspection_color;
uniform bool u_face_normals;
uniform int u_inspection_mode;
uniform bool u_normal_view_space;
uniform vec4 u_front_face_color;
uniform vec4 u_back_face_color;
uniform vec3 u_checker_options; // coordinates, frequency, axes
uniform int u_texcoord_mask;
uniform vec4 u_checker_light;
uniform vec4 u_checker_dark;
uniform vec4 u_checker_missing;
uniform vec3 u_inspection_material; // textures, vertex colors, normal mapping
vec4 inspection_base_color()
{
    if (u_inspection_mode >= 3) return vec4(u_inspection_color.rgb, 1.0);
    vec4 base = u_base_color;
    if (u_inspection_material.x > 0.5 && u_has_base_color_texture)
        base *= material_sample(u_base_color_texture, 0);
    if (u_inspection_material.y > 0.5) base *= v_color;
    return base;
}
vec3 diagnostic_linear(vec3 display)
{
    return mix(display / 12.92, pow((display + .055) / 1.055, vec3(2.4)),
               step(vec3(.04045), display));
}
vec4 checker_surface()
{
    int source = int(u_checker_options.x);
    int uv_set = source == 2 ? u_texture_texcoord_sets[0] : source;
    bool available = (u_texcoord_mask & (1 << clamp(uv_set, 0, 1))) != 0;
    // mapped_uv includes only the authored set/transform, never backend atlas placement.
    vec2 raw_uv = source == 2 ? mapped_uv(0) : uv_set == 1 ? v_texcoord1 : v_texcoord0;
    bool finite_uv = !any(isnan(raw_uv)) && !any(isinf(raw_uv));
    vec2 uv = finite_uv ? clamp(raw_uv, vec2(-1e10), vec2(1e10)) : vec2(0.0);
    vec2 cells = uv * u_checker_options.y;
    vec2 footprint = max(fwidth(cells), vec2(1e-5));
    // Integrate the square-wave checker over its pixel footprint; dense UVs converge to gray.
    vec2 integral = (abs(fract((cells - footprint*.5)*.5)*2.0-1.0) -
                     abs(fract((cells + footprint*.5)*.5)*2.0-1.0)) / footprint;
    float parity = clamp(.5 + .5*integral.x*integral.y, 0.0, 1.0);
    vec3 color = mix(u_checker_dark.rgb, u_checker_light.rgb, parity);
    vec2 width = max(fwidth(uv), vec2(1e-7));
    vec2 axes = abs(uv)/width;
    vec2 tile = abs(fract(uv+.5)-.5)/width;
    if (u_checker_options.z > .5) {
        color = mix(color, vec3(.18), .35*(1.0-smoothstep(.5,1.5,min(tile.x,tile.y))));
        color = mix(color, vec3(.8,.025,.015), 1.0-smoothstep(.5,1.5,axes.y));
        color = mix(color, vec3(.015,.55,.06), 1.0-smoothstep(.5,1.5,axes.x));
    }
    return vec4(available && finite_uv ? color : u_checker_missing.rgb, 1.0);
}
void main()
{
    vec4 checker = vec4(0.0);
    if (u_inspection_mode == 7) checker = checker_surface();
    vec4 base = inspection_base_color();
    vec3 normal = safe_normalize(v_world_normal, vec3(0.0, 1.0, 0.0));
    if (u_face_normals) {
        normal = safe_normalize(cross(dFdx(v_world_position), dFdy(v_world_position)), normal);
        normal *= gl_FrontFacing ? 1.0 : -1.0;
    }
    if (u_inspection_mode == 2 && u_inspection_material.z > 0.5 && u_has_normal_texture)
        normal = mapped_normal(normal, u_normal_texture, 2, u_normal_scale);
    // Derivatives precede fragment-varying section/cutaway rejection.
    if (!clipping_contains_point(v_world_position)) discard;
    if (u_alpha_mode == 0) base.a = 1.0;
    else if (u_alpha_mode == 1) {
        if (base.a < u_alpha_cutoff) discard;
        base.a = 1.0;
    }
    if (u_inspection_mode == 4) { fragment_color = vec4(base.rgb,1.0); return; }
    if (u_inspection_mode == 7) { fragment_color = checker; return; }
    if (u_inspection_mode == 6) {
        fragment_color = vec4(gl_FrontFacing ? u_front_face_color.rgb : u_back_face_color.rgb, 1.0);
        return;
    }
    if (u_inspection_mode == 5) {
        if (u_normal_view_space) normal = mat3(u_view) * normal;
        fragment_color = vec4(diagnostic_linear(normalize(normal) * .5 + .5), 1.0);
        return;
    }
    if (!gl_FrontFacing) normal = -normal;
    vec3 light = safe_normalize(-u_light_direction, vec3(0.0, 1.0, 0.0));
    float diffuse = max(dot(normal, light), 0.0);
    vec3 surface = u_inspection_mode == 1 ? base.rgb : base.rgb *
        (u_ambient_intensity + u_light_color.rgb * u_diffuse_intensity * diffuse);
    fragment_color = vec4(mix(surface, u_highlight_color.rgb, u_highlight_strength), base.a);
}
)glsl";
    return source;
}
} // namespace elf3d::renderer
