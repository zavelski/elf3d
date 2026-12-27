#pragma once

namespace elf3d::backend::opengl::device_detail {

// One uniform branch selects the half-resolution estimate or the full-size
// joint bilateral reconstruction. The estimate never samples its draw target.
constexpr char occlusion_fragment_shader_source[] = R"glsl(#version 410 core
uniform sampler2D u_depth;
uniform sampler2D u_diffuse;
uniform sampler2D u_obscurance;
uniform vec2 u_projection;
uniform float u_strength;
uniform bool u_composite;
layout(location = 0) out vec4 result;

float depth_at(ivec2 p, ivec2 size)
{
    if (any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, size))) return 0.0;
    return texelFetch(u_depth, p, 0).r;
}

// Work relative to the center depth. The perspective reconstruction then
// has the same numerical scale for a chair in metres or in millimetres.
vec3 offset_at(vec2 delta, float ratio, vec2 ray, vec2 step_size)
{
    return vec3(delta * step_size * ratio + ray * (ratio - 1.0), 1.0 - ratio);
}

vec3 tangent_at(ivec2 p, ivec2 axis, ivec2 size, float inverse_depth, vec2 ray, vec2 step_size)
{
    float a = depth_at(p - axis, size) * inverse_depth;
    float b = depth_at(p + axis, size) * inverse_depth;
    // The nearer depth derivative avoids crossing silhouettes.
    if (a > 0.0 && (b <= 0.0 || abs(a - 1.0) < abs(b - 1.0)))
        return -offset_at(-vec2(axis), a, ray, step_size);
    if (b <= 0.0) return vec3(0.0);
    return offset_at(vec2(axis), b, ray, step_size);
}

float estimate(ivec2 p, ivec2 size, vec2 step_size, float radius_pixels)
{
    float depth = texelFetch(u_depth, p, 0).r;
    if (depth <= 0.0) return 0.0;
    float inv = 1.0 / depth;
    vec2 ray = (vec2(p) + 0.5 - vec2(size) * 0.5) * step_size;
    vec3 dx = tangent_at(p, ivec2(1,0), size, inv, ray, step_size);
    vec3 dy = tangent_at(p, ivec2(0,1), size, inv, ray, step_size);
    vec3 n = cross(dx, dy);
    if (dot(n,n) < 1e-30) return 0.0;
    n = normalize(n);
    float radius = radius_pixels * step_size.y;
    float inv_radius2 = 1.0 / max(radius * radius, 1e-20);

    // Interleave four fixed spirals. No frame counter, history or noise texture.
    const vec2 phases[4] = vec2[4](vec2(1,0),vec2(-1,0),vec2(0,1),vec2(0,-1));
    vec2 direction = phases[((p.x >> 1) & 1) + (p.y & 2)];
    const mat2 turn = mat2(-0.737369, 0.675490, -0.675490, -0.737369);
    float sum = 0.0;
    for (int i = 0; i < 12; ++i) {
        float t = (float(i) + 0.65) / 12.0;
        ivec2 offset = ivec2(round(direction * max(1.0, t * radius_pixels)));
        direction = turn * direction;
        float z = depth_at(p + offset, size);
        if (z <= 0.0) continue;
        vec3 delta = offset_at(vec2(offset), z * inv, ray, step_size);
        float d2 = dot(delta, delta);
        float distance2 = min(1.0, d2 * inv_radius2);
        float weight = 1.0 - distance2 * distance2;
        float cosine = dot(n,delta) * inversesqrt(max(d2,1e-20));
        sum += max(cosine - 0.025, 0.0) * weight;
    }
    return min(1.0, sum * (5.5 / 12.0));
}

float filtered(ivec2 p, ivec2 size, float depth, float depth_width)
{
    // Tent weights give all four spiral phases the same weight on a flat
    // surface, even when the center falls between two half-size texels.
    ivec2 center = p / 2;
    float total = 0.0, weights = 0.0;
    for (int y = -1; y <= 2; ++y) {
        for (int x = -1; x <= 2; ++x) {
            ivec2 q = center + ivec2(x,y);
            float z = depth_at(q * 2, size);
            if (z <= 0.0) continue;
            vec2 tent = 1.0 - 0.25 * abs(vec2(q * 2 - p));
            float dz = (z - depth) / depth_width;
            float w = tent.x * tent.y * exp2(-dz * dz);
            total += w * texelFetch(u_obscurance, q, 0).r;
            weights += w;
        }
    }
    return total / max(weights, 0.001);
}

void main()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(u_depth, 0);
    vec2 step_size = 2.0 / (vec2(size) * u_projection);
    float radius = min(48.0, 0.03 * float(min(size.x, size.y)));
    if (!u_composite) {
        result = vec4(estimate(2 * p, size, step_size, radius));
        return;
    }
    float z = texelFetch(u_depth, p, 0).r;
    if (z <= 0.0) discard;
    vec4 diffuse = texelFetch(u_diffuse, p, 0);
    if (diffuse.a <= 1.0 - u_strength || all(equal(diffuse.rgb, vec3(0)))) discard;
    float width = z * step_size.y * max(2.0, radius * 0.20);
    float occluded = u_strength * filtered(p, size, z, width);
    // Subtract only the additional diffuse loss beyond the authored occlusion.
    float loss = max(0.0, occluded - (1.0 - diffuse.a));
    result = vec4(diffuse.rgb * loss, 0.0);
}
)glsl";

} // namespace elf3d::backend::opengl::device_detail
