#pragma once
#include <elf3d/scene.h>
namespace elf3d {
class Engine;
class Scene;
class Viewport;
} // namespace elf3d
[[nodiscard]] int verify_foreign_state_preserved(elf3d::Engine& engine, const elf3d::Scene& scene,
                                                 elf3d::Viewport& viewport, elf3d::EntityId camera);
