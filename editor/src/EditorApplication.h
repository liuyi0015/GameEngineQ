#pragma once

#include <optional>
#include <string>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include "EditorDocument.h"
#include "EditorGpuRenderer.h"
#include "EditorPicking.h"
#include "EditorPreview.h"

class EditorApplication {
public:
    EditorApplication() = default;
    ~EditorApplication();

    void initialize(SDL_Window* window, const std::string& initialScenePath);
    void handleEvent(const SDL_Event& event);
    void frame();
    void shutdown();

private:
    SDL_Window* window_ = nullptr;
    EditorGpuRenderer renderer_;
    EditorPreview preview_;
    scene_editor::EditorDocument document_;
    bool imguiInitialized_ = false;

    std::string selectedId_;
    std::string pathInput_;
    std::string status_;
    std::optional<Transform3D> transformClipboard_;
    scene_editor::TranslateDrag drag_;
    scene_editor::ViewportRect viewport_{};
    bool viewportHovered_ = false;
    bool rightDragging_ = false;
    bool middleDragging_ = false;
    bool snapEnabled_ = true;
    float snapStep_ = 0.5f;

    void openScene(const std::string& path);
    void saveScene(bool saveAs);
    void undo();
    void redo();
    void selectObject(const std::string& id);
    void focusSelected();
    void orbitCamera(float deltaX, float deltaY);
    void panCamera(float deltaX, float deltaY);
    void zoomCamera(float steps);

    void drawUi();
    void drawMenuBar(float& menuHeight);
    void drawHierarchy(float x, float y, float width, float height);
    void drawToolbar(float x, float y, float width, float height);
    void drawInspector(float x, float y, float width, float height);
    void drawViewport(float x, float y, float width, float height);
    void drawStatus(float y, float width, float height);
    void drawSelectionOverlay();
    void setStatus(const std::string& text);
};
