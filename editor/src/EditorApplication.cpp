#include "EditorApplication.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <utility>

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlgpu3.h>
#include <misc/cpp/imgui_stdlib.h>

#include "transform/transform3d/Transform3DUtil.h"

namespace {

constexpr ImGuiWindowFlags kPanelFlags =
    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
    ImGuiWindowFlags_NoSavedSettings;

glm::vec3 cameraForward(const scene_editor::EditorCamera& camera) {
    Transform3D transform;
    transform.position = camera.position;
    transform.rotation = camera.rotation;
    const glm::mat4 world = glm::inverse(Transform3DUtil::matCamera(transform));
    return -glm::normalize(glm::vec3(world[2]));
}

void readOnlyVec3(const char* label, const glm::vec3& value) {
    glm::vec3 copy = value;
    ImGui::InputFloat3(label, &copy.x, "%.3f", ImGuiInputTextFlags_ReadOnly);
}

} // namespace

EditorApplication::~EditorApplication() {
    shutdown();
}

void EditorApplication::initialize(SDL_Window* window, const std::string& initialScenePath) {
    window_ = window;
    renderer_.initialize(window_);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = "scene_transform_editor.ini";
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowRounding = 3.0f;
    ImGui::GetStyle().FrameRounding = 3.0f;
    if (io.Fonts->AddFontFromFileTTF("assets/font/1.ttf", 18.0f, nullptr,
                                     io.Fonts->GetGlyphRangesChineseSimplifiedCommon()) == nullptr) {
        io.Fonts->AddFontDefault();
    }

    if (!ImGui_ImplSDL3_InitForOther(window_)) {
        ImGui::DestroyContext();
        throw std::runtime_error("初始化 ImGui SDL3 平台后端失败");
    }
    ImGui_ImplSDLGPU3_InitInfo initInfo{};
    initInfo.Device = renderer_.device();
    initInfo.ColorTargetFormat = renderer_.colorFormat();
    initInfo.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    if (!ImGui_ImplSDLGPU3_Init(&initInfo)) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        throw std::runtime_error("初始化 ImGui SDL_GPU 后端失败");
    }
    imguiInitialized_ = true;

    pathInput_ = initialScenePath;
    if (!initialScenePath.empty() && std::filesystem::exists(initialScenePath)) {
        openScene(initialScenePath);
    } else {
        document_ = scene_editor::EditorDocument::createDefault();
        preview_.rebuild(document_);
        selectedId_ = "crate";
        setStatus("已创建内置样例；输入路径后可打开或另存为场景");
    }
}

void EditorApplication::shutdown() {
    if (imguiInitialized_) {
        ImGui_ImplSDLGPU3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        imguiInitialized_ = false;
    }
    renderer_.shutdown();
    window_ = nullptr;
}

void EditorApplication::setStatus(const std::string& text) {
    status_ = text;
}

void EditorApplication::openScene(const std::string& path) {
    try {
        scene_editor::EditorDocument loaded;
        loaded.loadFile(path);
        document_ = std::move(loaded);
        preview_.rebuild(document_);
        pathInput_ = document_.filePath().string();
        selectedId_ = document_.findObject("crate") != nullptr
            ? "crate" : (document_.objects().empty() ? "" : document_.objects().front().id);
        drag_.end();
        setStatus("已打开: " + pathInput_);
    } catch (const std::exception& error) {
        setStatus(std::string("打开失败（保留当前场景）: ") + error.what());
    }
}

void EditorApplication::saveScene(bool saveAs) {
    try {
        if (saveAs || document_.filePath().empty()) {
            if (pathInput_.empty()) throw std::runtime_error("请先在左下角输入保存路径");
            document_.saveAs(pathInput_);
        } else {
            document_.save();
        }
        pathInput_ = document_.filePath().string();
        setStatus("已保存: " + pathInput_);
    } catch (const std::exception& error) {
        setStatus(std::string("保存失败: ") + error.what());
    }
}

void EditorApplication::undo() {
    if (document_.undo()) {
        preview_.sync(document_, viewport_.width / std::max(1.0f, viewport_.height));
        setStatus("已撤销");
    }
}

