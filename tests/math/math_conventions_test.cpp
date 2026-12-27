#include <elf3d/core/result.h>
#include <math/glm_helpers.h>

#include <array>
#include <cmath>
#include <math/math.h>

namespace {

bool nearly_equal(float left, float right) noexcept
{
    return std::abs(left - right) <= 0.0001F;
}

[[nodiscard]] int verify_basic_conventions()
{
    const elf3d::Float2 public_value{2.0F, -3.5F};
    const elf3d::math::Vector2 vector = elf3d::math::to_vector(public_value);
    if (vector.x != 2.0F || vector.y != -3.5F || elf3d::math::to_float2(vector) != public_value) {
        return 1;
    }

    const elf3d::Color4 color{0.1F, 0.2F, 0.3F, 0.4F};

    if (elf3d::math::to_color4(elf3d::math::to_vector(color)) != color) {
        return 2;
    }

    const elf3d::math::Vector3 right =
        glm::cross(elf3d::math::Vector3{1.0F, 0.0F, 0.0F}, elf3d::math::Vector3{0.0F, 1.0F, 0.0F});
    if (right != elf3d::math::Vector3{0.0F, 0.0F, 1.0F}) {
        return 3;
    }

    elf3d::math::Matrix4 column_major{1.0F};
    column_major[0][1] = 2.0F;

    column_major[1][0] = 3.0F;
    const float* storage = glm::value_ptr(column_major);
    if (storage[1] != 2.0F || storage[4] != 3.0F) {
        return 4;
    }
    return 0;
}

[[nodiscard]] int verify_world_composition()
{
    const elf3d::math::Matrix4 parent =
        glm::translate(elf3d::math::Matrix4{1.0F}, elf3d::math::Vector3{10.0F, 0.0F, 0.0F});
    const elf3d::math::Matrix4 local =
        glm::translate(elf3d::math::Matrix4{1.0F}, elf3d::math::Vector3{0.0F, 2.0F, 0.0F});
    const elf3d::math::Matrix4 world = elf3d::math::to_matrix(elf3d::math::compose_world(
        elf3d::math::to_float4x4(parent), elf3d::math::to_float4x4(local)));
    const elf3d::math::Vector4 transformed = world * elf3d::math::Vector4{0.0F, 0.0F, 0.0F, 1.0F};
    if (!nearly_equal(transformed.x, 10.0F) || !nearly_equal(transformed.y, 2.0F) ||
        !nearly_equal(transformed.z, 0.0F) || !nearly_equal(transformed.w, 1.0F)) {
        return 5;
    }
    return 0;
}

[[nodiscard]] int verify_rotation_transform()
{
    elf3d::Transform rotated_transform;
    rotated_transform.rotation =
        elf3d::Quaternion{0.0F, std::sin(0.7853981634F), 0.0F, std::cos(0.7853981634F)};
    const elf3d::math::Vector4 rotated =
        elf3d::math::to_matrix(elf3d::math::transform_matrix(rotated_transform)) *
        elf3d::math::Vector4{0.0F, 0.0F, -1.0F, 0.0F};
    if (!nearly_equal(rotated.x, -1.0F) || !nearly_equal(rotated.y, 0.0F) ||
        !nearly_equal(rotated.z, 0.0F)) {
        return 6;
    }
    return 0;
}

[[nodiscard]] int verify_camera_view()
{
    elf3d::Transform camera_transform;
    camera_transform.translation = {0.0F, 0.0F, 3.0F};
    camera_transform.scale = {2.0F, 3.0F, 4.0F};
    const elf3d::Result<elf3d::Float4x4> view =
        elf3d::math::camera_view_matrix(elf3d::math::transform_matrix(camera_transform));
    if (!view) {
        return 7;
    }

    const elf3d::math::Matrix4 native_view = elf3d::math::to_matrix(view.value());
    const elf3d::math::Vector4 camera_space_origin =
        native_view * elf3d::math::Vector4{0.0F, 0.0F, 0.0F, 1.0F};
    if (!nearly_equal(camera_space_origin.x, 0.0F) || !nearly_equal(camera_space_origin.y, 0.0F) ||
        !nearly_equal(camera_space_origin.z, -3.0F)) {
        return 8;
    }
    return 0;
}

[[nodiscard]] int verify_perspective_projection()
{
    const elf3d::Result<elf3d::Float4x4> projection =
        elf3d::math::perspective_matrix(1.5707963268F, 1.0F, 1.0F, 10.0F);
    if (!projection) {
        return 9;
    }

    const elf3d::math::Matrix4 native_projection = elf3d::math::to_matrix(projection.value());
    if (!nearly_equal(native_projection[0][0], 1.0F) ||
        !nearly_equal(native_projection[1][1], 1.0F) ||
        !nearly_equal(native_projection[2][3], -1.0F)) {
        return 9;
    }

    const elf3d::math::Vector4 near_clip =
        native_projection * elf3d::math::Vector4{0.0F, 0.0F, -1.0F, 1.0F};
    const elf3d::math::Vector4 far_clip =
        native_projection * elf3d::math::Vector4{0.0F, 0.0F, -10.0F, 1.0F};
    if (!nearly_equal(near_clip.z / near_clip.w, -1.0F) ||
        !nearly_equal(far_clip.z / far_clip.w, 1.0F)) {
        return 10;
    }
    return 0;
}

[[nodiscard]] int verify_normal_matrix_and_orientation()
{
    elf3d::Transform scaled_transform;
    scaled_transform.scale = {2.0F, 4.0F, 5.0F};
    const elf3d::Result<elf3d::math::Matrix3x3> normals =
        elf3d::math::normal_matrix(elf3d::math::transform_matrix(scaled_transform));
    if (!normals || !nearly_equal(normals.value()[0], 0.5F) ||
        !nearly_equal(normals.value()[4], 0.25F) || !nearly_equal(normals.value()[8], 0.2F)) {
        return 11;
    }

    const elf3d::Result<bool> positive_orientation =
        elf3d::math::orientation_reversed(elf3d::math::transform_matrix(scaled_transform));
    scaled_transform.scale.x = -2.0F;
    const elf3d::Result<bool> reversed_orientation =
        elf3d::math::orientation_reversed(elf3d::math::transform_matrix(scaled_transform));
    if (!positive_orientation || positive_orientation.value() || !reversed_orientation ||
        !reversed_orientation.value()) {
        return 12;
    }
    return 0;
}

[[nodiscard]] int verify_unprojection()
{
    elf3d::Transform camera_transform;
    camera_transform.translation = {0.0F, 0.0F, 3.0F};
    camera_transform.scale = {2.0F, 3.0F, 4.0F};
    const elf3d::Result<elf3d::Float4x4> view =
        elf3d::math::camera_view_matrix(elf3d::math::transform_matrix(camera_transform));
    const elf3d::Result<elf3d::Float4x4> projection =
        elf3d::math::perspective_matrix(1.5707963268F, 1.0F, 1.0F, 10.0F);
    if (!view || !projection) {
        return 13;
    }

    const elf3d::Result<elf3d::Float3> near_center = elf3d::math::unproject_viewport_point(
        view.value(), projection.value(), {1, 1}, {0.0F, 0.0F}, 0.0F);
    const elf3d::Result<elf3d::Float3> far_center = elf3d::math::unproject_viewport_point(
        view.value(), projection.value(), {1, 1}, {0.0F, 0.0F}, 1.0F);
    if (!near_center || !far_center || !nearly_equal(near_center.value().x, 0.0F) ||
        !nearly_equal(near_center.value().y, 0.0F) || !nearly_equal(near_center.value().z, 2.0F) ||
        !nearly_equal(far_center.value().z, -7.0F) ||
        !nearly_equal(elf3d::math::distance(near_center.value(), far_center.value()), 9.0F)) {
        return 13;
    }
    return 0;
}

[[nodiscard]] int verify_reversed_projection()
{
    using namespace elf3d;
    constexpr float near_plane = 0.00001F;
    constexpr float far_plane = 1000000000.0F;
    constexpr auto reversed = math::DepthConvention::reversed;
    const auto projection = math::perspective_matrix(1.0F, 1.0F, near_plane, far_plane, reversed);
    if (!projection)
        return 36;
    const auto matrix = math::to_matrix(projection.value());
    const auto clip_near = matrix * math::Vector4{0.0F, 0.0F, -near_plane, 1.0F};
    const auto clip_far = matrix * math::Vector4{0.0F, 0.0F, -far_plane, 1.0F};
    if (!nearly_equal(clip_near.z / clip_near.w, 1.0F) || clip_far.z / clip_far.w > 1e-8F)
        return 37;

    const float z = 50.0F;
    const auto clip = matrix * math::Vector4{0.0F, 0.0F, -z, 1.0F};
    const auto world = math::unproject_reversed_viewport_point(
        Float4x4{}, projection.value(), {1, 1}, {0.0F, 0.0F}, clip.z / clip.w);
    if (!world || std::abs(world.value().z + z) > 0.0001F)
        return 38;
    return 0;
}

[[nodiscard]] int verify_viewport_projection()
{
    elf3d::Transform camera_transform;
    camera_transform.translation = {0.0F, 0.0F, 3.0F};
    camera_transform.scale = {2.0F, 3.0F, 4.0F};
    const elf3d::Result<elf3d::Float4x4> view =
        elf3d::math::camera_view_matrix(elf3d::math::transform_matrix(camera_transform));
    const elf3d::Result<elf3d::Float4x4> projection =
        elf3d::math::perspective_matrix(1.5707963268F, 1.0F, 1.0F, 10.0F);
    if (!view || !projection) {
        return 14;
    }

    const elf3d::Result<elf3d::Float3> near_center = elf3d::math::unproject_viewport_point(
        view.value(), projection.value(), {1, 1}, {0.0F, 0.0F}, 0.0F);
    if (!near_center) {
        return 14;
    }

    const elf3d::Result<elf3d::math::ViewportProjection> projected_center =
        elf3d::math::project_world_to_viewport_point(view.value(), projection.value(), {1, 1},
                                                     near_center.value());
    if (!projected_center || projected_center.value().position_pixels != elf3d::Float2{} ||
        !nearly_equal(projected_center.value().depth, -1.0F) ||
        !projected_center.value().is_in_front || !projected_center.value().is_inside_viewport) {
        return 14;
    }
    return 0;
}

[[nodiscard]] int verify_small_affine_matrix()
{
    elf3d::Transform small_parent;
    small_parent.scale = {0.011111111F, 0.011111111F, 0.011111111F};
    elf3d::Transform small_child;
    small_child.scale = {0.11988433F, 0.11988433F, 0.11988433F};
    const elf3d::Float4x4 small_world = elf3d::math::compose_world(
        elf3d::math::transform_matrix(small_parent), elf3d::math::transform_matrix(small_child));
    const elf3d::Result<elf3d::math::Matrix3x3> small_normals =
        elf3d::math::normal_matrix(small_world);
    const elf3d::Result<bool> small_orientation = elf3d::math::orientation_reversed(small_world);
    const float combined_scale = small_parent.scale.x * small_child.scale.x;
    if (!elf3d::math::is_valid_affine_matrix(small_world) || !small_normals || !small_orientation ||
        small_orientation.value() ||
        !nearly_equal(small_normals.value()[0] * combined_scale, 1.0F) ||
        !nearly_equal(small_normals.value()[4] * combined_scale, 1.0F) ||
        !nearly_equal(small_normals.value()[8] * combined_scale, 1.0F)) {
        return 15;
    }
    return 0;
}

[[nodiscard]] int verify_singular_matrix()
{
    elf3d::Float4x4 singular;
    singular.elements[0] = 0.0F;
    if (elf3d::math::is_valid_affine_matrix(singular) || elf3d::math::normal_matrix(singular) ||
        elf3d::math::orientation_reversed(singular)) {
        return 16;
    }
    return 0;
}

[[nodiscard]] int verify_project_owned_boundary_operations()
{
    const elf3d::Float3 right = elf3d::math::cross({1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
    const elf3d::Quaternion rotation =
        elf3d::math::rotation_from_axis_angle(1.5707963268F, {0.0F, 1.0F, 0.0F});
    const elf3d::Float3 rotated = elf3d::math::rotate_vector(rotation, {0.0F, 0.0F, -1.0F});
    const elf3d::Float4x4 translated = elf3d::math::transform_matrix(
        elf3d::Transform{{4.0F, 2.0F, -1.0F}, {}, {1.0F, 1.0F, 1.0F}});
    const elf3d::Result<elf3d::Float4x4> inverse = elf3d::math::inverse_affine_matrix(translated);
    const elf3d::Float3 origin =
        inverse ? elf3d::math::transform_point(inverse.value(), {4.0F, 2.0F, -1.0F})
                : elf3d::Float3{};
    if (right != elf3d::Float3{0.0F, 0.0F, 1.0F} || !inverse || !nearly_equal(rotated.x, -1.0F) ||
        !nearly_equal(rotated.y, 0.0F) || !nearly_equal(rotated.z, 0.0F) ||
        !nearly_equal(origin.x, 0.0F) || !nearly_equal(origin.y, 0.0F) ||
        !nearly_equal(origin.z, 0.0F)) {
        return 17;
    }
    return 0;
}

} // namespace

int elf3d_math_conventions_test()
{
    const std::array<int, 12> results{{
        verify_basic_conventions(),
        verify_world_composition(),
        verify_rotation_transform(),
        verify_camera_view(),
        verify_perspective_projection(),
        verify_normal_matrix_and_orientation(),
        verify_unprojection(),
        verify_reversed_projection(),
        verify_viewport_projection(),
        verify_small_affine_matrix(),
        verify_singular_matrix(),
        verify_project_owned_boundary_operations(),
    }};
    for (const int result : results) {
        if (result != 0) {
            return result;
        }
    }
    return 0;
}
