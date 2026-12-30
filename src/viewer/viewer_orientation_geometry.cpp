#include "viewer_viewport.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace elf3d::viewer {
namespace {
constexpr float pi = std::numbers::pi_v<float>;
constexpr float inset = .70F;

float dot3(Float3 a, Float3 b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Float3 offset(Float3 origin, Float3 v, float scale) noexcept
{
    return {origin.x + v.x * scale, origin.y + v.y * scale, origin.z + v.z * scale};
}
struct Projector {
    Float3 right, up, eye;
    ImVec2 center;
    float scale;
    ImVec2 project(Float3 p) const noexcept
    {
        return {center.x + scale * dot3(p, right), center.y - scale * dot3(p, up)};
    }
};
Projector projector(OrbitOrientation pose, ImVec2 center, float scale) noexcept
{
    const float s = std::sin(pose.yaw_radians), c = std::cos(pose.yaw_radians);
    const float t = std::sin(pose.pitch_radians), h = std::cos(pose.pitch_radians);
    return {{-c, 0, s}, {-s * t, h, -c * t}, {-s * h, -t, -c * h}, center, scale};
}

// An orthographic ray through the pointer intersects the nearest visible face.
// Quantizing the other two coordinates gives contiguous edge and corner zones.
Float3 cube_hit(const Projector& view, ImVec2 pointer) noexcept
{
    const auto plane = offset(offset({}, view.right, (pointer.x - view.center.x) / view.scale),
                              view.up, (view.center.y - pointer.y) / view.scale);
    const auto limit = [](float p, float n) {
        return std::abs(n) < .00001F ? 10.F : (std::copysign(1.F, n) - p) / n;
    };
    const auto eye = view.eye;
    const auto depth =
        std::min({limit(plane.x, eye.x), limit(plane.y, eye.y), limit(plane.z, eye.z)});
    const auto point = offset(plane, eye, depth);
    if (std::max({std::abs(point.x), std::abs(point.y), std::abs(point.z)}) > 1.0001F)
        return {};
    const auto zone = [](float v) { return std::abs(v) >= inset ? std::copysign(1.F, v) : 0.F; };
    return {zone(point.x), zone(point.y), zone(point.z)};
}

void centered_text(ImDrawList& draw, ImVec2 center, float size, ImU32 color, const char* text)
{
    const auto extent = ImGui::CalcTextSize(text);
    const auto k = size / (2.F * ImGui::GetFontSize());
    draw.AddText(ImGui::GetFont(), size, {center.x - k * extent.x, center.y - k * extent.y}, color,
                 text);
}
constexpr std::array<Float3, 3> axes{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
constexpr std::array<const char*, 6> faces{"Right", "Left", "Top", "Bottom", "Front", "Back"};
constexpr std::array<ImU32, 3> colors{IM_COL32(211, 65, 66, 255), IM_COL32(28, 145, 86, 255),
                                      IM_COL32(47, 113, 215, 255)};
constexpr ImU32 accent = IM_COL32(52, 190, 255, 255);
constexpr ImU32 ink = IM_COL32(33, 50, 70, 245);

struct CubeFace {
    Float3 normal, u, v;
    std::array<ImVec2, 4> patch(const Projector& view, float left, float bottom, float right,
                                float top) const
    {
        const auto corner = [&](float x, float y) {
            return view.project(offset(offset(normal, u, x), v, y));
        };
        return {corner(left, bottom), corner(left, top), corner(right, top), corner(right, bottom)};
    }
};
void paint_zone(ImDrawList& draw, const Projector& view, const CubeFace& face, Float3 hit)
{
    if (dot3(hit, face.normal) < .5F)
        return;
    auto lo = [](float x) { return x < 0 ? -1.F : (x > 0 ? inset : -inset); };
    const float a = dot3(hit, face.u), b = dot3(hit, face.v);
    const auto points = face.patch(view, lo(a), lo(b), -lo(-a), -lo(-b));
    draw.AddConvexPolyFilled(points.data(), 4, accent);
}

ImU32 face_fill(std::size_t axis, bool dark, float cosine)
{
    // Keep silhouettes legible against both the sky and a dark model.
    constexpr std::array lighting{0, 41, 23};
    const int shade = lighting[axis] + (dark ? 25 : 180) + static_cast<int>(std::abs(cosine) * 12);
    return IM_COL32(shade, shade + 10, shade + 21, 249);
}

void face_label(const Projector& view, const CubeFace& face, std::size_t index, ImU32 color)
{
    const float facing = dot3(view.eye, face.normal);
    if (facing < (index == 1 ? .33F : .44F))
        return;
    const char* text = faces[index * 2 + (dot3(axes[index], face.normal) < 0 ? 1 : 0)];
    const float available = index == 1 ? 1.44F : std::min(1.48F, 1.82F * facing);
    const float size = std::min(view.scale * .45F, view.scale * available * ImGui::GetFontSize() /
                                                       ImGui::CalcTextSize(text).x);
    centered_text(*ImGui::GetWindowDrawList(), view.project(face.normal), size, color, text);
}

void paint_cube(const Projector& view, Float3 hit)
{
    auto& draw = *ImGui::GetWindowDrawList();
    const bool dark = ImGui::GetStyleColorVec4(ImGuiCol_Text).x > .5F;
    const auto border = dark ? IM_COL32(182, 203, 225, 230) : ink;
    for (std::size_t i = 0; i < axes.size(); ++i) {
        const float cosine = dot3(axes[i], view.eye);
        if (std::abs(cosine) < .001F)
            continue;
        const float sign = std::copysign(1.F, cosine);
        const CubeFace face{offset({}, axes[i], sign), offset({}, axes[(i + 1) % 3], sign),
                            axes[(i + 2) % 3]};
        const auto points = face.patch(view, -1, -1, 1, 1);
        draw.AddConvexPolyFilled(points.data(), 4, face_fill(i, dark, cosine));
        paint_zone(draw, view, face, hit);
        draw.AddPolyline(points.data(), 4, border, 1.35F, ImDrawFlags_Closed);
        face_label(view, face, i, dark && hit != face.normal ? IM_COL32_WHITE : ink);
    }
}

struct Endpoint {
    Float3 direction;
    ImVec2 point;
    float depth;
    std::size_t index;
};
void separate_labels(Endpoint& a, Endpoint& b, float spacing)
{
    const float dx = b.point.x - a.point.x, dy = b.point.y - a.point.y;
    const float length = std::hypot(dx, dy);
    if (length >= spacing)
        return;
    // At an edge-on view two different axes can project to the same point.
    const float gap = (spacing - length) * .5F;
    const float x = length < .01F ? 0.F : gap * dx / length;
    const float y = length < .01F ? gap : gap * dy / length;
    a.point.x -= x;
    a.point.y -= y;
    b.point.x += x;
    b.point.y += y;
}

std::array<Endpoint, 6> endpoints(const Projector& view)
{
    std::array<Endpoint, 6> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const float sign = i % 2 == 0 ? 1.F : -1.F;
        const auto direction = offset({}, axes[i / 2], sign);
        auto p = view.project(direction);
        const float depth = dot3(direction, view.eye);
        // Keep both signs reachable when looking exactly down an axis.
        if (std::abs(depth) > .965F) {
            p.x = view.center.x + sign * view.scale * .22F;
            p.y = view.center.y + sign * view.scale * .22F;
        }
        result[i] = {direction, p, depth, i};
    }
    for (std::size_t i = 0; i < result.size(); ++i)
        for (std::size_t j = i + 1; j < result.size(); ++j)
            separate_labels(result[i], result[j], view.scale * .605F);
    std::sort(result.begin(), result.end(), [](auto a, auto b) { return a.depth < b.depth; });
    return result;
}
Float3 axis_hit(const std::array<Endpoint, 6>& ends, ImVec2 center, ImVec2 pointer, float r)
{
    const float x = pointer.x - center.x, y = pointer.y - center.y;
    // Query the handles first in reverse paint order, then their stems.
    for (auto i = ends.rbegin(); i != ends.rend(); ++i)
        if (std::hypot(pointer.x - i->point.x, pointer.y - i->point.y) <= r * 1.08F)
            return i->direction;
    for (auto i = ends.rbegin(); i != ends.rend(); ++i) {
        const float dx = i->point.x - center.x, dy = i->point.y - center.y;
        const float t = std::clamp((x * dx + y * dy) / std::max(1.F, dx * dx + dy * dy), 0.F, 1.F);
        if (t > .06F && std::hypot(x - dx * t, y - dy * t) <= r * .24F)
            return i->direction;
    }
    return {};
}

Float3 axes_widget(const Projector& view, ImVec2 pointer, bool paint)
{
    const auto ends = endpoints(view);
    const float r = view.scale * .266F;
    const auto hit = axis_hit(ends, view.center, pointer, r);
    if (!paint)
        return hit;
    constexpr std::array<const char*, 6> labels{"X", "-X", "Y", "-Y", "Z", "-Z"};
    auto& draw = *ImGui::GetWindowDrawList();
    for (const auto& end : ends) {
        draw.AddLine(view.center, end.point, ink, r * .38F);
        draw.AddLine(view.center, end.point, colors[end.index / 2], r * .26F);
    }
    for (const auto& end : ends) {
        const auto color = colors[end.index / 2];
        const bool positive = end.index % 2 == 0;
        draw.AddCircleFilled(end.point, r + 1.5F, hit == end.direction ? accent : ink);
        draw.AddCircleFilled(end.point, r, positive ? color : IM_COL32(237, 242, 250, 255));
        if (hit == end.direction)
            draw.AddCircle(end.point, r + 1, accent, 0, 3.F);
        centered_text(draw, end.point, r * 1.19F, positive ? IM_COL32_WHITE : color,
                      labels[end.index]);
    }
    return hit;
}
} // namespace

OrbitOrientation standard_view(Float3 towards_eye) noexcept
{
    const float h = std::hypot(towards_eye.x, towards_eye.z);
    const float yaw = towards_eye.x == 0 ? (towards_eye.z < 0 ? 0.F : pi)
                                         : std::atan2(-towards_eye.x, -towards_eye.z);
    return {yaw, -std::atan2(towards_eye.y, h)};
}

static bool inside_snap_range(Float3 axis, Float3 snapped, float score, float best) noexcept
{
    return score > best || (axis == snapped && score > std::cos(11.F * pi / 180.F));
}

OrbitOrientation snap_view(OrbitOrientation free_pose, Float3& snapped) noexcept
{
    const auto eye = projector(free_pose, {}, 1).eye;
    float best = std::cos(7.F * pi / 180.F);
    Float3 candidate{};
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            for (int z = -1; z <= 1; ++z) {
                if (x * x + y * y + z * z == 0)
                    continue;
                const Float3 axis{static_cast<float>(x), static_cast<float>(y),
                                  static_cast<float>(z)};
                const float score = dot3(eye, axis) / std::sqrt(dot3(axis, axis));
                if (inside_snap_range(axis, snapped, score, best)) {
                    best = score;
                    candidate = axis;
                }
            }
    snapped = candidate;
    return candidate == Float3{} ? free_pose : standard_view(candidate);
}

Float3 orientation_geometry(OrientationWidget widget, OrbitOrientation pose, WidgetLayout bounds,
                            ImVec2 pointer, bool paint)
{
    const auto center = bounds.center;
    const float radius = bounds.radius;
    if (radius <= 0 || widget == OrientationWidget::off)
        return {};
    if (widget == OrientationWidget::axes)
        return axes_widget(projector(pose, center, radius * .76F), pointer, paint);
    const auto view = projector(pose, center, radius * .575F);
    const auto hit = cube_hit(view, pointer);
    if (paint)
        paint_cube(view, hit);
    return hit;
}
} // namespace elf3d::viewer
