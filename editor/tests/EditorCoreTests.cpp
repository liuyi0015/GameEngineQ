#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "EditorDocument.h"
#include "EditorPicking.h"
#include "TestFramework.h"
#include "core/Json.h"

using scene_editor::EditorCamera;
using scene_editor::EditorDocument;
using scene_editor::SceneObject;
using scene_editor::TranslateDrag;
using scene_editor::ViewportRect;

namespace {

SceneObject box(const std::string& id, const glm::vec3& position) {
    SceneObject object;
    object.id = id;
    object.name = id;
    object.transform.position = position;
    return object;
}

EditorDocument documentWithObjects(const std::vector<SceneObject>& objects) {
    EditorDocument document = EditorDocument::createDefault();
    // 通过公开 JSON 接口建立测试文档，避免暴露可变 objects 集合。
    gamejson::Value root = gamejson::Value::ofObject();
    root.set("formatVersion", gamejson::Value::ofInt(1));
    root.set("name", gamejson::Value::ofStr("test"));
    gamejson::Value array = gamejson::Value::ofArray();
    for (const SceneObject& source : objects) {
        gamejson::Value item = gamejson::Value::ofObject();
        item.set("id", gamejson::Value::ofStr(source.id));
        item.set("name", gamejson::Value::ofStr(source.name));
        item.set("shape", gamejson::Value::ofStr(source.shape));
        item.set("parent", gamejson::Value::ofStr(source.parent));
        gamejson::Value position = gamejson::Value::ofArray();
        position.push(gamejson::Value::ofNum(source.transform.position.x));
        position.push(gamejson::Value::ofNum(source.transform.position.y));
        position.push(gamejson::Value::ofNum(source.transform.position.z));
        item.set("position", position);
        gamejson::Value scale = gamejson::Value::ofArray();
        scale.push(gamejson::Value::ofNum(source.transform.scale.x));
        scale.push(gamejson::Value::ofNum(source.transform.scale.y));
        scale.push(gamejson::Value::ofNum(source.transform.scale.z));
        item.set("scale", scale);
        array.push(item);
    }
    root.set("objects", array);
    document.loadJson(root.dump(0));
    return document;
}

} // namespace

TEST_CASE("editor/document default and JSON round trip") {
    EditorDocument document = EditorDocument::createDefault();
    document.validate();
    CHECK_EQ(document.objects().size(), 4u);
    EditorDocument loaded;
    loaded.loadJson(document.toJson());
    CHECK_EQ(loaded.name(), document.name());
    CHECK_EQ(loaded.objects().size(), document.objects().size());
    for (std::size_t i = 0; i < document.objects().size(); ++i) {
        CHECK_TRUE(loaded.objects()[i] == document.objects()[i]);
    }
    CHECK_FALSE(loaded.dirty());
}

TEST_CASE("editor/document validation reports field paths") {
    EditorDocument document;
    try {
        document.loadJson(R"({"formatVersion":1,"objects":[{"id":"a","position":[0,"bad",0]}]})");
        CHECK_TRUE(false);
    } catch (const std::runtime_error& error) {
        CHECK_TRUE(std::string(error.what()).find("objects[0].position[1]") != std::string::npos);
    }
    CHECK_THROWS_AS(document.loadJson(
        R"({"formatVersion":1,"objects":[{"id":"a"},{"id":"a"}]})"), std::runtime_error);
    CHECK_THROWS_AS(document.loadJson(
        R"({"formatVersion":1,"objects":[{"id":"a","parent":"missing"}]})"), std::runtime_error);
    CHECK_THROWS_AS(document.loadJson(
        R"({"formatVersion":1,"objects":[{"id":"a","parent":"b"},{"id":"b","parent":"a"}]})"), std::runtime_error);
}

TEST_CASE("editor/document coalesced undo redo and save dirty state") {
    EditorDocument document = EditorDocument::createDefault();
    Transform3D first = document.findObject("crate")->transform;
    Transform3D second = first;
    second.position = {1.0f, 2.0f, 3.0f};
    Transform3D third = second;
    third.position.x = 4.0f;

    document.beginEdit("拖动");
    CHECK_TRUE(document.previewTransform("crate", second));
    CHECK_TRUE(document.previewTransform("crate", third));
    document.commitEdit();
    CHECK_EQ(document.historySize(), 1u);
    CHECK_TRUE(document.dirty());
    CHECK_NEAR(document.findObject("crate")->transform.position.x, 4.0f, 1e-6);
    CHECK_TRUE(document.undo());
    CHECK_TRUE(document.findObject("crate")->transform.position == first.position);
    CHECK_TRUE(document.findObject("crate")->transform.rotation == first.rotation);
    CHECK_TRUE(document.findObject("crate")->transform.scale == first.scale);
    CHECK_TRUE(document.redo());
    CHECK_TRUE(document.findObject("crate")->transform.position == third.position);
    CHECK_TRUE(document.findObject("crate")->transform.rotation == third.rotation);
    CHECK_TRUE(document.findObject("crate")->transform.scale == third.scale);

    const std::filesystem::path path = std::filesystem::current_path() / "scene_transform_editor_test.scene.json";
    document.saveAs(path);
    CHECK_FALSE(document.dirty());
    EditorDocument loaded;
    loaded.loadFile(path);
    CHECK_TRUE(loaded.findObject("crate")->transform.position == third.position);
    CHECK_TRUE(loaded.findObject("crate")->transform.rotation == third.rotation);
    CHECK_TRUE(loaded.findObject("crate")->transform.scale == third.scale);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    CHECK_TRUE(document.undo());
    CHECK_TRUE(document.dirty());
}

