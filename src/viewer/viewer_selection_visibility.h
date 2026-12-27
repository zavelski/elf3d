#pragma once
#include <elf3d/core/result.h>
#include <elf3d/scene.h>
#include <span>

namespace elf3d {
class Viewport;
}
namespace elf3d::viewer {
// Command-time admission ignores the previous isolation subset, but preserves
// local object and primitive masks. No visibility mutation occurs here.
[[nodiscard]] Result<void> validate_object_isolation(const Scene& scene, const Viewport& viewport,
                                                     std::span<const EntityId> roots);
[[nodiscard]] Result<void>
validate_primitive_isolation(const Scene& scene, const Viewport& viewport,
                             std::span<const PrimitiveInstance> instances);
} // namespace elf3d::viewer
