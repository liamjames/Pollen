// Pollen host tests: runner. Usage: tests [substring]  (runs the tests whose name contains it)
#include <cstdarg>
#include <cstring>
#include "test.h"

namespace test
{
std::vector<Case>& Registry()
{
    static std::vector<Case> r;
    return r;
}
static int failures_in_case = 0;

void Fail(const char* file, int line, const char* fmt, ...)
{
    std::printf("    FAIL %s:%d: ", file, line);
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
    ++failures_in_case;
}
void Metric(const char* fmt, ...)
{
    std::printf("    ");
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
}
} // namespace test

int main(int argc, char** argv)
{
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int         run = 0, failed = 0;
    for(const test::Case& c : test::Registry())
    {
        if(filter && !std::strstr(c.name, filter))
            continue;
        std::printf("%s\n", c.name);
        test::failures_in_case = 0;
        c.fn();
        ++run;
        if(test::failures_in_case)
            ++failed;
        std::printf("  %s\n", test::failures_in_case ? "FAILED" : "ok");
    }
    std::printf("\n%d tests, %d failed\n", run, failed);
    return failed ? 1 : (run ? 0 : 1);
}
