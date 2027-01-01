#pragma once

#include <unordered_map>

#include "EditorDocument.h"
#include "ecs/Scene.h"

class EditorPreview {
public:
    EditorPreview();

    void rebuild(const scene_editor::EditorDocument& document);
    void sync(const scene_editor::EditorDocument& document, float viewportAspect);

    [[nodiscard]] ecs::Scene* scene() { return &scene_; }
    [[nodiscard]] Entity cameraEntity() const { return cameraEntity_; }
    [[nodiscard]] bool showGrid() const { return showGrid_; }
    void setShowGrid(bool show);

private:
    ecs::Scene scene_;
    std::unordered_map<std::string, Entity> objectEntities_;
    Entity cameraEntity_ = 0;
    Entity gridEntity_ = 0;
    Entity lightEntity_ = 0;
    bool showGrid_ = true;
    float viewportAspect_ = 16.0f / 9.0f;
};
