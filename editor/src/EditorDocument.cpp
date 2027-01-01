#include "EditorDocument.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

#include <glm/glm.hpp>

#include "core/Json.h"
#include "transform/transform3d/Transform3DUtil.h"

namespace scene_editor {
namespace {

using gamejson::Value;

[[noreturn]] void fail(const std::string& path, const std::string& message) {
    throw std::runtime_error(path + ": " + message);
}

const Value& requireObject(const Value& value, const std::string& path) {
    if (!value.isObject()) fail(path, "必须是对象");
    return value;
}

std::string readString(const Value& object, const std::string& key, const std::string& path,
                       const std::optional<std::string>& fallback = std::nullopt) {
    const Value& value = object.get(key);
    if (value.isNull() && fallback) return *fallback;
    if (value.type != Value::Type::String) fail(path + "." + key, "必须是字符串");
    return value.s;
}

bool readBool(const Value& object, const std::string& key, const std::string& path, bool fallback) {
    const Value& value = object.get(key);
    if (value.isNull()) return fallback;
    if (value.type != Value::Type::Bool) fail(path + "." + key, "必须是布尔值");
    return value.b;
}

double readNumber(const Value& object, const std::string& key, const std::string& path,
                  const std::optional<double>& fallback = std::nullopt) {
    const Value& value = object.get(key);
    if (value.isNull() && fallback) return *fallback;
    if (value.type != Value::Type::Number || !std::isfinite(value.n)) {
        fail(path + "." + key, "必须是有限数值");
    }
    return value.n;
}

int readInt(const Value& object, const std::string& key, const std::string& path, int fallback) {
    const Value& value = object.get(key);
    if (value.isNull()) return fallback;
    if (value.type != Value::Type::Number || !std::isfinite(value.n) ||
        std::abs(value.n - std::round(value.n)) > 1e-6 ||
        value.n < static_cast<double>(std::numeric_limits<int>::min()) ||
        value.n > static_cast<double>(std::numeric_limits<int>::max())) {
        fail(path + "." + key, "必须是有效范围内的整数");
    }
    return static_cast<int>(value.n);
}

template <std::size_t N, typename Vec>
Vec readVector(const Value& object, const std::string& key, const std::string& path, const Vec& fallback) {
    const Value& value = object.get(key);
    if (value.isNull()) return fallback;
    const std::string fieldPath = path + "." + key;
    if (!value.isArray() || value.arr.size() != N) {
        fail(fieldPath, "必须是 " + std::to_string(N) + " 元素数组");
    }
    Vec result{};
    for (std::size_t i = 0; i < N; ++i) {
        const Value& item = value.arr[i];
        if (item.type != Value::Type::Number || !std::isfinite(item.n)) {
            fail(fieldPath + "[" + std::to_string(i) + "]", "必须是有限数值");
        }
        result[static_cast<glm::length_t>(i)] = static_cast<float>(item.n);
    }
    return result;
}

Value number(double value) { return Value::ofNum(value); }

template <std::size_t N, typename Vec>
Value vectorJson(const Vec& value) {
    Value result = Value::ofArray();
    for (std::size_t i = 0; i < N; ++i) result.push(number(value[static_cast<glm::length_t>(i)]));
    return result;
}

Value cameraJson(const EditorCamera& camera) {
    Value result = Value::ofObject();
    result.set("position", vectorJson<3>(camera.position));
    result.set("rotation", vectorJson<3>(camera.rotation));
    result.set("fov", number(camera.fov));
    result.set("nearZ", number(camera.nearZ));
    result.set("farZ", number(camera.farZ));
    return result;
}

Value objectJson(const SceneObject& object) {
    Value result = Value::ofObject();
    result.set("id", Value::ofStr(object.id));
    result.set("name", Value::ofStr(object.name));
    result.set("enabled", Value::ofBool(object.enabled));
    result.set("shape", Value::ofStr(object.shape));
    result.set("size", vectorJson<3>(object.size));
    result.set("radius", number(object.radius));
    result.set("segments", Value::ofInt(object.segments));
    result.set("color", vectorJson<4>(object.color));
    result.set("position", vectorJson<3>(object.transform.position));
    result.set("rotation", vectorJson<3>(object.transform.rotation));
    result.set("scale", vectorJson<3>(object.transform.scale));
    result.set("parent", Value::ofStr(object.parent));
    return result;
}

bool finiteVec3(const glm::vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool finiteVec4(const glm::vec4& value) {
    return finiteVec3(glm::vec3(value)) && std::isfinite(value.w);
}

} // namespace

EditorDocument EditorDocument::createDefault() {
    EditorDocument document;
    document.name_ = "sample";

    SceneObject ground;
    ground.id = "ground";
    ground.name = "地面";
    ground.shape = "box";
    ground.size = {12.0f, 0.2f, 10.0f};
    ground.color = {0.25f, 0.29f, 0.32f, 1.0f};
    ground.transform.position = {0.0f, -0.1f, 0.0f};

    SceneObject crate;
    crate.id = "crate";
    crate.name = "橙色箱子";
    crate.shape = "box";
    crate.color = {0.9f, 0.42f, 0.18f, 1.0f};
    crate.transform.position = {0.0f, 0.5f, 0.0f};
    crate.transform.rotation = {0.0f, 25.0f, 0.0f};

    SceneObject sphere;
    sphere.id = "sphere";
    sphere.name = "蓝色球体";
    sphere.shape = "sphere";
    sphere.radius = 0.75f;
    sphere.segments = 32;
    sphere.color = {0.18f, 0.52f, 0.95f, 1.0f};
    sphere.transform.position = {-2.3f, 0.75f, -0.8f};

    SceneObject child;
    child.id = "child_crate";
    child.name = "箱子上的子物体";
    child.shape = "box";
    child.size = {0.6f, 0.6f, 0.6f};
    child.color = {0.95f, 0.78f, 0.22f, 1.0f};
    child.transform.position = {0.0f, 0.8f, 0.0f};
    child.parent = "crate";

    document.objects_ = {ground, crate, sphere, child};
    document.validate();
    return document;
}

SceneObject* EditorDocument::findObject(const std::string& id) {
    const auto it = std::find_if(objects_.begin(), objects_.end(), [&](const SceneObject& object) {
        return object.id == id;
    });
    return it == objects_.end() ? nullptr : &*it;
}

const SceneObject* EditorDocument::findObject(const std::string& id) const {
    const auto it = std::find_if(objects_.begin(), objects_.end(), [&](const SceneObject& object) {
        return object.id == id;
    });
    return it == objects_.end() ? nullptr : &*it;
}

void EditorDocument::validate() const {
    if (!finiteVec3(camera_.position) || !finiteVec3(camera_.rotation)) fail("camera", "包含非有限数值");
    if (!(camera_.fov > 1.0f && camera_.fov < 179.0f)) fail("camera.fov", "必须在 1 到 179 度之间");
    if (!(camera_.nearZ > 0.0f)) fail("camera.nearZ", "必须大于 0");
    if (!(camera_.farZ > camera_.nearZ)) fail("camera.farZ", "必须大于 nearZ");

    std::unordered_set<std::string> ids;
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const SceneObject& object = objects_[i];
        const std::string path = "objects[" + std::to_string(i) + "]";
        if (object.id.empty()) fail(path + ".id", "不能为空");
        if (!ids.insert(object.id).second) fail(path + ".id", "重复 ID: " + object.id);
        if (object.shape != "box" && object.shape != "sphere") fail(path + ".shape", "只支持 box 或 sphere");
        if (!finiteVec3(object.size) || object.size.x <= 0.0f || object.size.y <= 0.0f || object.size.z <= 0.0f) {
            fail(path + ".size", "必须是大于 0 的有限三维尺寸");
        }
        if (!std::isfinite(object.radius) || object.radius <= 0.0f) fail(path + ".radius", "必须大于 0");
        if (object.segments < 3 || object.segments > 128) fail(path + ".segments", "必须在 3 到 128 之间");
        if (!finiteVec4(object.color)) fail(path + ".color", "必须是有限数值");
        if (!finiteVec3(object.transform.position) || !finiteVec3(object.transform.rotation) ||
            !finiteVec3(object.transform.scale)) {
            fail(path + ".transform", "包含非有限数值");
        }
        if (object.transform.scale.x <= 1e-6f || object.transform.scale.y <= 1e-6f ||
            object.transform.scale.z <= 1e-6f) {
            fail(path + ".scale", "当前版本要求各轴 scale 大于 0");
        }
    }
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const SceneObject& object = objects_[i];
        const std::string path = "objects[" + std::to_string(i) + "].parent";
        if (object.parent.empty()) continue;
        if (object.parent == object.id) fail(path, "不能把自身设为父物体");
        if (findObject(object.parent) == nullptr) fail(path, "父物体不存在: " + object.parent);
        std::unordered_set<std::string> visited{object.id};
        std::string current = object.parent;
        while (!current.empty()) {
            if (!visited.insert(current).second) fail(path, "父子关系存在环");
            const SceneObject* parent = findObject(current);
            if (parent == nullptr) fail(path, "父物体不存在: " + current);
            current = parent->parent;
        }
    }
}

