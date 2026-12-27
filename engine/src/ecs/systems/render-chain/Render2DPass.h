#ifndef GAMEENGINEQ_RENDER2DPASS_H
#define GAMEENGINEQ_RENDER2DPASS_H

#include <cstdint>
#include <string>
#include <unordered_map>

#include "SDL3/SDL_gpu.h"
#include "SDL3/SDL_surface.h"

namespace ecs {
    class Scene;
}

// 动态 2D 贴图精灵 Pass：所有精灵共享同一个单位四边形网格，位置/尺寸/旋转通过 uniform 矩阵传入。
// 运行时 createEntity / destroyEntity 只影响当次 draw 遍历到的活体实体，不需要分配或回收每实体的 GPU 网格缓冲。
class Render2DPass {
private:
    struct TextureEntry {
        SDL_GPUTexture* texture = nullptr;
        int width = 0;
        int height = 0;
        uint64_t pixelHash = 0;
    };

    SDL_GPUDevice* device;
    SDL_Window* window;
    // 按 shader_pipeline 名字懒加载并缓存多条 2D 管线（默认 "texture"）
    std::unordered_map<std::string, SDL_GPUGraphicsPipeline*> pipelines;
    SDL_GPUSampler* sampler = nullptr;
    SDL_GPUBuffer* unitVertexBuffer = nullptr;
    SDL_GPUBuffer* unitIndexBuffer = nullptr;

    // 纯色兜底 1x1 白纹理（引擎自有）：surface 为空时采样它；贴图精灵传图片 surface 不受影响。
    SDL_Surface* whiteSurface = nullptr;

    // GPU 纹理按源 surface 共享：100 个同色方块引用同一 surface 也只建一张 GPU 纹理。
    // 键为源 surface 的地址值（渲染器不负责 destroy 外部 surface），当没有活体实体引用某源 surface 时清理对应 GPU 纹理。
    std::unordered_map<SDL_Surface*, TextureEntry> textures;

    bool createUnitQuad();
    SDL_GPUTexture* ensureTexture(SDL_Surface* surface);
    SDL_GPUGraphicsPipeline* getOrCreatePipeline(const std::string& name);

public:
    Render2DPass(SDL_GPUDevice* device, SDL_Window* window);
    ~Render2DPass();

    // clearTarget=false 时保留目标上已有像素（用于在 3D 场景之后叠加 2D HUD）；无可绘制实体时直接早退不清屏。
    void draw(ecs::Scene* scene, SDL_GPUTexture* targetTexture, SDL_GPUCommandBuffer* commandBuffer,
              bool clearTarget = true);
};

#endif // GAMEENGINEQ_RENDER2DPASS_H
