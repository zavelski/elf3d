#pragma once

namespace elf3d::backend::opengl::device_detail {

constexpr char display_resolve_vertex_shader_source[] = R"glsl(#version 410 core
out vec2 v_texcoord;

void main()
{
    const vec2 positions[3] = vec2[3](
        vec2(-1.0, -1.0),
        vec2(3.0, -1.0),
        vec2(-1.0, 3.0)
    );
    const vec2 texcoords[3] = vec2[3](
        vec2(0.0, 0.0),
        vec2(2.0, 0.0),
        vec2(0.0, 2.0)
    );
    gl_Position = vec4(positions[gl_VertexID], 0.0, 1.0);
    v_texcoord = texcoords[gl_VertexID];
}
)glsl";

constexpr char display_resolve_fragment_shader_source[] = R"glsl(#version 410 core
in vec2 v_texcoord;

uniform sampler2D u_linear_color_texture;
uniform float u_exposure_ev;
uniform int u_tone_mapping;
uniform vec4 u_background_color;
uniform bool u_background_fixed;
uniform sampler2D u_outline_mask;
uniform vec4 u_outline;

float silhouette()
{
    float center = texture(u_outline_mask, v_texcoord).a;
    if (center <= 0.001) return 0.0;
    vec2 step_uv = u_outline.w / vec2(textureSize(u_outline_mask, 0));
    float inner = center;
    for (int i = 0; i < 8; ++i) {
        float a = float(i) * 0.7853981634;
        inner = min(inner, texture(u_outline_mask, v_texcoord + step_uv * vec2(cos(a), sin(a))).a);
    }
    return smoothstep(0.01, 0.85, (center - inner) / center);
}

layout(location = 0) out vec4 fragment_color;

vec3 linear_to_srgb(vec3 linear_color)
{
    linear_color = max(linear_color, vec3(0.0));
    return mix(12.92 * linear_color,
               1.055 * pow(linear_color, vec3(1.0 / 2.4)) - 0.055,
               step(vec3(0.0031308), linear_color));
}

float sanitize_component(float value)
{
    return isnan(value) || isinf(value) || value < 0.0 ? 0.0 : value;
}

vec3 pbr_neutral_tone_mapping(vec3 color)
{
    const float start_compression = 0.76;
    const float desaturation = 0.15;
    float darkest = min(color.r, min(color.g, color.b));
    float offset = darkest < 0.08 ? darkest - 6.25 * darkest * darkest : 0.04;
    color -= vec3(offset);
    float peak = max(color.r, max(color.g, color.b));
    if (peak < start_compression) {
        return color;
    }
    float distance_to_white = 1.0 - start_compression;
    float compressed_peak =
        1.0 - distance_to_white * distance_to_white /
                  (peak + distance_to_white - start_compression);
    color *= compressed_peak / peak;
    float desaturation_weight =
        1.0 - 1.0 / (desaturation * (peak - compressed_peak) + 1.0);
    return mix(color, vec3(compressed_peak), desaturation_weight);
}

vec3 standard_tone_mapping(vec3 color)
{
    const float calibration = 1.590579;
    vec3 mapped = vec3(1.0) - exp2(-calibration * color);
    // Keep the shadow response in sync with graphics::resolve_display_color.
    const float shadow_limit = 0.04;
    float peak = max(mapped.r, max(mapped.g, mapped.b));
    float t = sqrt(clamp(peak / shadow_limit, 0.0, 1.0));
    float fade = 1.0 - t;
    return mapped * (1.0 + 14.0 * t * fade * fade * fade);
}

vec3 transform_foreground(vec3 color)
{
    vec3 exposed = color * exp2(u_exposure_ev);
    vec3 display_linear = max(exposed, vec3(0.0));
    if (u_tone_mapping == 1) {
        display_linear = pbr_neutral_tone_mapping(exposed);
    } else if (u_tone_mapping == 2) {
        display_linear = standard_tone_mapping(exposed);
    }
    return display_linear;
}

void main()
{
    vec4 sample_color = texture(u_linear_color_texture, v_texcoord);
    vec3 color = vec3(sanitize_component(sample_color.r),
                      sanitize_component(sample_color.g),
                      sanitize_component(sample_color.b));
    float coverage = clamp(sanitize_component(sample_color.a), 0.0, 1.0);
    float background_weight = u_background_color.a * (1.0 - coverage);
    float alpha = coverage + background_weight;
    vec3 display_linear;
    if (u_background_fixed) {
        // HDR RGB already contains the background contribution. Remove it
        // before transforming the foreground, then composite in display-linear
        // space. This also handles BLEND edges without a gray/white halo.
        vec3 foreground = coverage > 0.0
            ? max((color - u_background_color.rgb * (1.0 - coverage)) / coverage, vec3(0.0))
            : vec3(0.0);
        vec3 premultiplied = transform_foreground(foreground) * coverage
                           + u_background_color.rgb * background_weight;
        display_linear = alpha > 0.0 ? premultiplied / alpha : vec3(0.0);
    } else {
        display_linear = transform_foreground(color);
    }
    if (u_outline.w > 0.0)
        display_linear = mix(display_linear, u_outline.rgb, silhouette());
    fragment_color = vec4(linear_to_srgb(display_linear), clamp(alpha, 0.0, 1.0));
}
)glsl";

} // namespace elf3d::backend::opengl::device_detail