void EditorDocument::loadJson(const std::string& text) {
    Value root;
    std::string parseError;
    if (!Value::parse(text, root, &parseError)) throw std::runtime_error("场景 JSON 解析失败: " + parseError);
    requireObject(root, "root");
    const int version = readInt(root, "formatVersion", "root", 0);
    if (version != 1) fail("formatVersion", "只支持版本 1");

    std::string newName = readString(root, "name", "root", std::string("untitled"));
    EditorCamera newCamera{};
    const Value& cameraValue = root.get("camera");
    if (!cameraValue.isNull()) {
        requireObject(cameraValue, "camera");
        newCamera.position = readVector<3>(cameraValue, "position", "camera", newCamera.position);
        newCamera.rotation = readVector<3>(cameraValue, "rotation", "camera", newCamera.rotation);
        newCamera.fov = static_cast<float>(readNumber(cameraValue, "fov", "camera", newCamera.fov));
        newCamera.nearZ = static_cast<float>(readNumber(cameraValue, "nearZ", "camera", newCamera.nearZ));
        newCamera.farZ = static_cast<float>(readNumber(cameraValue, "farZ", "camera", newCamera.farZ));
    }

    const Value& objectsValue = root.get("objects");
    if (!objectsValue.isArray()) fail("objects", "必须是数组");
    std::vector<SceneObject> newObjects;
    newObjects.reserve(objectsValue.arr.size());
    for (std::size_t i = 0; i < objectsValue.arr.size(); ++i) {
        const Value& value = requireObject(objectsValue.arr[i], "objects[" + std::to_string(i) + "]");
        const std::string path = "objects[" + std::to_string(i) + "]";
        SceneObject object;
        object.id = readString(value, "id", path);
        object.name = readString(value, "name", path, object.id);
        object.enabled = readBool(value, "enabled", path, true);
        object.shape = readString(value, "shape", path, std::string("box"));
        object.size = readVector<3>(value, "size", path, object.size);
        object.radius = static_cast<float>(readNumber(value, "radius", path, object.radius));
        object.segments = readInt(value, "segments", path, object.segments);
        object.color = readVector<4>(value, "color", path, object.color);
        object.transform.position = readVector<3>(value, "position", path, object.transform.position);
        object.transform.rotation = readVector<3>(value, "rotation", path, object.transform.rotation);
        object.transform.scale = readVector<3>(value, "scale", path, object.transform.scale);
        object.parent = readString(value, "parent", path, std::string(""));
        newObjects.push_back(std::move(object));
    }

    EditorDocument candidate;
    candidate.name_ = std::move(newName);
    candidate.camera_ = newCamera;
    candidate.objects_ = std::move(newObjects);
    candidate.validate();

    name_ = std::move(candidate.name_);
    camera_ = candidate.camera_;
    objects_ = std::move(candidate.objects_);
    filePath_.clear();
    history_.clear();
    historyCursor_ = 0;
    editBefore_.reset();
    dirty_ = false;
}

