#pragma once

// Minimal self-registering test framework for the JUCE-free EngineTests
// executable. Usage:
//
//   TEST_CASE ("NoteStateTracker: sustain holds notes")
//   {
//       CHECK (a == b);
//       CHECK_NEAR (x, 1.0, 1e-6);
//       REQUIRE (ptr != nullptr);   // aborts this test case on failure
//   }

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace TestFramework {

struct TestCase
{
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar
{
    Registrar (const char* name, std::function<void()> fn) { registry().push_back ({ name, std::move (fn) }); }
};

struct State
{
    int checks = 0;
    int failures = 0;
    bool currentFailed = false;
};

inline State& state()
{
    static State s;
    return s;
}

struct RequireFailed {};

inline void reportFailure (const char* file, int line, const std::string& what)
{
    auto& s = state();
    ++s.failures;
    s.currentFailed = true;
    std::cout << "    FAILED " << file << ":" << line << "  " << what << std::endl;
}

/** Runs all registered tests whose name contains `filter` (nullptr = all). Returns a process exit code. */
inline int runAll (const char* filter, const char* title)
{
    auto& s = state();
    int run = 0, failedCases = 0;

    std::cout << "========================================" << std::endl;
    std::cout << title << std::endl;
    std::cout << "========================================" << std::endl;

    for (const auto& tc : registry())
    {
        if (filter != nullptr && std::string (tc.name).find (filter) == std::string::npos)
            continue;

        ++run;
        s.currentFailed = false;
        std::cout << "[ RUN  ] " << tc.name << std::endl;

        try
        {
            tc.fn();
        }
        catch (const RequireFailed&)
        {
        }
        catch (const std::exception& e)
        {
            reportFailure (__FILE__, __LINE__, std::string ("unexpected exception: ") + e.what());
        }

        if (s.currentFailed)
        {
            ++failedCases;
            std::cout << "[ FAIL ] " << tc.name << std::endl;
        }
    }

    std::cout << std::endl
              << "Test cases: " << run << "  passed: " << (run - failedCases) << "  failed: " << failedCases
              << "  (checks: " << s.checks << ", failed checks: " << s.failures << ")" << std::endl;

    return failedCases == 0 && run > 0 ? 0 : 1;
}

} // namespace TestFramework

#define TF_CONCAT_INNER(a, b) a##b
#define TF_CONCAT(a, b) TF_CONCAT_INNER (a, b)

#define TEST_CASE(name)                                                                    \
    static void TF_CONCAT (tf_test_fn_, __LINE__)();                                       \
    static TestFramework::Registrar TF_CONCAT (tf_registrar_, __LINE__) (name, &TF_CONCAT (tf_test_fn_, __LINE__)); \
    static void TF_CONCAT (tf_test_fn_, __LINE__)()

#define CHECK(expr)                                                                        \
    do {                                                                                   \
        ++TestFramework::state().checks;                                                   \
        if (! (expr)) TestFramework::reportFailure (__FILE__, __LINE__, "CHECK(" #expr ")"); \
    } while (false)

#define REQUIRE(expr)                                                                      \
    do {                                                                                   \
        ++TestFramework::state().checks;                                                   \
        if (! (expr)) {                                                                    \
            TestFramework::reportFailure (__FILE__, __LINE__, "REQUIRE(" #expr ")");      \
            throw TestFramework::RequireFailed{};                                          \
        }                                                                                  \
    } while (false)

#define CHECK_EQ(a, b)                                                                     \
    do {                                                                                   \
        ++TestFramework::state().checks;                                                   \
        const auto tf_a = (a); const auto tf_b = (b);                                      \
        if (! (tf_a == tf_b)) {                                                            \
            std::ostringstream tf_os;                                                      \
            tf_os << "CHECK_EQ(" #a ", " #b ")  got " << tf_a << " vs " << tf_b;           \
            TestFramework::reportFailure (__FILE__, __LINE__, tf_os.str());                \
        }                                                                                  \
    } while (false)

#define CHECK_NEAR(a, b, tol)                                                              \
    do {                                                                                   \
        ++TestFramework::state().checks;                                                   \
        const double tf_a = static_cast<double> (a);                                       \
        const double tf_b = static_cast<double> (b);                                       \
        if (! (std::abs (tf_a - tf_b) <= static_cast<double> (tol))) {                     \
            std::ostringstream tf_os;                                                      \
            tf_os << "CHECK_NEAR(" #a ", " #b ")  got " << tf_a << " vs " << tf_b;         \
            TestFramework::reportFailure (__FILE__, __LINE__, tf_os.str());                \
        }                                                                                  \
    } while (false)
