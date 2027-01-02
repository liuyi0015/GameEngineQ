#pragma once

#include <glm/ext/vector_double3.hpp>

#include "fem/FemSolver.h"

namespace fem {

// 离线算例的全部条件：修改这里并重新编译即可更换工况。
struct CaseConditions {
    BeamDesc beam{};
    glm::dvec3 gravity{0.0, 0.0, 0.0};
    glm::dvec3 totalTipForce{0.0, 0.0, 0.0};
    double timeStep = 1.0 / 60.0;
    int steps = 180;
    bool wireframe = false;
    bool displacementColor = false;
};

inline CaseConditions makeCantileverCase() {
    CaseConditions conditions;
    conditions.beam.size = {3.0, 0.6, 0.6};
    conditions.beam.nx = 8;
    conditions.beam.ny = 3;
    conditions.beam.nz = 3;
    conditions.beam.material = materialPresets()[1]; // Polymer
    conditions.gravity = {0.0, 0.0, 0.0};
    conditions.totalTipForce = {0.0, -2.0e6, 0.0}; // x=max 端面合力，单位 N
    conditions.timeStep = 1.0 / 60.0;
    conditions.steps = 180;
    return conditions;
}

} // namespace fem
