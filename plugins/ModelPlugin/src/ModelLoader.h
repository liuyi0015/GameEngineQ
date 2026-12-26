//
// ModelPlugin：OBJ 模型导入接口（渲染器无关）。
// 只输出纯几何顶点/三角形结构，不绑定任何特定渲染组件或第三方 tinyobj 类型；
// 后续对接具体渲染管线（GPU Mesh 或软渲染 Mesh）由上层按接口转换。
//

#ifndef GAMEENGINEQ_MODELLOADER_H
#define GAMEENGINEQ_MODELLOADER_H

#include <string>
#include <vector>

#include "glm/vec2.hpp"
#include "glm/vec3.hpp"

struct ModelVertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f};
    glm::vec2 uv{0.0f};
};

struct ModelSubmesh {
    std::string name;                    // OBJ 的 o/g 名称（无名时为空串）
    std::vector<ModelVertex> vertices;   // 展开后的角点顶点（每个 face corner 一项）
    std::vector<glm::uvec3> triangles;   // 三角形索引（下标指向本 submesh 的 vertices）
    std::vector<int> faceMaterialIds;    // 每个三角形对应的 OBJ 材质 id（无材质时为 -1）
};

struct ModelData {
    std::vector<ModelSubmesh> submeshes;
};

// 从 OBJ 文件加载模型（内部已做三角化与多 shape 拆分）。
// 成功返回 true；文件不存在/读取失败/解析失败返回 false 并填充 errorMessage（非空指针时），不抛异常。
bool loadObjModel(const std::string& path, ModelData& out, std::string* errorMessage = nullptr);

#endif //GAMEENGINEQ_MODELLOADER_H
