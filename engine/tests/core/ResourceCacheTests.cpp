#include "TestFramework.h"

#include "core/ResourceManager.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

TEST_CASE("core/resource-cache handles lookup replacement and erasure") {
    ResourceCache<int*> cache;
    int first = 10;
    int second = 20;

    CHECK_FALSE(cache.contains("missing"));
    CHECK_EQ(cache.get("missing"), nullptr);

    cache.set("item", &first);
    CHECK_TRUE(cache.contains("item"));
    CHECK_EQ(cache.get("item"), &first);
    CHECK_EQ(cache.size(), 1u);

    cache.set("item", &second);
    CHECK_EQ(cache.get("item"), &second);
    CHECK_EQ(cache.size(), 1u);

    cache.erase("item");
    CHECK_FALSE(cache.contains("item"));
    CHECK_EQ(cache.get("item"), nullptr);
}

TEST_CASE("core/resource-cache returns every resource id") {
    ResourceCache<int*> cache;
    int value = 0;
    cache.set("alpha", &value);
    cache.set("beta", &value);

    const auto ids = cache.getAllIds();
    CHECK_EQ(ids.size(), 2u);
    CHECK_TRUE(std::find(ids.begin(), ids.end(), "alpha") != ids.end());
    CHECK_TRUE(std::find(ids.begin(), ids.end(), "beta") != ids.end());
}

TEST_CASE("core/resource-cache keeps trashed resources alive until cleanup") {
    ResourceCache<std::shared_ptr<int>> cache;
    auto resource = std::make_shared<int>(42);
    const std::weak_ptr<int> observer = resource;
    cache.set("item", resource);
    resource.reset();

    cache.trash("item");
    cache.erase("item");
    CHECK_FALSE(observer.expired());

    cache.clearTrashBox();
    CHECK_TRUE(observer.expired());
}
