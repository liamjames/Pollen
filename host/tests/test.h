// Pollen host tests: a minimal test runner. Tests register themselves with TEST(name);
// CHECK records a failure and carries on; METRIC prints a measured figure so the CI
// log shows the numbers behind each pass.
#pragma once
#include <cstdio>
#include <vector>

namespace test
{
struct Case
{
    const char* name;
    void (*fn)();
};
std::vector<Case>& Registry();
struct Registrar
{
    Registrar(const char* name, void (*fn)()) { Registry().push_back({name, fn}); }
};
void Fail(const char* file, int line, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
void Metric(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
} // namespace test

#define TEST(name)                                         \
    static void            name();                         \
    static test::Registrar name##_registrar(#name, name); \
    static void            name()

#define CHECK(cond)                                         \
    do                                                      \
    {                                                       \
        if(!(cond))                                         \
            test::Fail(__FILE__, __LINE__, "%s", #cond);    \
    } while(0)

#define CHECK_MSG(cond, ...)                                \
    do                                                      \
    {                                                       \
        if(!(cond))                                         \
            test::Fail(__FILE__, __LINE__, __VA_ARGS__);    \
    } while(0)

#define METRIC(...) test::Metric(__VA_ARGS__)
