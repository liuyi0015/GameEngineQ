#include "TestFramework.h"

#include <exception>
#include <iostream>
#include <string>
#include <vector>

namespace {
    struct TestCase {
        const char* name;
        testfw::TestFunction function;
    };

    std::vector<TestCase>& registry() {
        static std::vector<TestCase> tests;
        return tests;
    }
}

namespace testfw {
    bool registerTest(const char* name, const TestFunction function) {
        registry().push_back({name, function});
        return true;
    }

    int runTests(const int argc, char** argv) {
        std::string filter;
        bool listOnly = false;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--list") {
                listOnly = true;
            } else if (argument == "--help") {
                std::cout << "Usage: GameEngineQTests [name-filter] [--list]\n";
                return 0;
            } else if (filter.empty()) {
                filter = argument;
            }
        }

        int selected = 0;
        int failed = 0;
        for (const auto& test : registry()) {
            const std::string name = test.name;
            if (!filter.empty() && name.find(filter) == std::string::npos) {
                continue;
            }
            ++selected;
            if (listOnly) {
                std::cout << name << '\n';
                continue;
            }

            try {
                test.function();
                std::cout << "[PASS] " << name << '\n';
            } catch (const std::exception& error) {
                ++failed;
                std::cerr << "[FAIL] " << name << "\n    " << error.what() << '\n';
            } catch (...) {
                ++failed;
                std::cerr << "[FAIL] " << name << "\n    unknown exception\n";
            }
        }

        if (listOnly) {
            std::cout << selected << " test(s) listed.\n";
        } else {
            std::cout << selected - failed << "/" << selected << " test(s) passed.\n";
        }
        if (selected == 0) {
            std::cerr << "No tests matched the filter.\n";
            return 2;
        }
        return failed == 0 ? 0 : 1;
    }
}
