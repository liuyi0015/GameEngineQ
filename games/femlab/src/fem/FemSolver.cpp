#include "fem/FemSolver.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <stdexcept>
#include <tuple>

namespace fem {
namespace {

double dotFree(const std::vector<double>& a, const std::vector<double>& b,
               const std::vector<bool>& fixed) {
    double result = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (!fixed[i / 3]) result += a[i] * b[i];
    }
    return result;
}

glm::dmat3 outer(const glm::dvec3& a, const glm::dvec3& b) {
    glm::dmat3 result(0.0);
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) {
            result[column][row] = a[row] * b[column];
        }
    }
    return result;
}

} // namespace

const std::array<MaterialPreset, 3>& materialPresets() {
    static const std::array<MaterialPreset, 3> presets{{
        {"Elastomer", 20.0e6, 0.45, 1100.0},
        {"Polymer", 2.0e9, 0.35, 1200.0},
        {"Aluminium", 70.0e9, 0.33, 2700.0},
    }};
    return presets;
}

double vonMises(const glm::dmat3& s) {
    const double mean = (s[0][0] + s[1][1] + s[2][2]) / 3.0;
    glm::dmat3 deviatoric = s;
    deviatoric[0][0] -= mean;
    deviatoric[1][1] -= mean;
    deviatoric[2][2] -= mean;
    double sum = 0.0;
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) {
            sum += deviatoric[column][row] * deviatoric[column][row];
        }
    }
    return std::sqrt(std::max(0.0, 1.5 * sum));
}

void Solver::buildBeam(const BeamDesc& desc) {
    if (desc.nx < 1 || desc.ny < 1 || desc.nz < 1) {
        throw std::invalid_argument("FemLab: beam resolution must be positive");
    }
    if (glm::any(glm::lessThanEqual(desc.size, glm::dvec3(0.0)))) {
        throw std::invalid_argument("FemLab: beam dimensions must be positive");
    }

    rest.clear();
    rest.reserve(static_cast<std::size_t>(desc.nx + 1) * (desc.ny + 1) * (desc.nz + 1));
    const double dx = desc.size.x / desc.nx;
    const double dy = desc.size.y / desc.ny;
    const double dz = desc.size.z / desc.nz;
    const auto index = [=](int x, int y, int z) {
        return x * (desc.ny + 1) * (desc.nz + 1) + y * (desc.nz + 1) + z;
    };
    for (int x = 0; x <= desc.nx; ++x) {
        for (int y = 0; y <= desc.ny; ++y) {
            for (int z = 0; z <= desc.nz; ++z) {
                rest.emplace_back(x * dx, y * dy - desc.size.y * 0.5,
                                  z * dz - desc.size.z * 0.5);
            }
        }
    }

    elements_.clear();
    const std::array<std::array<int, 4>, 6> tetrahedra{{
        {0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7},
        {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7},
    }};
    for (int x = 0; x < desc.nx; ++x) {
        for (int y = 0; y < desc.ny; ++y) {
            for (int z = 0; z < desc.nz; ++z) {
                const std::array<int, 8> cube{{
                    index(x, y, z), index(x + 1, y, z),
                    index(x, y + 1, z), index(x + 1, y + 1, z),
                    index(x, y, z + 1), index(x + 1, y, z + 1),
                    index(x, y + 1, z + 1), index(x + 1, y + 1, z + 1),
                }};
                for (auto connectivity : tetrahedra) {
                    TetraElement element;
                    element.nodes = {cube[connectivity[0]], cube[connectivity[1]],
                                     cube[connectivity[2]], cube[connectivity[3]]};
                    const glm::dvec3& x0 = rest[element.nodes[0]];
                    glm::dmat3 dm(rest[element.nodes[1]] - x0,
                                  rest[element.nodes[2]] - x0,
                                  rest[element.nodes[3]] - x0);
                    double determinant = glm::determinant(dm);
                    if (determinant < 0.0) {
                        std::swap(element.nodes[1], element.nodes[2]);
                        dm = glm::dmat3(rest[element.nodes[1]] - x0,
                                        rest[element.nodes[2]] - x0,
                                        rest[element.nodes[3]] - x0);
                        determinant = glm::determinant(dm);
                    }
                    if (determinant <= 1.0e-14) {
                        throw std::runtime_error("FemLab: degenerate tetrahedron in beam mesh");
                    }
                    element.volume = determinant / 6.0;
                    const glm::dmat3 inverse = glm::inverse(dm);
                    for (int local = 1; local < 4; ++local) {
                        element.gradients[local] = {
                            inverse[0][local - 1],
                            inverse[1][local - 1],
                            inverse[2][local - 1],
                        };
                    }
                    element.gradients[0] = -element.gradients[1]
                                         - element.gradients[2]
                                         - element.gradients[3];
                    elements_.push_back(element);
                }
            }
        }
    }

    fixed.assign(rest.size(), false);
    for (std::size_t i = 0; i < rest.size(); ++i) fixed[i] = rest[i].x < dx * 0.25;
    position = rest;
    velocity.assign(rest.size(), glm::dvec3(0.0));
    externalForce.assign(rest.size(), glm::dvec3(0.0));
    material_ = desc.material;
    setMaterial(desc.material);
    rebuildMassAndDiagonal(); // 首次构建 mass 为空，不能依赖 setMaterial 的非空条件触发装配。
    extractSurface();
    reset();
}

