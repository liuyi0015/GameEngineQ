#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "transform/transform3d/Transform3D.h"

namespace scene_editor {

struct EditorCamera {
    glm::vec3 position{8.0f, 6.0f, 10.0f};
    glm::vec3 rotation{-25.0f, 35.0f, 0.0f};
    float fov = 55.0f;
    float nearZ = 0.1f;
    float farZ = 300.0f;

    bool operator==(const EditorCamera&) const = default;
};

struct SceneObject {
    std::string id;
    std::string name;
    bool enabled = true;
    std::string shape = "box";
    glm::vec3 size{1.0f};
    float radius = 0.5f;
    int segments = 24;
    glm::vec4 color{0.8f, 0.8f, 0.8f, 1.0f};
    Transform3D transform{};
    std::string parent;

    bool operator==(const SceneObject& other) const {
        return id == other.id && name == other.name && enabled == other.enabled && shape == other.shape &&
               size == other.size && radius == other.radius && segments == other.segments && color == other.color &&
               transform.position == other.transform.position && transform.rotation == other.transform.rotation &&
               transform.scale == other.transform.scale && parent == other.parent;
    }
};

// 编辑器场景文档是唯一可保存的数据源；ECS 场景只作为 GPU 预览映射。
// 一次连续拖动对应 beginEdit -> 多次 previewTransform -> commitEdit，产生一条历史记录。
class EditorDocument {
public:
    static EditorDocument createDefault();

    void loadFile(const std::filesystem::path& path);
    void loadJson(const std::string& text);
    void save();
    void saveAs(const std::filesystem::path& path);
    [[nodiscard]] std::string toJson(int indent = 2) const;

    [[nodiscard]] const std::string& name() const { return name_; }
    void setName(const std::string& name) { name_ = name; dirty_ = true; }
    [[nodiscard]] const EditorCamera& camera() const { return camera_; }
    [[nodiscard]] EditorCamera& camera() { return camera_; }
    [[nodiscard]] const std::vector<SceneObject>& objects() const { return objects_; }
    [[nodiscard]] const std::filesystem::path& filePath() const { return filePath_; }
    [[nodiscard]] bool dirty() const { return dirty_; }

    [[nodiscard]] SceneObject* findObject(const std::string& id);
    [[nodiscard]] const SceneObject* findObject(const std::string& id) const;
    [[nodiscard]] glm::mat4 worldMatrix(const std::string& id) const;
    [[nodiscard]] Transform3D worldTransform(const std::string& id) const;
    [[nodiscard]] glm::vec3 worldToLocalPosition(const std::string& id, const glm::vec3& worldPosition) const;

    void beginEdit(const std::string& label = "修改变换");
    bool previewTransform(const std::string& id, const Transform3D& transform);
    void commitEdit();
    void cancelEdit();
    [[nodiscard]] bool editing() const { return editBefore_.has_value(); }

    bool setTransform(const std::string& id, const Transform3D& transform, const std::string& label = "修改变换");
    bool setParent(const std::string& id, const std::string& parent, std::string* error = nullptr);
    bool resetTransform(const std::string& id);

    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;
    bool undo();
    bool redo();
    [[nodiscard]] std::size_t historySize() const { return history_.size(); }

    void validate() const;

private:
    struct HistoryEntry {
        std::vector<SceneObject> before;
        std::vector<SceneObject> after;
        std::string label;
    };

    std::string name_ = "untitled";
    EditorCamera camera_{};
    std::vector<SceneObject> objects_;
    std::filesystem::path filePath_;
    bool dirty_ = false;

    std::vector<HistoryEntry> history_;
    std::size_t historyCursor_ = 0;
    std::optional<std::vector<SceneObject>> editBefore_;
    std::string editLabel_;
};

} // namespace scene_editor