void EditorApplication::redo() {
    if (document_.redo()) {
        preview_.sync(document_, viewport_.width / std::max(1.0f, viewport_.height));
        setStatus("已重做");
    }
}

void EditorApplication::selectObject(const std::string& id) {
    if (document_.editing()) document_.commitEdit();
    selectedId_ = id;
}

void EditorApplication::focusSelected() {
    const scene_editor::SceneObject* object = document_.findObject(selectedId_);
    if (object == nullptr) return;
    const Transform3D world = document_.worldTransform(selectedId_);
    const glm::vec3 forward = cameraForward(document_.camera());
    const scene_editor::WorldAabb bounds = scene_editor::worldAabb(document_, *object);
    const float extent = std::max({bounds.maxX - bounds.minX, bounds.maxY - bounds.minY, bounds.maxZ - bounds.minZ});
    const float distance = std::max(3.0f, extent * 1.8f);
    document_.camera().position = world.position - forward * distance;
    setStatus("已聚焦: " + object->name);
}

void EditorApplication::orbitCamera(float deltaX, float deltaY) {
    document_.camera().rotation.y -= deltaX * 0.25f;
    document_.camera().rotation.x = std::clamp(document_.camera().rotation.x - deltaY * 0.25f, -89.0f, 89.0f);
}

void EditorApplication::panCamera(float deltaX, float deltaY) {
    Transform3D transform;
    transform.position = document_.camera().position;
    transform.rotation = document_.camera().rotation;
    const glm::mat4 world = glm::inverse(Transform3DUtil::matCamera(transform));
    const glm::vec3 right = glm::normalize(glm::vec3(world[0]));
    const glm::vec3 up = glm::normalize(glm::vec3(world[1]));
    document_.camera().position += (-deltaX * right + deltaY * up) * 0.012f;
}

void EditorApplication::zoomCamera(float steps) {
    document_.camera().position += cameraForward(document_.camera()) * steps * 0.8f;
}

void EditorApplication::handleEvent(const SDL_Event& event) {
    if (!imguiInitialized_) return;
    ImGui_ImplSDL3_ProcessEvent(&event);
    ImGuiIO& io = ImGui::GetIO();

    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !io.WantTextInput) {
        const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
        const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;
        if (ctrl && event.key.key == SDLK_S) {
            saveScene(shift);
            return;
        }
        if (ctrl && event.key.key == SDLK_Z) {
            shift ? redo() : undo();
            return;
        }
        if (ctrl && event.key.key == SDLK_Y) {
            redo();
            return;
        }
        if (event.key.key == SDLK_F && viewportHovered_) focusSelected();
    }

    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        const glm::vec2 point{event.button.x, event.button.y};
        const bool inViewport = viewportHovered_ && viewport_.contains(point);
        if (event.button.button == SDL_BUTTON_RIGHT && inViewport) rightDragging_ = true;
        if (event.button.button == SDL_BUTTON_MIDDLE && inViewport) middleDragging_ = true;
        if (event.button.button == SDL_BUTTON_LEFT && inViewport) {
            const scene_editor::EditorRay ray = scene_editor::cameraRay(document_.camera(), point, viewport_);
            const auto hit = scene_editor::pickObject(document_, ray);
            if (hit) {
                selectObject(hit->objectId);
                const bool vertical = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
                if (drag_.begin(document_, selectedId_, point, viewport_, vertical)) {
                    document_.beginEdit(vertical ? "视口拖动 Y" : "视口拖动 XZ");
                }
            } else {
                selectObject("");
            }
        }
    }

    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT && drag_.active()) {
        drag_.end();
        document_.commitEdit();
        preview_.sync(document_, viewport_.width / std::max(1.0f, viewport_.height));
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_RIGHT) rightDragging_ = false;
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_MIDDLE) middleDragging_ = false;

    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        const glm::vec2 point{event.motion.x, event.motion.y};
        if (drag_.active()) {
            Transform3D transform;
            if (drag_.update(document_, point, viewport_, snapEnabled_ ? snapStep_ : 0.0f, transform)) {
                document_.previewTransform(drag_.objectId(), transform);
                preview_.sync(document_, viewport_.width / std::max(1.0f, viewport_.height));
            }
        } else if (rightDragging_) {
            if ((SDL_GetModState() & SDL_KMOD_SHIFT) != 0) panCamera(event.motion.xrel, event.motion.yrel);
            else orbitCamera(event.motion.xrel, event.motion.yrel);
        } else if (middleDragging_) {
            panCamera(event.motion.xrel, event.motion.yrel);
        }
    }

    if (event.type == SDL_EVENT_MOUSE_WHEEL && viewportHovered_) {
        zoomCamera(event.wheel.y);
    }
}

