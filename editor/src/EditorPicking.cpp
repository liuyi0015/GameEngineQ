#include "EditorPicking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include <glm/glm.hpp>

#include "transform/transform3d/Transform3DUtil.h"

namespace scene_editor {
namespace {

glm::mat4 viewProjection(const EditorCamera& camera, const ViewportRect& viewport) {
    Transform3D transform;
    transform.position = camera.position;
    transform.rotation = camera.rotation;
    const float aspect = viewport.width / viewport.height;
    return Transform3DUtil::matProject(camera.fov, aspect, camera.nearZ, camera.farZ) *
           Transform3DUtil::matCamera(transform);
}

glm::vec3 localHalfExtent(const SceneObject& object) {
    if (object.shape == "sphere") return glm::vec3(object.radius);
    return object.size * 0.5f;
}

struct PickBox {
    float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
    float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
    std::string objectId;
};

} // namespace

EditorRay cameraRay(const EditorCamera& camera, const glm::vec2& screenPoint, const ViewportRect& viewport) {
    EditorRay result;
    result.origin = camera.position;
    result.maxDistance = camera.farZ;
    if (!viewport.valid()) return result;

    const float localX = screenPoint.x - viewport.x;
    const float localY = screenPoint.y - viewport.y;
    const glm::vec2 ndc{
        localX / viewport.width * 2.0f - 1.0f,
        1.0f - localY / viewport.height * 2.0f
    };
    const glm::mat4 inverseVp = glm::inverse(viewProjection(camera, viewport));
    glm::vec4 nearPoint = inverseVp * glm::vec4(ndc, -1.0f, 1.0f);
    glm::vec4 farPoint = inverseVp * glm::vec4(ndc, 1.0f, 1.0f);
    if (std::abs(nearPoint.w) < 1e-8f || std::abs(farPoint.w) < 1e-8f) return result;
    nearPoint /= nearPoint.w;
    farPoint /= farPoint.w;
    const glm::vec3 direction = glm::vec3(farPoint) - glm::vec3(nearPoint);
    if (glm::length(direction) > 1e-8f) result.direction = glm::normalize(direction);
    return result;
}

WorldAabb worldAabb(const EditorDocument& document, const SceneObject& object) {
    const glm::vec3 half = localHalfExtent(object);
    const glm::mat4 world = document.worldMatrix(object.id);
    WorldAabb result;
    result.minX = result.minY = result.minZ = std::numeric_limits<float>::max();
    result.maxX = result.maxY = result.maxZ = std::numeric_limits<float>::lowest();
    for (int corner = 0; corner < 8; ++corner) {
        const glm::vec3 local{
            (corner & 1) ? half.x : -half.x,
            (corner & 2) ? half.y : -half.y,
            (corner & 4) ? half.z : -half.z
        };
        const glm::vec3 point = glm::vec3(world * glm::vec4(local, 1.0f));
        result.minX = std::min(result.minX, point.x);
        result.minY = std::min(result.minY, point.y);
        result.minZ = std::min(result.minZ, point.z);
        result.maxX = std::max(result.maxX, point.x);
        result.maxY = std::max(result.maxY, point.y);
        result.maxZ = std::max(result.maxZ, point.z);
    }
    return result;
}

std::optional<PickResult> pickObject(const EditorDocument& document, const EditorRay& ray) {
    std::vector<PickBox> boxes;
    boxes.reserve(document.objects().size());
    for (const SceneObject& object : document.objects()) {
        if (!object.enabled) continue;
        const WorldAabb bounds = worldAabb(document, object);
        boxes.push_back(PickBox{
            bounds.minX, bounds.minY, bounds.minZ,
            bounds.maxX, bounds.maxY, bounds.maxZ,
            object.id
        });
    }
    const gameengine::Ray3f query = gameengine::makeRay3f(
        {ray.origin.x, ray.origin.y, ray.origin.z},
        {ray.direction.x, ray.direction.y, ray.direction.z}, ray.maxDistance);
    const gameengine::RaycastHit3f hit = gameengine::raycastClosestAabb(query, boxes);
    if (!hit.hit || hit.colliderIndex == gameengine::RaycastHit3f::npos) return std::nullopt;
    return PickResult{
        boxes[hit.colliderIndex].objectId,
        {hit.point.x, hit.point.y, hit.point.z},
        hit.distance
    };
}

bool projectToScreen(const EditorCamera& camera, const glm::vec3& worldPosition,
                     const ViewportRect& viewport, glm::vec2& screenPoint) {
    if (!viewport.valid()) return false;
    const glm::vec4 clip = viewProjection(camera, viewport) * glm::vec4(worldPosition, 1.0f);
    if (clip.w <= 1e-6f) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f) return false;
    screenPoint = {
        viewport.x + (ndc.x * 0.5f + 0.5f) * viewport.width,
        viewport.y + (0.5f - ndc.y * 0.5f) * viewport.height
    };
    return true;
}

