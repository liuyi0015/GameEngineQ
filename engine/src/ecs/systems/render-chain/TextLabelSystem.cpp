#include "TextLabelSystem.h"

#include <iostream>

#include <SDL3_ttf/SDL_ttf.h>

#include "../../Util.h"
#include "../../BaseComponents.h"
#include "../../comps/RenderComponents.h"
#include "../../comps/TextComponents.h"
#include "core/ResourceManager.hpp"

namespace {
    bool sameColor(const SDL_Color& a, const SDL_Color& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    // 字体统一从 ResourceManager 的类型缓存获取（键：路径#字号）；打开失败也缓存 nullptr 并只报错一次。
    // 共享缓存中的字体不由单个 TextLabelSystem 关闭，避免场景切换/多系统共用同一字体时被提前 TTF_CloseFont。
    TTF_Font* getCachedFont(const std::string& path, int size) {
        const std::string key = path + "#" + std::to_string(size);
        auto& fontCache = ResourceManager::getInstance().getCache<TTF_Font*>();
        if (fontCache.contains(key)) {
            return fontCache.get(key);
        }
        TTF_Font* font = TTF_OpenFont(path.c_str(), static_cast<float>(size));
        fontCache.set(key, font);
        if (font == nullptr) {
            std::cerr << "TextLabel 字体打开失败 " << path << " size=" << size << "：" << SDL_GetError() << std::endl;
        }
        return font;
    }

    // 清理某个存活实体 Drawable2DFlag 中指向指定 surface 的引用，防止系统释放 surface 后渲染器读到悬空指针。
    void clearSurfaceReference(ecs::Scene* scene, Entity entity, SDL_Surface* surface) {
        if (scene == nullptr || surface == nullptr || !ecs::isEntityAlive(scene, entity)) {
            return;
        }
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawable == nullptr) {
            return;
        }
        for (auto& [key, value] : drawable->material.passRecipeMap) {
            (void)key;
            if (auto* recipe = std::any_cast<SoftRecipe>(&value)) {
                if (recipe->surface == surface) {
                    recipe->surface = nullptr;
                }
            }
        }
    }
}

TextLabelSystem::~TextLabelSystem() {
    clearResources();
}

void TextLabelSystem::end() {
    clearResources();
}

void TextLabelSystem::clearResources() {
    // 只释放本系统拥有的文字 Surface；字体归 ResourceManager 共享缓存管理，不在此 TTF_CloseFont。
    for (auto& [entity, state] : states) {
        if (scene != nullptr) {
            clearSurfaceReference(scene, entity, state.surface);
        }
        if (state.surface != nullptr) {
            SDL_DestroySurface(state.surface);
        }
    }
    states.clear();
}

void TextLabelSystem::update(double deltaTime) {
    (void)deltaTime;
    std::unordered_set<Entity> activeLabels;
    const auto labelEntities = ecs::getEntities<TextLabelComp>(scene);
    activeLabels.reserve(labelEntities.size());

    for (Entity entity : labelEntities) {
        auto* label = ecs::getComponentPtr<TextLabelComp>(scene, entity);
        if (label == nullptr) continue;
        activeLabels.insert(entity);

        // Enabled{false} 时保持已有缓存但不重绘；重新显示时直接沿用缓存纹理。
        const auto* enabled = ecs::getComponentPtr<ecs::Enabled>(scene, entity);
        if (enabled != nullptr && !enabled->value) continue;

        LabelState& state = states[entity];
        const bool dirty = state.surface == nullptr ||
                           state.lastText != label->text ||
                           state.fontPath != label->fontPath ||
                           state.fontSize != label->fontSize ||
                           state.wrapWidth != label->wrapWidth ||
                           !sameColor(state.color, label->color);
        if (dirty) {
            // 先记录本次尝试的参数，避免文字非法导致每帧重复报错；内容再变时会重新触发 dirty。
            state.lastText = label->text;
            state.fontPath = label->fontPath;
            state.fontSize = label->fontSize;
            state.color = label->color;
            state.wrapWidth = label->wrapWidth;

            if (TTF_Font* font = getCachedFont(label->fontPath, label->fontSize)) {
                SDL_Surface* rendered = nullptr;
                if (!label->text.empty()) {
                    if (label->wrapWidth > 0) {
                        rendered = TTF_RenderText_Blended_Wrapped(font, label->text.c_str(),
                            label->text.size(), label->color, label->wrapWidth);
                    } else {
                        rendered = TTF_RenderText_Blended(font, label->text.c_str(), label->text.size(), label->color);
                    }
                    if (rendered == nullptr) {
                        std::cerr << "TextLabel 文字渲染失败 '" << label->text << "'：" << SDL_GetError() << std::endl;
                    }
                } else {
                    // 空字符串用 1x1 全透明 Surface，保证清空空文本后画面立即消失且引用安全。
                    rendered = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
                    if (rendered != nullptr) {
                        SDL_FillSurfaceRect(rendered, nullptr, SDL_MapSurfaceRGBA(rendered, 0, 0, 0, 0));
                    }
                }
                if (rendered != nullptr) {
                    if (state.surface != nullptr) {
                        SDL_DestroySurface(state.surface);
                    }
                    state.surface = rendered;
                }
            }
        }

        // 同步到渲染实体（复用 Render2DPass 的 surface 纹理缓存与像素哈希更新）。
        if (ecs::getComponentPtr<Drawable2DFlag>(scene, entity) == nullptr) {
            ecs::setComponent<Drawable2DFlag>(scene, entity, Drawable2DFlag{label->z_order, Material{}, Mesh{}});
        }
        auto* drawable = ecs::getComponentPtr<Drawable2DFlag>(scene, entity);
        if (drawable != nullptr) {
            drawable->z_order = label->z_order;
            auto it = drawable->material.passRecipeMap.find("2dprocess");
            SoftRecipe* recipe = (it != drawable->material.passRecipeMap.end())
                ? std::any_cast<SoftRecipe>(&it->second) : nullptr;
            if (recipe == nullptr) {
                drawable->material.passRecipeMap["2dprocess"] =
                    SoftRecipe{"2dprocess", {255, 255, 255, 255}, state.surface};
            } else {
                recipe->surface = state.surface;
            }
        }
    }

    // 清理 TextLabelComp 已被 removeComponent 移除的实体缓存（若实体已被 destroyEntity 直接销毁则无需再清引用）。
    for (auto it = states.begin(); it != states.end();) {
        if (!activeLabels.contains(it->first)) {
            if (scene != nullptr) {
                clearSurfaceReference(scene, it->first, it->second.surface);
            }
            if (it->second.surface != nullptr) {
                SDL_DestroySurface(it->second.surface);
            }
            it = states.erase(it);
        } else {
            ++it;
        }
    }
}