void Solver::setMaterial(const MaterialPreset& preset) {
    if (preset.youngModulus <= 0.0 || preset.density <= 0.0 ||
        preset.poissonRatio <= -1.0 || preset.poissonRatio >= 0.4999) {
        throw std::invalid_argument("FemLab: invalid isotropic material parameters");
    }
    material_ = preset;
    factorValid = false;
    mu = preset.youngModulus / (2.0 * (1.0 + preset.poissonRatio));
    lambda = preset.youngModulus * preset.poissonRatio /
             ((1.0 + preset.poissonRatio) * (1.0 - 2.0 * preset.poissonRatio));
    if (!mass.empty()) rebuildMassAndDiagonal();
}

void Solver::rebuildMassAndDiagonal() {
    mass.assign(rest.size(), 0.0);
    stiffnessDiagonal.assign(rest.size() * 3, 0.0);
    for (const TetraElement& element : elements_) {
        const double lumped = material_.density * element.volume * 0.25;
        for (int local = 0; local < 4; ++local) {
            const int node = element.nodes[local];
            mass[node] += lumped;
            const glm::dvec3& g = element.gradients[local];
            const double g2 = glm::dot(g, g);
            for (int axis = 0; axis < 3; ++axis) {
                const double diagonal = (lambda + 2.0 * mu) * g[axis] * g[axis]
                                      + mu * (g2 - g[axis] * g[axis]);
                stiffnessDiagonal[node * 3 + axis] += element.volume * diagonal;
            }
        }
    }
}

void Solver::extractSurface() {
    struct Face {
        std::array<int, 3> sorted{};
        glm::ivec3 oriented{0};
        int count = 0;
    };
    std::map<std::array<int, 3>, Face> faces;
    const std::array<std::array<int, 3>, 4> localFaces{{
        {0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3},
    }};
    for (const TetraElement& element : elements_) {
        for (const auto& local : localFaces) {
            glm::ivec3 oriented(element.nodes[local[0]], element.nodes[local[1]],
                                element.nodes[local[2]]);
            std::array<int, 3> key{oriented.x, oriented.y, oriented.z};
            std::sort(key.begin(), key.end());
            auto& face = faces[key];
            face.sorted = key;
            face.oriented = oriented;
            ++face.count;
        }
    }
    surface_.clear();
    for (const auto& [key, face] : faces) {
        (void)key;
        if (face.count == 1) surface_.push_back({face.oriented});
    }
}

void Solver::reset() {
    position = rest;
    std::fill(velocity.begin(), velocity.end(), glm::dvec3(0.0));
    clearNodeForces();
    clearGrab();
    maxVonMises_ = 0.0;
    relativeResidual = 0.0;
    cgIterations = 0;
    solveMilliseconds = 0.0;
    steps = 0;
    for (TetraElement& element : elements_) element.vonMises = 0.0;
}

void Solver::setNodeForce(int node, const glm::dvec3& force) {
    if (node < 0 || static_cast<std::size_t>(node) >= externalForce.size()) return;
    externalForce[node] = force;
}

void Solver::clearNodeForces() {
    std::fill(externalForce.begin(), externalForce.end(), glm::dvec3(0.0));
}

void Solver::setGrab(int node, const glm::dvec3& target) {
    if (node < 0 || static_cast<std::size_t>(node) >= position.size() || fixed[node]) return;
    if (grabNode != node) factorValid = false;
    grabNode = node;
    grabTarget_ = target;
}

void Solver::clearGrab() {
    if (grabNode) factorValid = false;
    grabNode.reset();
}