bool intersectPlane(const EditorRay& ray, const glm::vec3& planePoint, const glm::vec3& planeNormal,
                    glm::vec3& intersection) {
    const glm::vec3 normal = glm::normalize(planeNormal);
    const float denominator = glm::dot(ray.direction, normal);
    if (std::abs(denominator) < 1e-6f) return false;
    const float distance = glm::dot(planePoint - ray.origin, normal) / denominator;
    if (distance < 0.0f || distance > ray.maxDistance) return false;
    intersection = ray.origin + ray.direction * distance;
    return true;
}

float snapValue(float value, float step) {
    if (!(step > 1e-6f)) return value;
    return std::round(value / step) * step;
}

glm::vec3 snapTranslation(const glm::vec3& value, float step, bool verticalOnly) {
    if (verticalOnly) return {value.x, snapValue(value.y, step), value.z};
    return {snapValue(value.x, step), value.y, snapValue(value.z, step)};
}

bool TranslateDrag::begin(const EditorDocument& document, const std::string& objectId,
                          const glm::vec2& screenPoint, const ViewportRect& viewport, bool verticalOnly) {
    end();
    if (document.findObject(objectId) == nullptr) return false;
    const Transform3D world = document.worldTransform(objectId);
    const EditorRay ray = cameraRay(document.camera(), screenPoint, viewport);
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    if (verticalOnly) {
        normal = world.position - document.camera().position;
        normal.y = 0.0f;
        if (glm::length(normal) < 1e-5f) normal = {0.0f, 0.0f, 1.0f};
        normal = glm::normalize(normal);
    }
    glm::vec3 intersection;
    if (!intersectPlane(ray, world.position, normal, intersection)) return false;
    active_ = true;
    verticalOnly_ = verticalOnly;
    objectId_ = objectId;
    startWorld_ = world.position;
    startIntersection_ = intersection;
    planeNormal_ = normal;
    return true;
}

bool TranslateDrag::update(const EditorDocument& document, const glm::vec2& screenPoint,
                           const ViewportRect& viewport, float snapStep, Transform3D& localTransform) const {
    if (!active_) return false;
    const SceneObject* object = document.findObject(objectId_);
    if (object == nullptr) return false;
    const EditorRay ray = cameraRay(document.camera(), screenPoint, viewport);
    glm::vec3 intersection;
    if (!intersectPlane(ray, startWorld_, planeNormal_, intersection)) return false;
    glm::vec3 delta = intersection - startIntersection_;
    if (verticalOnly_) delta = {0.0f, delta.y, 0.0f};
    else delta.y = 0.0f;
    glm::vec3 worldPosition = startWorld_ + delta;
    if (verticalOnly_) worldPosition.y = snapValue(worldPosition.y, snapStep);
    else {
        worldPosition.x = snapValue(worldPosition.x, snapStep);
        worldPosition.z = snapValue(worldPosition.z, snapStep);
    }
    localTransform = object->transform;
    localTransform.position = document.worldToLocalPosition(objectId_, worldPosition);
    return true;
}

} // namespace scene_editor
