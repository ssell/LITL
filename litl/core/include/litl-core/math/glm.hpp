#ifndef LITL_MATH_GLM_H__
#define LITL_MATH_GLM_H__

// The glm settings are compile definitions of the litl-core target. Do not define them in code, see litl/core/CMakeLists.txt.
#if !defined(GLM_FORCE_RADIANS) || !defined(GLM_FORCE_DEPTH_ZERO_TO_ONE) || !defined(GLM_FORCE_LEFT_HANDED) || !defined(GLM_ENABLE_EXPERIMENTAL)
#error "The glm settings are missing. Link against the litl-core target."
#endif

#include <glm/glm.hpp>

#endif