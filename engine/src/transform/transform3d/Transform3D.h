//
// Created by XL0002 on 2026/8/6.
//

#ifndef GAMEENGINE_TRANSFORM3DCOMPONENTS_H
#define GAMEENGINE_TRANSFORM3DCOMPONENTS_H
#include <iostream>
#include <optional>

#include "glm/vec3.hpp"
#include "../../ecs/Entity.h"

struct Transform3D {
    glm::vec3 position={0,0,0};
    glm::vec3 rotation={0,0,0};
    glm::vec3 scale={1,1,1};
    void print() const {
        std::cout << "Position: (" << position.x << ", " << position.y << ", " << position.z << "), "
                  << "Rotation: (" << rotation.x << ", " << rotation.y << ", " << rotation.z << "), "
                  << "Scale: (" << scale.x << ", " << scale.y << ", " << scale.z << ")" << std::endl;
    }
};
#endif //GAMEENGINE_TRANSFORM3DCOMPONENTS_H
