#pragma once

#include <cmath>
#include <stdexcept>
#include <string>

namespace testfw {
    using TestFunction = void (*)();

    bool registerTest(const char* name, TestFunction function);
    int runTests(int argc, char** argv);

    [[noreturn]] inline void fail(
        const std::string& message,
        const char* file,
        const int line) {
        throw std::runtime_error(
            message + "\n    at " + file + ":" + std::to_string(line));
    }
}

#define TESTFW_CONCAT_INNER(a, b) a##b
#define TESTFW_CONCAT(a, b) TESTFW_CONCAT_INNER(a, b)

#define TEST_CASE(name) \
    static void TESTFW_CONCAT(testFunction_, __LINE__)(); \
    static const bool TESTFW_CONCAT(testRegistered_, __LINE__) = \
        ::testfw::registerTest(name, &TESTFW_CONCAT(testFunction_, __LINE__)); \
    static void TESTFW_CONCAT(testFunction_, __LINE__)()

#define CHECK_TRUE(expression) \
    do { \
        if (!(expression)) { \
            ::testfw::fail("CHECK_TRUE failed: " #expression, __FILE__, __LINE__); \
        } \
    } while (false)

#define CHECK_FALSE(expression) CHECK_TRUE(!(expression))

#define CHECK_EQ(actual, expected) \
    do { \
        const auto& testfwActual = (actual); \
        const auto& testfwExpected = (expected); \
        if (!(testfwActual == testfwExpected)) { \
            ::testfw::fail( \
                "CHECK_EQ failed: " #actual " == " #expected, __FILE__, __LINE__); \
        } \
    } while (false)

#define CHECK_NEAR(actual, expected, epsilon) \
    do { \
        const double testfwActual = static_cast<double>(actual); \
        const double testfwExpected = static_cast<double>(expected); \
        const double testfwEpsilon = static_cast<double>(epsilon); \
        if (std::abs(testfwActual - testfwExpected) > testfwEpsilon) { \
            ::testfw::fail( \
                "CHECK_NEAR failed: " #actual " = " + std::to_string(testfwActual) + \
                ", expected " #expected " = " + std::to_string(testfwExpected), \
                __FILE__, __LINE__); \
        } \
    } while (false)

#define CHECK_THROWS_AS(expression, exceptionType) \
    do { \
        bool testfwCaughtExpectedException = false; \
        try { \
            expression; \
        } catch (const exceptionType&) { \
            testfwCaughtExpectedException = true; \
        } catch (...) { \
        } \
        if (!testfwCaughtExpectedException) { \
            ::testfw::fail( \
                "CHECK_THROWS_AS failed: " #expression " did not throw " #exceptionType, \
                __FILE__, __LINE__); \
        } \
    } while (false)
