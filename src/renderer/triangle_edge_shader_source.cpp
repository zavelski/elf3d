#include "renderer_detail.h"
#include <array>
#include <string>
#include <string_view>

namespace elf3d::renderer {
namespace {
constexpr std::string_view geometry_source = R"glsl(#version 410 core
layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;
in vec3 v_world_normal[];
in vec3 v_world_position[];
in vec2 v_texcoord0[];
in vec2 v_texcoord1[];
in vec4 v_color[];
in vec4 v_world_tangent[];
out vec3 g_world_normal;
out vec3 g_world_position;
out vec2 g_texcoord0;
out vec2 g_texcoord1;
out vec4 g_color;
out vec4 g_world_tangent;
smooth out vec3 g_edge_barycentric;
flat out vec3 g_edge_clip_weights;
void main()
{
    vec3 clip_w = vec3(gl_in[0].gl_Position.w, gl_in[1].gl_Position.w,
                       gl_in[2].gl_Position.w);
    float scale = max(max(abs(clip_w.x), abs(clip_w.y)), max(abs(clip_w.z), 1e-20));
    for (int corner = 0; corner < 3; ++corner) {
        gl_Position = gl_in[corner].gl_Position;
        g_world_normal = v_world_normal[corner];
        g_world_position = v_world_position[corner];
        g_texcoord0 = v_texcoord0[corner];
        g_texcoord1 = v_texcoord1[corner];
        g_color = v_color[corner];
        g_world_tangent = v_world_tangent[corner];
        g_edge_clip_weights = clip_w / scale;
        g_edge_barycentric = vec3(0.0);
        g_edge_barycentric[corner] = scale;
        EmitVertex();
    }
    EndPrimitive();
}
)glsl";
constexpr std::string_view edge_functions = R"glsl(
smooth in vec3 g_edge_barycentric;
flat in vec3 g_edge_clip_weights;
uniform vec2 u_wire_policy; // density fading, explicit overlay (otherwise selected edges only)
uniform vec4 u_wire_color;
uniform vec4 u_wire_options; // target width, opacity, hidden opacity, hidden pass
float triangle_edge_coverage()
{
    // Smooth interpolation survives clipping even when an original vertex has w=0.
    // Multiplying by reciprocal fragment w recovers affine coordinates, up to one
    // common scale. That scale cancels in distance/gradient, without clip-fan edges.
    vec3 affine = g_edge_barycentric * gl_FragCoord.w;
    vec3 dx = dFdx(affine), dy = dFdy(affine);
    vec3 gradient = sqrt(dx * dx + dy * dy);
    vec3 distance_pixels = abs(affine) / max(gradient, vec3(1e-8));
    float nearest = min(distance_pixels.x, min(distance_pixels.y, distance_pixels.z));
    float half_width = u_wire_options.x * 0.5;
    // Filter both boundaries: subpixel strokes must lose coverage, not swell.
    float coverage = smoothstep(-half_width - 0.5, -half_width + 0.5, nearest)
                   - smoothstep(half_width - 0.5, half_width + 0.5, nearest);
    // Undo each original clip-w weight to recover the affine triangle altitudes.
    // Flat original weights avoid new fan edges and remain finite across eye clipping.
    vec3 affine_gradient = gradient * abs(g_edge_clip_weights);
    float altitude = 1.0 / max(max(affine_gradient.x, affine_gradient.y), max(affine_gradient.z, 1e-8));
    float fade = smoothstep(1.5, 6.0, altitude / max(u_wire_options.x, .1));
    return coverage * (u_wire_policy.x > .5 ? fade : 1.0);
}
)glsl";
constexpr std::string_view edge_main = R"glsl(
void main()
{
    float coverage = triangle_edge_coverage(); // Before any divergent discard.
    shade_surface();
    float emphasis = u_wire_policy.y > .5 ? 1.0 : u_highlight_strength;
    coverage *= emphasis;
    vec3 edge_color = u_wire_policy.y > .5
        ? mix(u_wire_color.rgb,u_highlight_color.rgb,u_highlight_strength) : u_highlight_color.rgb;
    if (u_wire_options.w > 0.5) {
        float opacity=coverage*u_wire_options.y*u_wire_options.z*u_wire_color.a;
        if (opacity<=0.0) discard;
        fragment_color=vec4(edge_color,opacity);
        return;
    }
    float opacity = coverage * u_wire_options.y * u_wire_color.a;
#ifdef ELF3D_SCREEN_SPACE_AO
    fragment_diffuse.rgb *= 1.0 - opacity;
#elif ELF3D_EXTENDED_MATERIALS
    if (!u_unlit && u_transmission_factor > 0.0) {
        edge_color *= fragment_color.a;
        fragment_destination_weight.rgb =
            mix(fragment_destination_weight.rgb, vec3(1.0-fragment_color.a), opacity);
    }
#endif
    fragment_color.rgb = mix(fragment_color.rgb, edge_color, opacity);
}
)glsl";
void replace_all(std::string& source, std::string_view before, std::string_view after)
{
    std::size_t position = 0;
    while ((position = source.find(before, position)) != std::string::npos) {
        source.replace(position, before.size(), after);
        position += after.size();
    }
}
} // namespace
std::string_view triangle_geometry_shader_source() noexcept
{
    return geometry_source;
}
std::string triangle_edge_fragment_source(std::string source)
{
    constexpr std::array names{"world_normal", "world_position", "texcoord0",
                               "texcoord1",    "color",          "world_tangent"};
    for (const auto* name : names)
        replace_all(source, std::string{"v_"} + name, std::string{"g_"} + name);
    const auto main = source.find("void main()");
    source.replace(main, std::string_view{"void main()"}.size(), "void shade_surface()");
    source.insert(main, edge_functions);
    source.append(edge_main);
    return source;
}
} // namespace elf3d::renderer