glm::dmat3 Solver::stress(const TetraElement& element,
                          const std::vector<glm::dvec3>& displacement) const {
    glm::dmat3 gradient(0.0);
    for (int local = 0; local < 4; ++local) {
        gradient += outer(displacement[element.nodes[local]], element.gradients[local]);
    }
    glm::dmat3 strain = (gradient + glm::transpose(gradient)) * 0.5;
    const double trace = strain[0][0] + strain[1][1] + strain[2][2];
    glm::dmat3 result = strain * (2.0 * mu);
    result[0][0] += lambda * trace;
    result[1][1] += lambda * trace;
    result[2][2] += lambda * trace;
    return result;
}

void Solver::accumulateResponse(const std::vector<glm::dvec3>& displacement,
                                std::vector<glm::dvec3>& output,
                                double sign,
                                bool updateStress) {
    std::fill(output.begin(), output.end(), glm::dvec3(0.0));
    maxVonMises_ = 0.0;
    for (TetraElement& element : elements_) {
        const glm::dmat3 s = stress(element, displacement);
        if (updateStress) {
            element.vonMises = vonMises(s);
            maxVonMises_ = std::max(maxVonMises_, element.vonMises);
        }
        for (int local = 0; local < 4; ++local) {
            output[element.nodes[local]] += sign * element.volume
                                          * (s * element.gradients[local]);
        }
    }
}

void Solver::applyStiffness(const std::vector<double>& input,
                            std::vector<double>& output) const {
    std::vector<glm::dvec3> field(rest.size(), glm::dvec3(0.0));
    for (std::size_t node = 0; node < rest.size(); ++node) {
        if (fixed[node]) continue;
        field[node] = {input[node * 3], input[node * 3 + 1], input[node * 3 + 2]};
    }
    for (const TetraElement& element : elements_) {
        const glm::dmat3 s = stress(element, field);
        for (int local = 0; local < 4; ++local) {
            const int node = element.nodes[local];
            if (fixed[node]) continue;
            const glm::dvec3 value = element.volume * (s * element.gradients[local]);
            output[node * 3] += value.x;
            output[node * 3 + 1] += value.y;
            output[node * 3 + 2] += value.z;
        }
    }
}

void Solver::prepareSystem(double dt) {
    const int grabId = grabNode.value_or(-1);
    if (factorValid && factoredDt == dt && factoredGrabNode == grabId) return;

    const std::size_t globalCount = rest.size() * 3;
    std::vector<int> globalToFree(globalCount, -1);
    freeDofs.clear();
    for (std::size_t node = 0; node < rest.size(); ++node) {
        if (fixed[node]) continue;
        for (int axis = 0; axis < 3; ++axis) {
            const int global = static_cast<int>(node * 3 + axis);
            globalToFree[global] = static_cast<int>(freeDofs.size());
            freeDofs.push_back(global);
        }
    }
    const std::size_t count = freeDofs.size();
    assembledMatrix.assign(count * count, 0.0);
    std::vector<double> input(globalCount, 0.0);
    std::vector<double> stiffness(globalCount, 0.0);

    double grabK = 0.0;
    double grabD = 0.0;
    if (grabNode) {
        grabK = material_.youngModulus * 0.12;
        grabD = 2.0 * std::sqrt(grabK * std::max(1.0e-12, mass[*grabNode]));
    }

    for (std::size_t column = 0; column < count; ++column) {
        std::fill(input.begin(), input.end(), 0.0);
        input[freeDofs[column]] = 1.0;
        std::fill(stiffness.begin(), stiffness.end(), 0.0);
        applyStiffness(input, stiffness);
        const int columnNode = freeDofs[column] / 3;
        for (std::size_t row = 0; row < count; ++row) {
            double value = dt * dt * stiffness[freeDofs[row]];
            if (row == column) {
                value += mass[columnNode] * (1.0 + dt * massDamping);
                if (grabNode && columnNode == *grabNode) value += dt * dt * grabK + dt * grabD;
            }
            assembledMatrix[row * count + column] = value;
        }
    }
    // 消除逐个基向量装配带来的末位非对称舍入。
    for (std::size_t row = 0; row < count; ++row) {
        for (std::size_t column = row + 1; column < count; ++column) {
            const double value = 0.5 * (assembledMatrix[row * count + column]
                                      + assembledMatrix[column * count + row]);
            assembledMatrix[row * count + column] = value;
            assembledMatrix[column * count + row] = value;
        }
    }

    cholesky = assembledMatrix;
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = 0; j <= i; ++j) {
            double value = cholesky[i * count + j];
            for (std::size_t k = 0; k < j; ++k) {
                value -= cholesky[i * count + k] * cholesky[j * count + k];
            }
            if (i == j) {
                if (!(value > 0.0) || !std::isfinite(value)) {
                    throw std::runtime_error("FemLab: implicit system is not positive definite");
                }
                cholesky[i * count + j] = std::sqrt(value);
            } else {
                cholesky[i * count + j] = value / cholesky[j * count + j];
            }
        }
    }
    factorValid = true;
    factoredDt = dt;
    factoredGrabNode = grabId;
}

