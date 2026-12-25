#include "TestFramework.h"

#include "core/Context.hpp"

#include <stdexcept>
#include <string>

TEST_CASE("core/context returns the stored value") {
    auto& context = ApplicationContext::getInstance();
    context.set("test.context.integer", 42);
    context.set("test.context.string", std::string("ready"));

    CHECK_EQ(context.get<int>("test.context.integer"), 42);
    CHECK_EQ(context.get<std::string>("test.context.string"), "ready");
}

TEST_CASE("core/context replaces an existing value") {
    auto& context = ApplicationContext::getInstance();
    context.set("test.context.replace", 1);
    context.set("test.context.replace", 2);

    CHECK_EQ(context.get<int>("test.context.replace"), 2);
}

TEST_CASE("core/context reports a missing key") {
    CHECK_THROWS_AS(
        ApplicationContext::getInstance().get<int>("test.context.missing"),
        std::runtime_error);
}

TEST_CASE("core/context reports a type mismatch") {
    auto& context = ApplicationContext::getInstance();
    context.set("test.context.type", 7);

    CHECK_THROWS_AS(context.get<std::string>("test.context.type"), std::runtime_error);
}