void EditorApplication::frame() {
    if (!renderer_.beginFrame()) {
        SDL_Delay(8);
        return;
    }

    try {
        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        drawUi();
        preview_.sync(document_, viewport_.width / std::max(1.0f, viewport_.height));
        ImGui::Render();

        renderer_.renderScene(preview_.scene(), preview_.cameraEntity());
        renderer_.presentImGui(ImGui::GetDrawData());
    } catch (...) {
        renderer_.cancelFrame();
        throw;
    }
}

void EditorApplication::drawMenuBar(float& menuHeight) {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("文件")) {
            if (ImGui::MenuItem("打开路径")) openScene(pathInput_);
            if (ImGui::MenuItem("保存", "Ctrl+S")) saveScene(false);
            if (ImGui::MenuItem("另存为", "Ctrl+Shift+S")) saveScene(true);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("编辑")) {
            if (ImGui::MenuItem("撤销", "Ctrl+Z", false, document_.canUndo())) undo();
            if (ImGui::MenuItem("重做", "Ctrl+Y", false, document_.canRedo())) redo();
            if (ImGui::MenuItem("重置选中变换", nullptr, false, !selectedId_.empty())) document_.resetTransform(selectedId_);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("视图")) {
            bool grid = preview_.showGrid();
            if (ImGui::MenuItem("网格", nullptr, &grid)) preview_.setShowGrid(grid);
            if (ImGui::MenuItem("聚焦选中", "F", false, !selectedId_.empty())) focusSelected();
            ImGui::EndMenu();
        }
        menuHeight = ImGui::GetWindowSize().y;
        ImGui::EndMainMenuBar();
    }
}

void EditorApplication::drawHierarchy(float x, float y, float width, float height) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin("场景对象", nullptr, kPanelFlags);
    ImGui::Text("%s  (%zu)", document_.name().c_str(), document_.objects().size());
    ImGui::Separator();
    ImGui::BeginChild("对象列表", {0.0f, -118.0f}, ImGuiChildFlags_Border);
    for (const scene_editor::SceneObject& object : document_.objects()) {
        std::string label = object.name + "##" + object.id;
        if (!object.enabled) label += " [禁用]";
        const bool selected = selectedId_ == object.id;
        if (ImGui::Selectable(label.c_str(), selected)) selectObject(object.id);
        if (!object.parent.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("↳ %s", object.parent.c_str());
        }
    }
    ImGui::EndChild();
    ImGui::TextUnformatted("场景路径");
    if (ImGui::InputText("##scenePath", &pathInput_, ImGuiInputTextFlags_EnterReturnsTrue)) openScene(pathInput_);
    if (ImGui::Button("打开")) openScene(pathInput_);
    ImGui::SameLine();
    if (ImGui::Button("保存")) saveScene(false);
    ImGui::SameLine();
    if (ImGui::Button("另存为")) saveScene(true);
    ImGui::End();
}

void EditorApplication::drawToolbar(float x, float y, float width, float height) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin("变换工具", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar);
    if (ImGui::Button("撤销")) undo();
    ImGui::SameLine();
    if (ImGui::Button("重做")) redo();
    ImGui::SameLine();
    if (ImGui::Button("聚焦 (F)")) focusSelected();
    ImGui::SameLine();
    ImGui::Checkbox("吸附", &snapEnabled_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f);
    ImGui::DragFloat("步长", &snapStep_, 0.05f, 0.01f, 100.0f, "%.2f");
    ImGui::SameLine();
    bool grid = preview_.showGrid();
    if (ImGui::Checkbox("网格", &grid)) preview_.setShowGrid(grid);
    ImGui::SameLine();
    ImGui::TextDisabled("GPU 实时  %.0f FPS", ImGui::GetIO().Framerate);
    ImGui::End();
}