TEST_CASE("editor/document parent world transforms and cycle rejection") {
    EditorDocument document = EditorDocument::createDefault();
    const Transform3D world = document.worldTransform("child_crate");
    CHECK_NEAR(world.position.y, 1.3f, 1e-5);
    CHECK_NEAR(world.rotation.y, 25.0f, 1e-5);

    Transform3D parent = document.findObject("crate")->transform;
    parent.position = {3.0f, 1.0f, -2.0f};
    CHECK_TRUE(document.setTransform("crate", parent));
    CHECK_NEAR(document.worldTransform("child_crate").position.y, 1.8f, 1e-5);
    std::string error;
    CHECK_FALSE(document.setParent("crate", "child_crate", &error));
    CHECK_TRUE(error.find("环") != std::string::npos);

    const glm::vec3 local = document.worldToLocalPosition("child_crate", {4.0f, 2.0f, -2.0f});
    CHECK_TRUE(std::isfinite(local.x) && std::isfinite(local.y) && std::isfinite(local.z));
}

TEST_CASE("editor/picking camera ray chooses nearest front AABB") {
    EditorDocument document = documentWithObjects({box("far", {0.0f, 0.0f, 0.0f}), box("near", {0.0f, 0.0f, 2.0f})});
    EditorCamera camera;
    camera.position = {0.0f, 0.0f, 8.0f};
    camera.rotation = {0.0f, 0.0f, 0.0f};
    document.camera() = camera;
    const ViewportRect viewport{0.0f, 0.0f, 800.0f, 600.0f};
    const auto hit = scene_editor::pickObject(document, scene_editor::cameraRay(camera, {400.0f, 300.0f}, viewport));
    CHECK_TRUE(hit.has_value());
    CHECK_EQ(hit->objectId, std::string("near"));

    EditorDocument behind = documentWithObjects({box("behind", {0.0f, 0.0f, 12.0f})});
    behind.camera() = camera;
    CHECK_FALSE(scene_editor::pickObject(behind, scene_editor::cameraRay(camera, {400.0f, 300.0f}, viewport)).has_value());

    glm::vec2 projected;
    CHECK_TRUE(scene_editor::projectToScreen(camera, {0.0f, 0.0f, 2.0f}, viewport, projected));
    CHECK_NEAR(projected.x, 400.0f, 1e-4);
    CHECK_NEAR(projected.y, 300.0f, 1e-4);
}

TEST_CASE("editor/picking horizontal and vertical drag snapping") {
    EditorDocument document = documentWithObjects({box("target", {0.0f, 0.0f, 0.0f})});
    EditorCamera camera;
    camera.position = {0.0f, 10.0f, 0.0f};
    camera.rotation = {-90.0f, 0.0f, 0.0f};
    document.camera() = camera;
    const ViewportRect viewport{0.0f, 0.0f, 800.0f, 600.0f};

    TranslateDrag drag;
    CHECK_TRUE(drag.begin(document, "target", {400.0f, 300.0f}, viewport, false));
    Transform3D result;
    CHECK_TRUE(drag.update(document, {520.0f, 300.0f}, viewport, 0.5f, result));
    CHECK_TRUE(result.position.x > 0.0f);
    CHECK_NEAR(result.position.x / 0.5f, std::round(result.position.x / 0.5f), 1e-5);
    CHECK_NEAR(result.position.y, 0.0f, 1e-5);

    camera.position = {0.0f, 0.0f, 8.0f};
    camera.rotation = {0.0f, 0.0f, 0.0f};
    document.camera() = camera;
    CHECK_TRUE(drag.begin(document, "target", {400.0f, 300.0f}, viewport, true));
    CHECK_TRUE(drag.update(document, {400.0f, 220.0f}, viewport, 0.25f, result));
    CHECK_TRUE(result.position.y > 0.0f);
    CHECK_NEAR(result.position.x, 0.0f, 1e-5);
    CHECK_NEAR(result.position.y / 0.25f, std::round(result.position.y / 0.25f), 1e-5);
}

TEST_CASE("editor/picking parent drag converts world position to local") {
    SceneObject parent = box("parent", {10.0f, 0.0f, 0.0f});
    parent.transform.scale = {2.0f, 2.0f, 2.0f};
    SceneObject child = box("child", {0.0f, 0.0f, 0.0f});
    child.parent = "parent";
    EditorDocument document = documentWithObjects({parent, child});
    const glm::vec3 local = document.worldToLocalPosition("child", {12.0f, 2.0f, -2.0f});
    CHECK_NEAR(local.x, 1.0f, 1e-5);
    CHECK_NEAR(local.y, 1.0f, 1e-5);
    CHECK_NEAR(local.z, -1.0f, 1e-5);
}
