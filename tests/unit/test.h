/*
 * Minimal unit test framework (no heap, no STL: it also runs under DOS).
 *
 *     TEST(name) { CHECK(expr); CHECK_STR(a, b); CHECK_INT(a, b); }
 *
 * Tests register themselves through static objects. Run the runner with
 * no argument for all tests, or with a test name to run that test only.
 */
#ifndef B16_TEST_H
#define B16_TEST_H

namespace b16test {

typedef void (*TestFn)();

struct TestCase {
    const char *name;
    TestFn fn;
    TestCase *next;
    TestCase(const char *n, TestFn f);
};

void fail(const char *file, int line, const char *msg);
void failStr(const char *file, int line, const char *expr,
             const char *got, const char *want);
void failInt(const char *file, int line, const char *expr, long got, long want);
bool strEq(const char *a, const char *b);

} // namespace b16test

#define TEST(name)                                              \
    static void test_##name();                                  \
    static b16test::TestCase reg_##name(#name, test_##name);    \
    static void test_##name()

#define CHECK(e) \
    do { if (!(e)) b16test::fail(__FILE__, __LINE__, #e); } while (0)

#define CHECK_STR(a, b)                                                     \
    do {                                                                    \
        const char *a_ = (a), *b_ = (b);                                    \
        if (!b16test::strEq(a_, b_))                                        \
            b16test::failStr(__FILE__, __LINE__, #a, a_, b_);               \
    } while (0)

#define CHECK_INT(a, b)                                                     \
    do {                                                                    \
        long a_ = (long)(a), b_ = (long)(b);                                \
        if (a_ != b_) b16test::failInt(__FILE__, __LINE__, #a, a_, b_);     \
    } while (0)

#endif
