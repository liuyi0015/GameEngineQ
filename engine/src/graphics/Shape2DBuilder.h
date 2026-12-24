//
// Created by XL0002 on 2026/8/25.
//

#ifndef GAMEENGINEQ_GEOMETRYBUILDER_H
#define GAMEENGINEQ_GEOMETRYBUILDER_H
#include <cmath>
#include <iostream>
#include <ostream>
#include <vector>

#include "glm/vec2.hpp"
#include "glm/vec3.hpp"

//直接存坐标的三角形
struct PointTriangle2D {
    glm::vec2 p1,p2,p3;
    bool contains(const glm::vec2& p)const {
        auto sign = [](const glm::vec2& p1, const glm::vec2& p2, const glm::vec2& p3){
            //叉积
            return (p1.x - p3.x)*(p2.y - p3.y) - (p2.x - p3.x)*(p1.y - p3.y);
        };
        bool b1 = sign(p,p1,p2) < 0.0f;
        bool b2 = sign(p,p2,p3) < 0.0f;
        bool b3 = sign(p,p3,p1) < 0.0f;
        return (b1==b2) && (b2==b3);
    }
    //面积
    [[nodiscard]] float area()const {
        return std::abs((p1.x*(p2.y-p3.y)+p2.x*(p3.y-p1.y)+p3.x*(p1.y-p2.y))/2.0f);
    }
};
struct CircleComponent {
    float radius;
    // 分段数，越多越平滑
    int segments;
};

struct RectComponent {
    float width;
    float height;
};
struct Shape2D {
    std::vector<glm::vec2> points;
    std::vector<glm::ivec3> indices;
};
class Shape2DBuilder{
public:
    // 在调用方模块内构造 STL 容器，避免跨 DLL 分配、释放堆内存。
    static Shape2D createCircle(glm::vec2 pivot,float radius,int segments) {
        Shape2D shape;
        shape.points.push_back(pivot);

        constexpr float kPi = 3.14159265358979323846f;
        const float tau = 2.0f * kPi;
        for (int i = 0; i < segments; ++i) {
            float angle = tau * static_cast<float>(i) / static_cast<float>(segments);
            float lx = std::cos(angle) * radius + pivot.x;
            float ly = std::sin(angle) * radius + pivot.y;
            shape.points.push_back({lx, ly});
        }

        for (int i = 0; i < segments; ++i) {
            int a = 0;
            int b = i + 1;
            int c = (i + 2 <= segments) ? (i + 2) : 1;
            shape.indices.push_back({a, b, c});
        }
        return shape;
    }

    static Shape2D createRect(glm::vec2 pivot,glm::vec2 size) {
        Shape2D shape;
        // 坐标系 y 轴向上
        glm::vec2 leftDown =  {-1,-1};
        glm::vec2 leftUp =    {-1, 1};
        glm::vec2 rightUp =   { 1, 1};
        glm::vec2 rightDown = { 1,-1};
        leftDown=leftDown*glm::vec2{size.x/2,size.y/2}+pivot;
        leftUp=leftUp*glm::vec2{size.x/2,size.y/2}+pivot;
        rightUp=rightUp*glm::vec2{size.x/2,size.y/2}+pivot;
        rightDown=rightDown*glm::vec2{size.x/2,size.y/2}+pivot;

        shape.points.push_back(leftUp);     // 0
        shape.points.push_back(rightUp);    // 1
        shape.points.push_back(rightDown);  // 2
        shape.points.push_back(leftDown);   // 3
        //顺时针
        shape.indices.push_back({0, 1, 2});//直角右上
        shape.indices.push_back({0, 2, 3});//直角左下

        return shape;
    }
};

#endif //GAMEENGINEQ_GEOMETRYBUILDER_H
