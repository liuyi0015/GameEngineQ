//
// Created by XL0002 on 2026/9/16.
//

#ifndef GAMEENGINEQ_TRANSFORM3DUTIL_H
#define GAMEENGINEQ_TRANSFORM3DUTIL_H
#include "Transform3D.h"
#include "glm/fwd.hpp"
#include "glm/detail/type_mat4x4.hpp"


class Transform3DUtil {
public:
    static glm::mat4 matRotate(glm::vec3 angle);
    static glm::mat4 matCamera(const Transform3D &transform);
    //垂直视场角（角度制），屏幕宽高比，近裁剪面距离，远裁剪面距离
    static glm::mat4 matProject(float fovY,float aspect, float nearZ, float farZ);
    static glm::mat4 matViewport(float W, float H);
    static glm::mat4 transformToMatrix(Transform3D worldTransform);
    static Transform3D matrixToTransform(glm::mat4 matrix) ;
    static glm::mat4 getReverseTransformToMatrix(const Transform3D & transform);
};


#endif //GAMEENGINEQ_TRANSFORM3DUTIL_H
