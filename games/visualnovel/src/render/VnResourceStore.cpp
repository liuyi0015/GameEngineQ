#include "VnResourceStore.h"

#include <cmath>
#include <iostream>
#include <unordered_set>

#include <SDL3/SDL.h>

#include "core/SurfaceLoader.h"
#include "ecs/Scene.h"
#include "ecs/Util.h"
#include "ecs/comps/RenderComponents.h"

namespace vn {

    // 所有权说明：本类的 fonts / textures / labelCache / retiredSurfaces 里的每个非空裸指针都由本文件创建，
    // 也只在本文件里通过 TTF_CloseFont / SDL_DestroySurface 手动释放。
    VnResourceStore::~VnResourceStore() {
        for (auto& [id, f] : fonts) {
            if (f.font != nullptr) TTF_CloseFont(f.font);
        }
        fonts.clear();
        for (auto& [id, entry] : textures) {
            if (entry.surface != nullptr) SDL_DestroySurface(entry.surface);
        }
        textures.clear();
        for (auto& [key, lc] : labelCache) {
            if (lc.surface != nullptr) SDL_DestroySurface(lc.surface);
        }
        labelCache.clear();
        for (SDL_Surface* s : retiredSurfaces) {
            if (s != nullptr) SDL_DestroySurface(s);
        }
        retiredSurfaces.clear();
    }

    bool VnResourceStore::initDefaults(std::string* errorMessage) {
        if (defaultsInitialized) return true;
        // 与原作 engine_callbacks.lua 字体规划一致：f1 正文/标题(b.ttf)、f2 次级(b.ttf)、f3 书法(a.ttf)
        registerFont("f1", "assets/fonts/b.ttf", 46.0f);
        registerFont("f2", "assets/fonts/b.ttf", 32.0f);
        registerFont("f3", "assets/fonts/a.ttf", 34.0f);
        defaultsInitialized = true;
        return true;
    }

    bool VnResourceStore::registerFont(const std::string& fontId, const std::string& path, float size) {
        TTF_Font* f = TTF_OpenFont(path.c_str(), size);
        if (f == nullptr) {
            std::cerr << "[VN] 字体加载失败 " << path << " size=" << size << ": " << SDL_GetError() << std::endl;
            return false;
        }
        auto it = fonts.find(fontId);
        if (it != fonts.end() && it->second.font != nullptr) {
            TTF_CloseFont(it->second.font); // 旧字体由本文件释放
        }
        fonts[fontId] = FontEntry{f, path, size};
        return true;
    }

    TTF_Font* VnResourceStore::getFont(const std::string& fontId) {
        const auto it = fonts.find(fontId);
        return it != fonts.end() ? it->second.font : nullptr;
    }

    bool VnResourceStore::loadImageTexture(const std::string& id, const std::string& path, bool scriptManaged) {
        float origW = 0.0f, origH = 0.0f;
        SDL_Surface* rgba = surfaceutil::loadImageSurfaceRGBA(path, 1280, &origW, &origH);
        if (rgba == nullptr) {
            std::cerr << "[VN] 图片加载失败 " << path << ": " << SDL_GetError() << std::endl;
            return false;
        }

        auto it = textures.find(id);
        if (it != textures.end() && it->second.surface != nullptr) {
            retiredSurfaces.push_back(it->second.surface); // 帧末统一回收，避免场景实体还引用旧 surface 时悬空
        }
        textures[id] = ImageEntry{rgba, origW, origH, scriptManaged, ""};
        return true;
    }

    void VnResourceStore::unloadTexture(const std::string& id) {
        const auto it = textures.find(id);
        if (it != textures.end()) {
            if (it->second.surface != nullptr) retiredSurfaces.push_back(it->second.surface);
            textures.erase(it);
        }
    }

    bool VnResourceStore::renderTextTexture(const std::string& id, const std::string& fontId,
                                            const std::string& text, int wrapWidth) {
        TTF_Font* font = getFont(fontId);
        if (font == nullptr) {
            std::cerr << "[VN] 文本纹理使用的字体不存在: " << fontId << std::endl;
            return false;
        }
        SDL_Surface* s = surfaceutil::renderTextSurfaceWhite(font, text, wrapWidth);
        if (s == nullptr) {
            std::cerr << "[VN] 文本渲染失败: " << SDL_GetError() << std::endl;
            return false;
        }
        auto it = textures.find(id);
        if (it != textures.end() && it->second.surface != nullptr) {
            retiredSurfaces.push_back(it->second.surface);
        }
        const std::string key = fontId + "#" + std::to_string(wrapWidth) + "#" + text;
        textures[id] = ImageEntry{s, static_cast<float>(s->w), static_cast<float>(s->h), true, key};
        return true;
    }

