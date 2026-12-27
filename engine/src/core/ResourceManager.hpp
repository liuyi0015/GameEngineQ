#ifndef CLIONPROJECT_RESOURCEMANAGER_H
#define CLIONPROJECT_RESOURCEMANAGER_H

#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <vector>

// 多态基类，仅用于让 ResourceManager 统一持有任意类型的 ResourceCache。
class ResourceCacheBase {
public:
    virtual ~ResourceCacheBase() = default;
};

// 单个类型的资源缓存；资源类型与释放策略完全由使用方决定，核心不绑定具体资源类型。
// 【手动释放约定】缓存不自动释放裸指针（erase/clear/析构均只移除索引，不 delete / SDL_DestroySurface / TTF_CloseFont）。
// - 裸指针资源：由“创建该资源的文件/模块”在确认无人引用后手动释放。
// - std::shared_ptr 资源：可用 trash(key)（只把值复制进延迟箱、不移出缓存）+ erase(key) 后，在合适的时机显式调用
//   clearTrashBox() 释放引用计数；调用时机完全由业务手动决定，引擎不自动 flush。
template<typename T>
class ResourceCache : public ResourceCacheBase {
private:
    std::vector<T> _trashBox;
    std::unordered_map<std::string,T> m_cache;
public:
    void set(const std::string& key,const T& resource) {
        m_cache[key] = resource;
    }

    T get(const std::string& key) {
        auto it = m_cache.find(key);
        if (it != m_cache.end())  return it->second;
        return nullptr;
    }

    [[nodiscard]] bool contains(const std::string& key) const {
        return m_cache.find(key) != m_cache.end();
    }

    void erase(const std::string& key) {
        m_cache.erase(key);
    }
    // 把 key 当前对应的值复制到延迟箱（不移出缓存；key 不存在时什么都不做，不插入空项）
    void trash(const std::string& key) {
        const auto it = m_cache.find(key);
        if (it != m_cache.end()) _trashBox.push_back(it->second);
    }
    void clearTrashBox() {
        _trashBox.clear();
    }

    void clear() {
        m_cache.clear();
    }

    [[nodiscard]] size_t size() const {
        return m_cache.size();
    }

    // 获取所有资源的ID列表
    [[nodiscard]] std::vector<std::string> getAllIds() const {
        std::vector<std::string> ids;
        ids.reserve(m_cache.size());
        for (const auto& pair : m_cache) {
            ids.push_back(pair.first);
        }
        return ids;
    }
};

// 通用类型资源注册表：核心不预置任何固定资源类型（不硬编码贴图/字体/动画等类型）。
// 各模块（含插件）按需调用 getCache<T>()：同一类型 T 在进程内共享同一份缓存，不同模块也可按类型存取同一资源。
class ResourceManager {
private:
    std::unordered_map<std::type_index, std::unique_ptr<ResourceCacheBase>> m_caches;
    ResourceManager() = default;

public:
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;
    // 实现在 ResourceManager.cpp，确保 exe 和引擎 DLL 共享同一个注册表实例。
    static ResourceManager& getInstance();

    // 获取类型 T 对应的缓存（首次访问该类型时自动创建）。
    template <typename T>
    ResourceCache<T>& getCache() {
        auto& holder = m_caches[std::type_index(typeid(T))];
        if (!holder) {
            holder = std::make_unique<ResourceCache<T>>();
        }
        return *static_cast<ResourceCache<T>*>(holder.get());
    }
};

#endif //CLIONPROJECT_RESOURCEMANAGER_H
