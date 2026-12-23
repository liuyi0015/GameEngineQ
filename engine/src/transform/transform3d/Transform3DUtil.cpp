//
// Created by XL0002 on 2026/9/16.
//

#include "Transform3DUtil.h"

#include <algorithm>
#include <cmath>

#include "glm/glm.hpp"

static glm::mat4 matScale(glm::vec3 scale) {
    glm::mat4 result=glm::mat4(
    scale.x,0,0,0,
    0,scale.y,0,0,
    0,0,scale.z,0,
    0,0,0,1
        );
    return result;
}
//弧度
glm::mat4 Transform3DUtil::matRotate(glm::vec3 angle) {
    float sinX=glm::sin(angle.x);
    float cosX=glm::cos(angle.x);
    // GLM 的标量构造参数按列填写，shader 中统一使用 matrix * columnVector。
    glm::mat4 resultX=glm::mat4(
        1,0,0,0,
        0,cosX,sinX,0,
        0,-sinX,cosX,0,
        0,0,0,1
        );
    //y轴有负号，和左右手系无关，是z->x变换写在x->z矩阵的效果
    float sinY=glm::sin(angle.y);
    float cosY=glm::cos(angle.y);
    glm::mat4 resultY=glm::mat4(
        cosY,0,-sinY,0,
        0,1,0,0,
        sinY,0,cosY,0,
        0,0,0,1
        );
    float sinZ=glm::sin(angle.z);
    float cosZ=glm::cos(angle.z);
    glm::mat4 resultZ=glm::mat4(
        cosZ,sinZ,0,0,
        -sinZ,cosZ,0,0,
        0,0,1,0,
        0,0,0,1
        );
    glm::mat4 result=resultZ*resultY*resultX;
    return result;
}
static glm::mat4 matTranslate(glm::vec3 translate) {
    glm::mat4 result=glm::mat4(
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        translate.x,translate.y,translate.z,1
        );
    return result;
}
//默认原始朝正前方-z，上就是+y
glm::mat4 Transform3DUtil::matCamera(const Transform3D &transform) {
    //世界空间转换为相机空间，平移和旋转，求的相机变换的逆，所以乘顺序相反
    glm::mat4 translate=matTranslate(-transform.position);
    float rx=glm::radians(transform.rotation.x);
    float ry=glm::radians(transform.rotation.y);
    float rz=glm::radians(transform.rotation.z);
    //逆矩阵就是转置矩阵，因为旋转矩阵是正交矩阵
    glm::mat4 rotate=glm::transpose(matRotate(glm::vec3(rx, ry, rz)));
    return rotate*translate;
}
// 右手系，相机看向 -z；fovY 使用角度制，NDC 深度范围为 [-1, 1]。
glm::mat4 Transform3DUtil::matProject(float fovY,float aspect, float n, float f) {
    const float tanHalfFov=glm::tan(glm::radians(fovY)*0.5f);
    glm::mat4 result(0.0f);
    result[0][0]=1.0f/(aspect*tanHalfFov);
    result[1][1]=1.0f/tanHalfFov;
    result[2][2]=(f+n)/(n-f);
    result[2][3]=-1.0f;
    result[3][2]=(2.0f*f*n)/(n-f);
    return result;
}
glm::mat4 Transform3DUtil::matViewport(float W, float H) {
    //注意缩放H的负号，表示y轴反向
    glm::mat4 result=glm::mat4(
        W/2,0,0,0,
        0,-H/2,0,0,
        0,0,1,0,
        W/2,H/2,0,1
        );
    return result;
}
glm::mat4 Transform3DUtil::transformToMatrix(Transform3D transform) {
    glm::mat4 scaleMat=matScale(transform.scale);
    glm::mat4 rotMat=matRotate(glm::radians(transform.rotation));
    glm::mat4 transMat=matTranslate(transform.position);
    //从右往左应用是列向量约定，v在最右边，所以是trs
    return transMat*rotMat*scaleMat;
}
Transform3D Transform3DUtil::matrixToTransform(glm::mat4 matrix) {
    Transform3D result;
    // GLM 中 matrix[column][row]，平移位于第 4 列。
    result.position = glm::vec3(matrix[3]);

    glm::vec3 xAxis = glm::vec3(matrix[0]);
    glm::vec3 yAxis = glm::vec3(matrix[1]);
    glm::vec3 zAxis = glm::vec3(matrix[2]);

    result.scale.x = glm::length(xAxis);
    result.scale.y = glm::length(yAxis);
    result.scale.z = glm::length(zAxis);

    if (result.scale.x > 1e-6f) xAxis /= result.scale.x;
    if (result.scale.y > 1e-6f) yAxis /= result.scale.y;
    if (result.scale.z > 1e-6f) zAxis /= result.scale.z;

    // 与 Rz * Ry * Rx 对应；万向锁附近取 y = ±90° 的稳定分支。
    result.rotation.y = glm::degrees(std::asin(std::clamp(-xAxis.z,-1.0f,1.0f)));
    if (std::abs(xAxis.z) < 0.999999f) {
        result.rotation.x = glm::degrees(std::atan2(yAxis.z,zAxis.z));
        result.rotation.z = glm::degrees(std::atan2(xAxis.y,xAxis.x));
    }else {
        result.rotation.x = glm::degrees(std::atan2(-zAxis.y,yAxis.y));
        result.rotation.z = 0.0f;
    }

    return result;
}

glm::mat4 Transform3DUtil::getReverseTransformToMatrix(const Transform3D &transform) {
    // (T * R * S)^-1 = S^-1 * R^-1 * T^-1；直接求逆可避免角度单位和旋转顺序错误。
    return glm::inverse(transformToMatrix(transform));
}