    void VnResourceStore::syncResources(const std::vector<ResourceDecl>& decls) {
        std::unordered_map<std::string, const ResourceDecl*> byKey;
        for (const auto& d : decls) byKey[d.type + "|" + d.id] = &d;

        std::vector<std::string> toRemove;
        for (const auto& [id, entry] : textures) {
            if (!entry.scriptManaged) continue;
            const bool declaredImage = byKey.find("texture|" + id) != byKey.end();
            const bool declaredText = byKey.find("text|" + id) != byKey.end();
            if (!declaredImage && !declaredText) toRemove.push_back(id);
        }
        for (const auto& id : toRemove) unloadTexture(id);

        for (const auto& d : decls) {
            if (d.type == "texture") {
                if (textures.find(d.id) == textures.end()) {
                    loadImageTexture(d.id, d.path, true);
                }
            } else if (d.type == "font") {
                auto it = fonts.find(d.id);
                if (it == fonts.end() || it->second.path != d.path || it->second.size != d.size) {
                    registerFont(d.id, d.path, d.size > 0 ? d.size : 32.0f);
                }
            } else if (d.type == "text") {
                const std::string expectedKey = d.fontId + "#" + std::to_string(d.wrapWidth) + "#" + d.text;
                const auto it = textures.find(d.id);
                if (it == textures.end() || it->second.textKey != expectedKey) {
                    renderTextTexture(d.id, d.fontId, d.text, d.wrapWidth);
                }
            }
        }
    }

    SDL_Surface* VnResourceStore::getSurface(const std::string& textureId) const {
        const auto it = textures.find(textureId);
        return it != textures.end() ? it->second.surface : nullptr;
    }

    bool VnResourceStore::getOrigSize(const std::string& textureId, float& outW, float& outH) const {
        const auto it = textures.find(textureId);
        if (it == textures.end()) return false;
        outW = it->second.origW;
        outH = it->second.origH;
        return true;
    }

    void VnResourceStore::uiBeginFrame() {
        for (auto& [key, entry] : labelCache) entry.usedThisFrame = false;
    }

    SDL_Surface* VnResourceStore::uiLabelSurface(const std::string& fontId, const std::string& text,
                                                 int wrapWidth, int& outW, int& outH) {
        const std::string key = fontId + "|" + std::to_string(wrapWidth) + "|" + text;
        auto it = labelCache.find(key);
        if (it == labelCache.end()) {
            TTF_Font* font = getFont(fontId);
            if (font == nullptr) {
                outW = outH = 0;
                return nullptr;
            }
            SDL_Surface* s = surfaceutil::renderTextSurfaceWhite(font, text, wrapWidth);
            if (s == nullptr) {
                outW = outH = 0;
                return nullptr;
            }
            LabelCacheEntry entry{s, true};
            it = labelCache.emplace(key, entry).first;
        }
        it->second.usedThisFrame = true;
        if (it->second.surface != nullptr) {
            outW = it->second.surface->w;
            outH = it->second.surface->h;
        } else {
            outW = outH = 0;
        }
        return it->second.surface;
    }

    namespace {
        // 收集场景中所有 Drawable2DFlag 当前引用的源 surface 指针集合（含 Enabled=false 的实体）
        std::unordered_set<SDL_Surface*> collectReferencedSurfaces(ecs::Scene* scene) {
            std::unordered_set<SDL_Surface*> out;
            if (scene == nullptr) return out;
            for (Entity e : ecs::getEntities<Drawable2DFlag>(scene)) {
                const auto* d = ecs::getComponentPtr<Drawable2DFlag>(scene, e);
                if (d == nullptr) continue;
                for (const auto& [k, v] : d->material.passRecipeMap) {
                    (void)k;
                    if (const auto* r = std::any_cast<SoftRecipe>(&v)) {
                        if (r->surface != nullptr) out.insert(r->surface);
                    }
                }
            }
            return out;
        }
    }

    void VnResourceStore::uiEndFrame(ecs::Scene* scene) {
        const auto referenced = collectReferencedSurfaces(scene);
        for (auto it = labelCache.begin(); it != labelCache.end();) {
            if (!it->second.usedThisFrame && !referenced.contains(it->second.surface)) {
                if (it->second.surface != nullptr) SDL_DestroySurface(it->second.surface); // 本文件释放
                it = labelCache.erase(it);
            } else {
                ++it;
            }
        }
    }

    void VnResourceStore::collectRetiredSurfaces(ecs::Scene* scene) {
        const auto referenced = collectReferencedSurfaces(scene);
        std::vector<SDL_Surface*> keep;
        for (SDL_Surface* s : retiredSurfaces) {
            if (s == nullptr) continue;
            if (referenced.contains(s)) {
                keep.push_back(s);
            } else {
                SDL_DestroySurface(s); // 本文件手动释放
            }
        }
        retiredSurfaces = std::move(keep);
    }

    std::string VnResourceStore::measureTextSize(const std::string& fontId, const std::string& text,
                                                 int wrapWidth, int& outW, int& outH) {
        TTF_Font* font = getFont(fontId);
        if (font == nullptr) {
            return "未找到已注册字体 fontId: " + fontId;
        }
        const bool ok = wrapWidth > 0
            ? TTF_GetStringSizeWrapped(font, text.c_str(), text.size(), wrapWidth, &outW, &outH)
            : TTF_GetStringSize(font, text.c_str(), text.size(), &outW, &outH);
        return ok ? "" : std::string(SDL_GetError());
    }

} // namespace vn
