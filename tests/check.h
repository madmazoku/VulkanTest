#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <source_location>
#include <span>
namespace vt::checks
{
// One subject of a check program. Name it on the command line to run it alone.
struct Topic
{
    const char* name;
    void (*run)();
};

inline int failures = 0;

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
            topic.run();
    return finish(suite);
}
} // namespace vt::checks
