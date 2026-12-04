#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace ShadowTest
{

struct TestCase
{
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& Registry()
{
    static std::vector<TestCase> cases;
    return cases;
}

inline int& FailureCount()
{
    static int failures = 0;
    return failures;
}

struct AutoRegister
{
    AutoRegister(const char* name, std::function<void()> fn)
    {
        Registry().push_back({name, std::move(fn)});
    }
};

inline void ReportFailure(const char* expr, const char* file, int line, const std::string& extra = {})
{
    ++FailureCount();
    std::fprintf(stderr, "  [FAIL] %s:%d: %s", file, line, expr);
    if (!extra.empty())
    {
        std::fprintf(stderr, " (%s)", extra.c_str());
    }
    std::fprintf(stderr, "\n");
}

inline int RunAll()
{
    int passed = 0;
    int failed = 0;
    for (const auto& tc : Registry())
    {
        const int before = FailureCount();
        tc.fn();
        if (FailureCount() == before)
        {
            ++passed;
            std::printf("[PASS] %s\n", tc.name.c_str());
        }
        else
        {
            ++failed;
            std::printf("[FAIL] %s\n", tc.name.c_str());
        }
    }
    std::printf("\nSummary: %d passed, %d failed (%zu total)\n", passed, failed, Registry().size());
    return failed == 0 ? 0 : 1;
}

} // namespace ShadowTest

#define TEST_CASE(name)                                                                                                \
    static void TestFn_##name();                                                                                       \
    static ::ShadowTest::AutoRegister TestReg_##name(#name, TestFn_##name);                                            \
    static void TestFn_##name()

#define EXPECT_TRUE(cond)                                                                                              \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(cond))                                                                                                   \
        {                                                                                                              \
            ::ShadowTest::ReportFailure(#cond, __FILE__, __LINE__);                                                    \
        }                                                                                                              \
    } while (false)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b)                                                                                                \
    do                                                                                                                 \
    {                                                                                                                  \
        const auto _va = (a);                                                                                          \
        const auto _vb = (b);                                                                                          \
        if (!(_va == _vb))                                                                                             \
        {                                                                                                              \
            std::ostringstream _oss;                                                                                   \
            _oss << "got " << _va << ", expected " << _vb;                                                             \
            ::ShadowTest::ReportFailure(#a " == " #b, __FILE__, __LINE__, _oss.str());                                 \
        }                                                                                                              \
    } while (false)

#define EXPECT_NEAR(a, b, eps)                                                                                         \
    do                                                                                                                 \
    {                                                                                                                  \
        const double _va = static_cast<double>(a);                                                                     \
        const double _vb = static_cast<double>(b);                                                                     \
        if (std::fabs(_va - _vb) > (eps))                                                                              \
        {                                                                                                              \
            std::ostringstream _oss;                                                                                   \
            _oss << "got " << _va << ", expected " << _vb << " +/- " << (eps);                                         \
            ::ShadowTest::ReportFailure(#a " ~= " #b, __FILE__, __LINE__, _oss.str());                                 \
        }                                                                                                              \
    } while (false)