void Solver::step(double dt) {
    if (dt <= 0.0 || rest.empty()) return;
    const auto start = std::chrono::steady_clock::now();
    std::vector<glm::dvec3> displacement(rest.size());
    for (std::size_t i = 0; i < rest.size(); ++i) displacement[i] = position[i] - rest[i];
    std::vector<glm::dvec3> internal(rest.size());
    accumulateResponse(displacement, internal, -1.0, true);
    prepareSystem(dt);

    const std::size_t count = freeDofs.size();
    std::vector<double> rhs(count, 0.0);
    for (std::size_t local = 0; local < count; ++local) {
        const int global = freeDofs[local];
        const int node = global / 3;
        const int axis = global % 3;
        const glm::dvec3 force = externalForce[node] + mass[node] * gravity
                               + internal[node] - massDamping * mass[node] * velocity[node];
        rhs[local] = mass[node] * velocity[node][axis] + dt * force[axis];
        if (grabNode && node == *grabNode) {
            rhs[local] += dt * (material_.youngModulus * 0.12)
                        * (grabTarget_ - position[node])[axis];
        }
    }

    std::vector<double> solution(count, 0.0);
    for (std::size_t i = 0; i < count; ++i) {
        double value = rhs[i];
        for (std::size_t k = 0; k < i; ++k) value -= cholesky[i * count + k] * solution[k];
        solution[i] = value / cholesky[i * count + i];
    }
    for (std::size_t ii = 0; ii < count; ++ii) {
        const std::size_t i = count - 1 - ii;
        double value = solution[i];
        for (std::size_t k = i + 1; k < count; ++k) value -= cholesky[k * count + i] * solution[k];
        solution[i] = value / cholesky[i * count + i];
    }

    double residualSquared = 0.0;
    double rhsSquared = 0.0;
    for (std::size_t row = 0; row < count; ++row) {
        double product = 0.0;
        for (std::size_t column = 0; column < count; ++column) {
            product += assembledMatrix[row * count + column] * solution[column];
        }
        const double error = product - rhs[row];
        residualSquared += error * error;
        rhsSquared += rhs[row] * rhs[row];
    }
    relativeResidual = std::sqrt(residualSquared) / std::max(1.0e-30, std::sqrt(rhsSquared));
    cgIterations = 1; // 兼容状态接口；这里表示一次直接分解／回代，而非迭代次数。

    std::fill(velocity.begin(), velocity.end(), glm::dvec3(0.0));
    for (std::size_t local = 0; local < count; ++local) {
        const int global = freeDofs[local];
        velocity[global / 3][global % 3] = solution[local];
    }
    for (std::size_t node = 0; node < rest.size(); ++node) {
        if (fixed[node]) {
            position[node] = rest[node];
            velocity[node] = glm::dvec3(0.0);
        } else {
            position[node] += dt * velocity[node];
        }
    }
    ++steps;
    solveMilliseconds = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
}

double Solver::maxDisplacement() const {
    double maximum = 0.0;
    for (std::size_t i = 0; i < rest.size(); ++i) {
        maximum = std::max(maximum, glm::length(position[i] - rest[i]));
    }
    return maximum;
}

double Solver::kineticEnergy() const {
    double result = 0.0;
    for (std::size_t i = 0; i < rest.size(); ++i) {
        result += 0.5 * mass[i] * glm::dot(velocity[i], velocity[i]);
    }
    return result;
}

double Solver::elasticEnergy() const {
    double result = 0.0;
    std::vector<glm::dvec3> displacement(rest.size());
    for (std::size_t i = 0; i < rest.size(); ++i) displacement[i] = position[i] - rest[i];
    for (const TetraElement& element : elements_) {
        const glm::dmat3 s = stress(element, displacement);
        glm::dmat3 gradient(0.0);
        for (int local = 0; local < 4; ++local) {
            gradient += outer(displacement[element.nodes[local]], element.gradients[local]);
        }
        const glm::dmat3 strain = (gradient + glm::transpose(gradient)) * 0.5;
        double contraction = 0.0;
        for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) contraction += s[c][r] * strain[c][r];
        result += 0.5 * element.volume * contraction;
    }
    return result;
}

bool Solver::finite() const {
    for (std::size_t i = 0; i < rest.size(); ++i) {
        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(position[i][axis]) || !std::isfinite(velocity[i][axis])) return false;
        }
    }
    return std::isfinite(maxVonMises_) && std::isfinite(relativeResidual);
}

} // namespace fem
