#ifndef GAMEENGINEQ_VN_RESOURCE_STORE_H
#define GAMEENGINEQ_VN_RESOURCE_STORE_H

namespace ecs {
    class Scene;
}

#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL_surface.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "../core/VnTypes.h"

namespace vn {

    // 视觉小说运行期的字体、图片与文本纹理持有者（全部以 SDL_Surface* 提供给普通 ECS 实体材质）。
    // 【手动释放约定：哪个文件创建，哪个文件释放】
    // - 本文件通过 surfaceutil::loadImageSurfaceRGBA / renderTextSurfaceWhite 和 TTF_OpenFont 创建的 surface 与字体，
    //   全部由本文件（VnResourceStore.cpp）手动释放（析构 / 替换时放入退休列表 / unloadTexture），不塞进全局 ResourceManager。
    // - 纯色块不持有白图：直接使用引擎 Entity2DUtil 的 surface=nullptr 内置白图约定。
    // - 文字统一白色光栅化，染色/透明度由 2d_tint 材质 frag_params 乘色完成，hover 换色不重新光栅化。
    // - 超大图片加载时等比缩小（最长边 <= 1280），origW/origH 记录原图像素尺寸用于 srcrect 归一化 UV 计算。
    class VnResourceStore {
    public:
        struct ImageEntry {
            SDL_Surface* surface = nullptr;
            float origW = 0.0f;
            float origH = 0.0f;
            bool scriptManaged = false; // 是否来自 state.resourceDeclarations（读档/回滚同步时可卸载）
            std::string textKey;        // 文本纹理的 fontId#wrap#text 指纹，用于判断是否需要重绘
        };

        VnResourceStore() = default;
        ~VnResourceStore();

        VnResourceStore(const VnResourceStore&) = delete;
        VnResourceStore& operator=(const VnResourceStore&) = delete;

        // 初始化内置字体 f1/f2/f3（字体由本文件 TTF_OpenFont 打开、析构 TTF_CloseFont 关闭）
        bool initDefaults(std::string* errorMessage = nullptr);

        // 与 state.resourceDeclarations 同步：确保声明的图片/文本/自定义字体已加载，卸载不再声明的脚本纹理
        void syncResources(const std::vector<ResourceDecl>& decls);

        TTF_Font* getFont(const std::string& fontId);
        // 注册或替换字体（旧字体若存在则由本文件立即 TTF_CloseFont 释放）
        bool registerFont(const std::string& fontId, const std::string& path, float size);

        bool loadImageTexture(const std::string& id, const std::string& path, bool scriptManaged = true);
        void unloadTexture(const std::string& id);

        // 把文本渲染进指定纹理 id（供 DrawInfo.textureId 引用）
        bool renderTextTexture(const std::string& id, const std::string& fontId,
                               const std::string& text, int wrapWidth);

        SDL_Surface* getSurface(const std::string& textureId) const;
        bool getOrigSize(const std::string& textureId, float& outW, float& outH) const;

        // UI 标签文本 surface（带缓存 + 帧末手动回收：本帧未使用且未被场景中任何实体引用的缓存文字 surface 由本文件释放）
        void uiBeginFrame();
        SDL_Surface* uiLabelSurface(const std::string& fontId, const std::string& text,
                                    int wrapWidth, int& outW, int& outH);
        void uiEndFrame(ecs::Scene* scene);
        // 释放已被替换/卸载的 surface（仍被场景中实体引用的留到后续帧再释放）
        void collectRetiredSurfaces(ecs::Scene* scene);

        // 测量已注册字体渲染文本的尺寸（复用缓存字体，不重复打开/关闭字体文件）
        std::string measureTextSize(const std::string& fontId, const std::string& text,
                                    int wrapWidth, int& outW, int& outH);

    private:
        struct FontEntry {
            TTF_Font* font = nullptr;
            std::string path;
            float size = 0.0f;
        };
        struct LabelCacheEntry {
            SDL_Surface* surface = nullptr;
            bool usedThisFrame = false;
        };

        std::unordered_map<std::string, FontEntry> fonts;
        std::unordered_map<std::string, ImageEntry> textures;
        std::unordered_map<std::string, LabelCacheEntry> labelCache;
        std::vector<SDL_Surface*> retiredSurfaces;
        bool defaultsInitialized = false;
    };

} // namespace vn

#endif // GAMEENGINEQ_VN_RESOURCE_STORE_H