void EditorDocument::loadFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("无法打开场景文件: " + path.string());
    std::ostringstream buffer;
    buffer << input.rdbuf();
    loadJson(buffer.str());
    filePath_ = std::filesystem::absolute(path);
}

std::string EditorDocument::toJson(int indent) const {
    validate();
    Value root = Value::ofObject();
    root.set("formatVersion", Value::ofInt(1));
    root.set("name", Value::ofStr(name_));
    root.set("camera", cameraJson(camera_));
    Value objects = Value::ofArray();
    for (const SceneObject& object : objects_) objects.push(objectJson(object));
    root.set("objects", std::move(objects));
    return root.dump(indent);
}

void EditorDocument::save() {
    if (filePath_.empty()) throw std::runtime_error("尚未指定场景保存路径，请使用另存为");
    saveAs(filePath_);
}

void EditorDocument::saveAs(const std::filesystem::path& path) {
    if (path.empty()) throw std::runtime_error("保存路径不能为空");
    const std::filesystem::path absolutePath = std::filesystem::absolute(path);
    if (!absolutePath.parent_path().empty()) std::filesystem::create_directories(absolutePath.parent_path());
    std::ofstream output(absolutePath, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("无法写入场景文件: " + absolutePath.string());
    output << toJson(2) << '\n';
    output.close();
    if (!output) throw std::runtime_error("场景文件写入失败: " + absolutePath.string());
    filePath_ = absolutePath;
    dirty_ = false;
}

glm::mat4 EditorDocument::worldMatrix(const std::string& id) const {
    const SceneObject* object = findObject(id);
    if (object == nullptr) throw std::runtime_error("物体不存在: " + id);
    const glm::mat4 local = Transform3DUtil::transformToMatrix(object->transform);
    return object->parent.empty() ? local : worldMatrix(object->parent) * local;
}

Transform3D EditorDocument::worldTransform(const std::string& id) const {
    return Transform3DUtil::matrixToTransform(worldMatrix(id));
}

glm::vec3 EditorDocument::worldToLocalPosition(const std::string& id, const glm::vec3& worldPosition) const {
    const SceneObject* object = findObject(id);
    if (object == nullptr) throw std::runtime_error("物体不存在: " + id);
    if (object->parent.empty()) return worldPosition;
    const glm::vec4 local = glm::inverse(worldMatrix(object->parent)) * glm::vec4(worldPosition, 1.0f);
    if (std::abs(local.w) < 1e-8f) throw std::runtime_error("父物体变换不可逆");
    return glm::vec3(local) / local.w;
}

void EditorDocument::beginEdit(const std::string& label) {
    if (editBefore_) return;
    editBefore_ = objects_;
    editLabel_ = label;
}

bool EditorDocument::previewTransform(const std::string& id, const Transform3D& transform) {
    SceneObject* object = findObject(id);
    if (object == nullptr) return false;
    if (!finiteVec3(transform.position) || !finiteVec3(transform.rotation) || !finiteVec3(transform.scale) ||
        transform.scale.x <= 1e-6f || transform.scale.y <= 1e-6f || transform.scale.z <= 1e-6f) {
        return false;
    }
    object->transform = transform;
    return true;
}

void EditorDocument::commitEdit() {
    if (!editBefore_) return;
    if (*editBefore_ != objects_) {
        if (historyCursor_ < history_.size()) history_.erase(history_.begin() + static_cast<std::ptrdiff_t>(historyCursor_), history_.end());
        if (history_.size() >= 64) {
            history_.erase(history_.begin());
        } else {
            ++historyCursor_;
        }
        history_.push_back(HistoryEntry{*editBefore_, objects_, editLabel_});
        historyCursor_ = history_.size();
        dirty_ = true;
    }
    editBefore_.reset();
    editLabel_.clear();
}

void EditorDocument::cancelEdit() {
    if (!editBefore_) return;
    objects_ = *editBefore_;
    editBefore_.reset();
    editLabel_.clear();
}

bool EditorDocument::setTransform(const std::string& id, const Transform3D& transform, const std::string& label) {
    beginEdit(label);
    if (!previewTransform(id, transform)) {
        cancelEdit();
        return false;
    }
    commitEdit();
    return true;
}

bool EditorDocument::setParent(const std::string& id, const std::string& parent, std::string* error) {
    SceneObject* object = findObject(id);
    if (object == nullptr || (!parent.empty() && findObject(parent) == nullptr) || id == parent) {
        if (error) *error = "父物体无效";
        return false;
    }
    std::unordered_set<std::string> visited{id};
    std::string current = parent;
    while (!current.empty()) {
        if (!visited.insert(current).second) {
            if (error) *error = "该操作会形成父子环";
            return false;
        }
        current = findObject(current)->parent;
    }
    beginEdit("修改父物体");
    object->parent = parent;
    commitEdit();
    return true;
}

bool EditorDocument::resetTransform(const std::string& id) {
    return setTransform(id, Transform3D{}, "重置变换");
}

bool EditorDocument::canUndo() const { return historyCursor_ > 0 && !editBefore_; }
bool EditorDocument::canRedo() const { return historyCursor_ < history_.size() && !editBefore_; }

bool EditorDocument::undo() {
    if (!canUndo()) return false;
    const HistoryEntry& entry = history_[--historyCursor_];
    objects_ = entry.before;
    dirty_ = true;
    return true;
}

bool EditorDocument::redo() {
    if (!canRedo()) return false;
    const HistoryEntry& entry = history_[historyCursor_++];
    objects_ = entry.after;
    dirty_ = true;
    return true;
}

} // namespace scene_editor
