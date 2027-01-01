#pragma once

#include <optional>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "EditorDocument.h"
#include "physics/Raycast3D.h"

namespace scene_editor {

struct ViewportRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 1.0f;
    float height = 1.0f;

    [[nodiscard]] bool valid() const { return width > 0.0f && height > 0.0f; }
    [[nodiscard]] bool contains(const glm::vec2& point) const {
        return point.x >= x && point.y >= y && point.x < x + width && point.y < y + height;
    }
};

struct EditorRay {
    glm::vec3 origin{0.0f};
    glm::vec3 direction{0.0f, 0.0f, -1.0f};
    float maxDistance = 300.0f;
};

struct WorldAabb {
    float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
    float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
};

struct PickResult {
    std::string objectId;
    glm::vec3 position{0.0f};
    float distance = 0.0f;
};

EditorRay cameraRay(const EditorCamera& camera, const glm::vec2& screenPoint, const ViewportRect& viewport);
WorldAabb worldAabb(const EditorDocument& document, const SceneObject& object);
std::optional<PickResult> pickObject(const EditorDocument& document, const EditorRay& ray);
bool projectToScreen(const EditorCamera& camera, const glm::vec3& worldPosition,
                     const ViewportRect& viewport, glm::vec2& screenPoint);
bool intersectPlane(const EditorRay& ray, const glm::vec3& planePoint, const glm::vec3& planeNormal,
                    glm::vec3& intersection);
float snapValue(float value, float step);
glm::vec3 snapTranslation(const glm::vec3& value, float step, bool verticalOnly);

// 鼠标拖动采用世界水平面（XZ）或朝向相机的竖直面（Shift/Y），最后再转换回父物体局部坐标。
class TranslateDrag {
public:
    bool begin(const EditorDocument& document, const std::string& objectId, const glm::vec2& screenPoint,
               const ViewportRect& viewport, bool verticalOnly);
    bool update(const EditorDocument& document, const glm::vec2& screenPoint, const ViewportRect& viewport,
                float snapStep, Transform3D& localTransform) const;
    [[nodiscard]] bool active() const { return active_; }
    [[nodiscard]] const std::string& objectId() const { return objectId_; }
    void end() { active_ = false; objectId_.clear(); }

private:
    bool active_ = false;
    bool verticalOnly_ = false;
    std::string objectId_;
    glm::vec3 startWorld_{0.0f};
    glm::vec3 startIntersection_{0.0f};
    glm::vec3 planeNormal_{0.0f, 1.0f, 0.0f};
};

} // namespace scene_editor