void EditorApplication::drawInspector(float x, float y, float width, float height) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin("Transform", nullptr, kPanelFlags);
    scene_editor::SceneObject* object = document_.findObject(selectedId_);
    if (object == nullptr) {
        ImGui::TextDisabled("在左侧或 GPU 视口中选择一个物体");
    } else {
        ImGui::Text("名称: %s", object->name.c_str());
        ImGui::Text("ID: %s", object->id.c_str());
        ImGui::Text("形状: %s", object->shape.c_str());

        if (ImGui::BeginCombo("父物体", object->parent.empty() ? "<无>" : object->parent.c_str())) {
            if (ImGui::Selectable("<无>", object->parent.empty())) {
                if (document_.setParent(object->id, "")) preview_.rebuild(document_);
            }
            for (const scene_editor::SceneObject& candidate : document_.objects()) {
                if (candidate.id == object->id) continue;
                if (ImGui::Selectable(candidate.name.c_str(), candidate.id == object->parent)) {
                    std::string error;
                    if (document_.setParent(object->id, candidate.id, &error)) preview_.rebuild(document_);
                    else setStatus(error);
                }
            }
            ImGui::EndCombo();
        }

        Transform3D transform = object->transform;
        auto transformField = [&](const char* label, glm::vec3& value, float speed) {
            const glm::vec3 before = value;
            ImGui::DragFloat3(label, &value.x, speed, 0.0f, 0.0f, "%.3f");
            if (ImGui::IsItemActivated()) document_.beginEdit(label);
            if (value != before) document_.previewTransform(object->id, transform);
            if (ImGui::IsItemDeactivatedAfterEdit()) document_.commitEdit();
        };
        transformField("位置", transform.position, 0.05f);
        transformField("旋转 (度)", transform.rotation, 0.25f);
        transformField("缩放", transform.scale, 0.02f);

        if (ImGui::Button("重置变换")) document_.resetTransform(object->id);
        ImGui::SameLine();
        if (ImGui::Button("复制变换")) transformClipboard_ = object->transform;
        if (transformClipboard_) {
            ImGui::SameLine();
            if (ImGui::Button("粘贴")) document_.setTransform(object->id, *transformClipboard_, "粘贴变换");
        }

        ImGui::SeparatorText("世界变换（只读）");
        const Transform3D world = document_.worldTransform(object->id);
        readOnlyVec3("世界位置", world.position);
        readOnlyVec3("世界旋转", world.rotation);
        readOnlyVec3("世界缩放", world.scale);
    }

    ImGui::SeparatorText("相机");
    ImGui::DragFloat3("相机位置", &document_.camera().position.x, 0.1f);
    ImGui::DragFloat3("相机旋转", &document_.camera().rotation.x, 0.25f);
    ImGui::DragFloat("视场角", &document_.camera().fov, 0.2f, 10.0f, 120.0f);
    ImGui::TextDisabled("左键拖动 XZ；Shift+左键拖动 Y\n右键旋转；Shift+右键/中键平移；滚轮前后");
    ImGui::End();
}

void EditorApplication::drawViewport(float x, float y, float width, float height) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin("GPU 场景视口", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    viewport_ = {position.x, position.y, std::max(1.0f, available.x), std::max(1.0f, available.y)};
    SDL_GPUTextureSamplerBinding* binding = renderer_.sceneBinding();
    if (binding != nullptr) {
        ImGui::Image(reinterpret_cast<ImTextureID>(binding), available);
        viewportHovered_ = ImGui::IsItemHovered();
        drawSelectionOverlay();
    } else {
        viewportHovered_ = false;
        ImGui::TextDisabled("GPU 场景纹理不可用");
    }
    ImGui::End();
}

