#ifndef GAMEENGINEQ_RENDER3DMATH_H
#define GAMEENGINEQ_RENDER3DMATH_H

#include <cmath>
#include <stdexcept>

#include "glm/ext/matrix_clip_space.hpp"
#include "glm/mat4x4.hpp"
#include "glm/trigonometric.hpp"

// SDL GPU 深度范围为 [0,1]。Reverse-Z 将近裁剪面映射到 1、远裁剪面映射到 0，
// 配合 D32_FLOAT、GREATER 和 clear_depth=0，避免传统投影在远距离薄层表面上竞争深度。
inline glm::mat4 makeReverseZPerspective(
    float fovYDegrees, float aspect, float nearZ, float farZ) {
    if (!std::isfinite(fovYDegrees) || fovYDegrees <= 0.0f || fovYDegrees >= 179.0f ||
        !std::isfinite(aspect) || aspect <= 0.0f ||
        !std::isfinite(nearZ) || !std::isfinite(farZ) || nearZ <= 0.0f || farZ <= nearZ) {
        throw std::invalid_argument("Reverse-Z 投影要求有效视场角、宽高比及 0 < nearZ < farZ");
    }
    glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(fovYDegrees), aspect, nearZ, farZ);
    projection[2][2] = nearZ / (farZ - nearZ);
    projection[3][2] = farZ * nearZ / (farZ - nearZ);
    return projection;
}

#endif // GAMEENGINEQ_RENDER3DMATH_H
