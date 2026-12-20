#pragma once

#include "ShaderInterface.hpp"

namespace Engine::Render {
float srgbToLinear(float value) noexcept;

MaterialBlock packMaterials();
}