void EditorApplication::drawSelectionOverlay() {
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRect({viewport_.x, viewport_.y},
                      {viewport_.x + viewport_.width, viewport_.y + viewport_.height},
                      IM_COL32(85, 99, 115, 255), 0.0f, 0, 1.0f);
    const scene_editor::SceneObject* object = document_.findObject(selectedId_);
    if (object == nullptr) return;

    const scene_editor::WorldAabb bounds = scene_editor::worldAabb(document_, *object);
    std::array<glm::vec2, 8> projected{};
    bool allVisible = true;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 point{
            (i & 1) ? bounds.maxX : bounds.minX,
            (i & 2) ? bounds.maxY : bounds.minY,
            (i & 4) ? bounds.maxZ : bounds.minZ
        };
        if (!scene_editor::projectToScreen(document_.camera(), point, viewport_, projected[i])) allVisible = false;
    }
    if (allVisible) {
        constexpr int edges[12][2] = {
            {0, 1}, {0, 2}, {0, 4}, {1, 3}, {1, 5}, {2, 3},
            {2, 6}, {3, 7}, {4, 5}, {4, 6}, {5, 7}, {6, 7}
        };
        for (const auto& edge : edges) {
            drawList->AddLine({projected[edge[0]].x, projected[edge[0]].y},
                              {projected[edge[1]].x, projected[edge[1]].y},
                              IM_COL32(255, 211, 74, 255), 1.5f);
        }
    }

    const glm::mat4 world = document_.worldMatrix(object->id);
    const glm::vec3 origin = glm::vec3(world[3]);
    const float axisLength = std::clamp(std::max({bounds.maxX - bounds.minX, bounds.maxY - bounds.minY,
                                                  bounds.maxZ - bounds.minZ}) * 0.45f, 0.6f, 2.0f);
    const ImU32 colors[3] = {IM_COL32(239, 83, 80, 255), IM_COL32(102, 220, 120, 255), IM_COL32(80, 150, 255, 255)};
    glm::vec2 originScreen;
    if (scene_editor::projectToScreen(document_.camera(), origin, viewport_, originScreen)) {
        for (int axis = 0; axis < 3; ++axis) {
            const glm::vec3 direction = glm::normalize(glm::vec3(world[axis]));
            glm::vec2 end;
            if (scene_editor::projectToScreen(document_.camera(), origin + direction * axisLength, viewport_, end)) {
                drawList->AddLine({originScreen.x, originScreen.y}, {end.x, end.y}, colors[axis], 2.5f);
                drawList->AddCircleFilled({end.x, end.y}, 4.0f, colors[axis]);
            }
        }
        drawList->AddCircleFilled({originScreen.x, originScreen.y}, 3.0f, IM_COL32(255, 255, 255, 255));
    }
}

void EditorApplication::drawStatus(float y, float width, float height) {
    ImGui::SetNextWindowPos({0.0f, y});
    ImGui::SetNextWindowSize({width, height});
    ImGui::Begin("状态", nullptr, kPanelFlags | ImGuiWindowFlags_NoScrollbar);
    ImGui::Text("%s%s", document_.dirty() ? "[未保存] " : "", status_.c_str());
    ImGui::End();
}

void EditorApplication::drawUi() {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    float menuHeight = 0.0f;
    drawMenuBar(menuHeight);
    constexpr float leftWidth = 270.0f;
    constexpr float rightWidth = 340.0f;
    constexpr float toolbarHeight = 48.0f;
    constexpr float statusHeight = 30.0f;
    const float centerWidth = std::max(80.0f, display.x - leftWidth - rightWidth);
    const float centerHeight = std::max(60.0f, display.y - menuHeight - toolbarHeight - statusHeight);

    drawHierarchy(0.0f, menuHeight, leftWidth, display.y - menuHeight - statusHeight);
    drawToolbar(leftWidth, menuHeight, centerWidth, toolbarHeight);
    drawViewport(leftWidth, menuHeight + toolbarHeight, centerWidth, centerHeight);
    drawInspector(display.x - rightWidth, menuHeight, rightWidth, display.y - menuHeight - statusHeight);
    drawStatus(display.y - statusHeight, display.x, statusHeight);
}
