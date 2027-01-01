#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <future>
#include <initializer_list>
#include <iterator>
#include <source_location>
#include <span>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
namespace vt::checks
{
// One subject of a check program. Name it on the command line to run it alone.
struct Topic
{
    const char* name;
    void (*run)();
};

inline std::atomic<int> failures = 0; // forEachParallel() counts them from several threads.

inline void expect(bool condition, const char* message,
                   std::source_location where = std::source_location::current())
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL [%s:%u]: %s\n", where.file_name(), where.line(), message);
        ++failures;
    }
}

inline bool near(float a, float b)
{
    return std::abs(a - b) < 1e-4f;
}

struct Near
{
    double actual, expected;
    double tolerance = 1e-4;
};

// All the numbers must match. A failure prints the ones that do not.
inline void expectNear(std::initializer_list<Near> values, const char* message,
                       std::source_location where = std::source_location::current())
{
    bool matches = true;
    for (const auto& [actual, expected, tolerance] : values)
        if (!(std::abs(actual - expected) < tolerance))
        {
            std::fprintf(stderr, "Expected %.9g, got %.9g\n", expected, actual);
            matches = false;
        }
    expect(matches, message, where);
}

template <typename Value> std::string printed(const Value& value)
{
    if constexpr (std::is_enum_v<Value>)
        return std::to_string(static_cast<long long>(value));
    else if constexpr (std::is_arithmetic_v<Value>)
    {
        char text[32];
        std::snprintf(text, sizeof text, "%.9g", static_cast<double>(value));
        return text;
    }
    else if constexpr (requires { value.has_value(); })
        return value ? printed(*value) : "nothing";
    else if constexpr (requires { value.x + value.y + value.z + value.w; })
        return "(" + printed(value.x) + ", " + printed(value.y) + ", " + printed(value.z) + ", " +
               printed(value.w) + ")";
    else if constexpr (requires { value.x + value.y + value.z; })
        return "(" + printed(value.x) + ", " + printed(value.y) + ", " + printed(value.z) + ")";
    else if constexpr (requires { value.x + value.y; })
        return "(" + printed(value.x) + ", " + printed(value.y) + ")";
    else
        return value;
}

// Compares numbers, enumerators, optional values, vectors in the plane or strings. A failure prints both.
template <typename Actual, typename Expected>
void expectEqual(const Actual& actual, const Expected& expected, const char* message,
                 std::source_location where = std::source_location::current())
{
    bool equal = false;
    if constexpr (std::is_integral_v<Actual> && std::is_integral_v<Expected>)
        equal = std::cmp_equal(actual, expected);
    else if constexpr (std::is_arithmetic_v<Actual> && std::is_arithmetic_v<Expected>)
        equal = static_cast<double>(actual) == static_cast<double>(expected);
    else
        equal = actual == expected;
    if (!equal)
        std::fprintf(stderr, "Expected %s, got %s\n", printed(expected).c_str(), printed(actual).c_str());
    expect(equal, message, where);
}

// Calls the body for 0, 1, ... count - 1 on all processor cores, in any order. For long loops over seeds.
// The calls must not share anything they change, except through expect() and atomics.
template <typename Body> void forEachParallel(std::uint32_t count, const Body& body)
{
    std::atomic<std::uint32_t> next = 0;
    std::vector<std::future<void>> workers;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i)
        workers.push_back(std::async(std::launch::async,
                                     [&]
                                     {
                                         for (auto index = next++; index < count; index = next++)
                                             body(index);
                                     }));
    for (auto& worker : workers)
        worker.get();
}

// Print the result and return the exit code of the program.
inline int finish(const char* suite)
{
    std::printf("%s checks: %s\n", suite, failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

// Run the topics named on the command line, or all of them without arguments.
inline int runTopics(const char* suite, std::span<const Topic> topics, int argc, char** argv)
{
    const std::span<char*> names(argv + 1, argc > 1 ? argc - 1 : 0);
    const auto named = [&](const Topic& topic)
    {
        return std::any_of(names.begin(), names.end(),
                           [&](const char* name) { return std::strcmp(name, topic.name) == 0; });
    };
    if (std::count_if(topics.begin(), topics.end(), named) != std::ssize(names))
    {
        std::fprintf(stderr, "Unknown or repeated topic. Available topics:\n");
        for (const auto& topic : topics)
            std::fprintf(stderr, "  %s\n", topic.name);
        return 2;
    }
    for (const auto& topic : topics)
        if (names.empty() || named(topic))
        {
            const auto started = std::chrono::steady_clock::now();
            try
            {
                topic.run();
            }
            catch (const std::exception& error)
            {
                std::fprintf(stderr, "%s: %s\n", topic.name, error.what());
                return 1;
            }
            const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - started;
            std::printf("%-20s %6.2f s\n", topic.name, seconds.count());
        }
    return finish(suite);
}
} // namespace vt::checks
