#include "fem/FemCheck.h"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <vector>

#include "fem/FemSolver.h"

int runFemNumericCheck() {
    fem::BeamDesc desc;
    desc.material = fem::materialPresets()[1];
    fem::Solver solver;
    std::cout << "FemLab check: building beam..." << std::endl;
    solver.buildBeam(desc);
    std::cout << "FemLab check: beam ready, stepping..." << std::endl;
    solver.setGravity(glm::dvec3(0.0));
    std::vector<int> tip;
    for (std::size_t i = 0; i < solver.restPositions().size(); ++i) {
        if (solver.restPositions()[i].x > desc.size.x - 1.0e-9) tip.push_back(static_cast<int>(i));
    }
    constexpr double force = 2.0e6;
    for (const int node : tip) solver.setNodeForce(node, {0, -force / tip.size(), 0});
    for (int step = 0; step < 180; ++step) {
        solver.step(1.0 / 60.0);
        if (step % 10 == 0) {
            std::cout << "  step " << step << ", direct residual " << solver.residual() << ", "
                      << solver.lastSolveMilliseconds() << " ms" << std::endl;
        }
        if (!solver.finite()) {
            std::cout << "  non-finite state at step " << step << std::endl;
            break;
        }
    }

    double tipY = 0.0;
    for (const int node : tip) tipY += solver.positions()[node].y - solver.restPositions()[node].y;
    tipY /= tip.size();
    const double secondMoment = desc.size.z * std::pow(desc.size.y, 3) / 12.0;
    const double analytical = -force * std::pow(desc.size.x, 3) /
        (3.0 * desc.material.youngModulus * secondMoment);
    const double ratio = tipY / analytical;
    bool fixedValid = true;
    for (std::size_t i = 0; i < solver.restPositions().size(); ++i) {
        if (solver.fixedNodes()[i] && glm::length(solver.positions()[i] - solver.restPositions()[i]) > 1.0e-12) {
            fixedValid = false;
        }
    }
    const bool valid = solver.finite() && fixedValid && tipY < 0.0 && ratio > 0.02 && ratio < 2.0
                     && solver.residual() < 1.0e-4;
    std::cout << std::fixed << std::setprecision(6)
              << "FemLab numeric check\n"
              << "  nodes: " << solver.restPositions().size() << "\n"
              << "  tetrahedra: " << solver.elements().size() << "\n"
              << "  tip displacement: " << tipY * 1000.0 << " mm\n"
              << "  Euler-Bernoulli reference: " << analytical * 1000.0 << " mm\n"
              << "  FEM / beam-theory ratio: " << ratio << "\n"
              << "  elastic energy: " << solver.elasticEnergy() << " J\n"
              << "  direct residual: " << std::scientific << solver.residual() << "\n"
              << "  result: " << (valid ? "PASS" : "FAIL") << "\n";
    return valid ? 0 : 2;
}
