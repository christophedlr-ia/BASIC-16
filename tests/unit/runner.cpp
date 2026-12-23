#include <stdio.h>
#include <string.h>

#include "test.h"

namespace b16test {

static TestCase *head = 0;
static TestCase *tail = 0;
static int failures = 0;

TestCase::TestCase(const char *n, TestFn f) : name(n), fn(f), next(0)
{
    if (tail)
        tail->next = this;
    else
        head = this;
    tail = this;
}

void fail(const char *file, int line, const char *msg)
{
    printf("  %s(%d): CHECK failed: %s\n", file, line, msg);
    ++failures;
}

void failStr(const char *file, int line, const char *expr,
             const char *got, const char *want)
{
    printf("  %s(%d): %s is \"%s\", expected \"%s\"\n", file, line, expr,
           got ? got : "(null)", want ? want : "(null)");
    ++failures;
}

void failInt(const char *file, int line, const char *expr, long got, long want)
{
    printf("  %s(%d): %s is %ld, expected %ld\n", file, line, expr, got, want);
    ++failures;
}

bool strEq(const char *a, const char *b)
{
    if (a == 0 || b == 0)
        return a == b;
    return strcmp(a, b) == 0;
}

} // namespace b16test

using namespace b16test;

int main(int argc, char **argv)
{
    const char *only = argc > 1 ? argv[1] : 0;
    int run = 0, failed = 0;

    for (TestCase *t = head; t; t = t->next) {
        if (only && strcmp(only, t->name) != 0)
            continue;
        int before = failures;
        t->fn();
        ++run;
        if (failures != before) {
            ++failed;
            printf("FAIL %s\n", t->name);
        }
    }
    if (only && run == 0) {
        printf("No test named %s\n", only);
        return 1;
    }
    printf("%d test(s), %d failed\n", run, failed);
    return failed ? 1 : 0;
}
