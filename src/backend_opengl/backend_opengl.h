#pragma once

#include <elf3d/core/result.h>
#include <elf3d/graphics.h>

#include <elf3d/core/diagnostics.h>
#include <graphics/graphics.h>
#include <memory>

namespace elf3d::backend::opengl {

using GraphicsProcedure = void (*)();
using GraphicsProcedureLoader = GraphicsProcedure (*)(const char* name) noexcept;

struct DeviceOptions {
    GraphicsProcedureLoader load_procedure = nullptr;
    bool force_d24_depth_buffer = false;
};

[[nodiscard]] Result<std::unique_ptr<graphics::Device>>
create_device(const DeviceOptions& options) noexcept;

} // namespace elf3d::backend::opengl
