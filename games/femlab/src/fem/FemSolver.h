#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <glm/ext/matrix_double3x3.hpp>
#include <glm/ext/vector_double3.hpp>

namespace fem {

struct MaterialPreset {
    std::string name;
    double youngModulus = 20.0e6;
    double poissonRatio = 0.45;
    double density = 1100.0;
};

struct BeamDesc {
    glm::dvec3 size{3.0, 0.6, 0.6};
    int nx = 8;
    int ny = 3;
    int nz = 3;
    MaterialPreset material{};
};

struct TetraElement {
    std::array<int, 4> nodes{};
    double volume = 0.0;
    std::array<glm::dvec3, 4> gradients{};
    double vonMises = 0.0;
};

struct SurfaceTriangle {
    glm::ivec3 nodes{0};
};

class Solver {
public:
    void buildBeam(const BeamDesc& desc);
    void reset();
    void step(double dt);

    void setGravity(const glm::dvec3& acceleration) { gravity = acceleration; }
    void setNodeForce(int node, const glm::dvec3& force);
    void clearNodeForces();
    void setGrab(int node, const glm::dvec3& target);
    void clearGrab();
    void setMaterial(const MaterialPreset& preset);

    [[nodiscard]] const std::vector<glm::dvec3>& restPositions() const { return rest; }
    [[nodiscard]] const std::vector<glm::dvec3>& positions() const { return position; }
    [[nodiscard]] const std::vector<double>& masses() const { return mass; }
    [[nodiscard]] const std::vector<TetraElement>& elements() const { return elements_; }
    [[nodiscard]] const std::vector<SurfaceTriangle>& surface() const { return surface_; }
    [[nodiscard]] const std::vector<bool>& fixedNodes() const { return fixed; }
    [[nodiscard]] const MaterialPreset& material() const { return material_; }
    [[nodiscard]] glm::dvec3 gravityAcceleration() const { return gravity; }
    [[nodiscard]] std::optional<int> grabbedNode() const { return grabNode; }
    [[nodiscard]] glm::dvec3 grabTarget() const { return grabTarget_; }
    [[nodiscard]] double maxVonMises() const { return maxVonMises_; }
    [[nodiscard]] double maxDisplacement() const;
    [[nodiscard]] double kineticEnergy() const;
    [[nodiscard]] double elasticEnergy() const;
    [[nodiscard]] double residual() const { return relativeResidual; }
    [[nodiscard]] int solverIterations() const { return cgIterations; }
    [[nodiscard]] double lastSolveMilliseconds() const { return solveMilliseconds; }
    [[nodiscard]] std::size_t stepCount() const { return steps; }
    [[nodiscard]] bool finite() const;

private:
    std::vector<glm::dvec3> rest;
    std::vector<glm::dvec3> position;
    std::vector<glm::dvec3> velocity;
    std::vector<glm::dvec3> externalForce;
    std::vector<double> mass;
    std::vector<double> stiffnessDiagonal;
    std::vector<bool> fixed;
    std::vector<TetraElement> elements_;
    std::vector<SurfaceTriangle> surface_;

    MaterialPreset material_;
    double lambda = 0.0;
    double mu = 0.0;
    double massDamping = 1.4;
    glm::dvec3 gravity{0.0, -9.81, 0.0};

    std::optional<int> grabNode;
    glm::dvec3 grabTarget_{0.0};
    double maxVonMises_ = 0.0;
    double relativeResidual = 0.0;
    int cgIterations = 0;
    double solveMilliseconds = 0.0;
    std::size_t steps = 0;

    std::vector<int> freeDofs;
    std::vector<double> assembledMatrix;
    std::vector<double> cholesky;
    bool factorValid = false;
    double factoredDt = -1.0;
    int factoredGrabNode = -2;

    void rebuildMassAndDiagonal();
    void extractSurface();
    glm::dmat3 stress(const TetraElement& element,
                      const std::vector<glm::dvec3>& displacement) const;
    void accumulateResponse(const std::vector<glm::dvec3>& displacement,
                            std::vector<glm::dvec3>& output,
                            double sign,
                            bool updateStress);
    void applyStiffness(const std::vector<double>& input, std::vector<double>& output) const;
    void prepareSystem(double dt);
};

[[nodiscard]] const std::array<MaterialPreset, 3>& materialPresets();
[[nodiscard]] double vonMises(const glm::dmat3& stress);

} // namespace fem
