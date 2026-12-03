#include "TestFixtures.h"

namespace {

// Proves conditionalExpression is required: master throws until implemented.
TEST(Compiler, ternaryBasicTrue) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1 ? 10 : 20;
            printf("%d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("10");
}

TEST(Compiler, ternaryBasicFalse) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 0 ? 10 : 20;
            printf("%d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("20");
}

TEST(Compiler, ternaryWithVariables) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int x;
            int y;
            int z;
            x = 5;
            y = 3;
            z = (x > y) ? x : y;
            printf("%d", z);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5");
}

TEST(Compiler, ternaryNested) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1 ? (0 ? 1 : 2) : 3;
            printf("%d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2");
}

TEST(Compiler, ternaryInExpression) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 2 + (1 ? 3 : 4);
            printf("%d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5");
}

TEST(Compiler, ternaryOnlyOneArmEvaluated) {
    // Side effects: only the selected arm must run (via assignment to out).
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int out;
            int unused;
            out = 0;
            unused = 1 ? (out = 7) : (out = 9);
            printf("%d %d", out, unused);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("7 7");
}

// Global init folds constant ternary via evaluateConstant.
TEST(Compiler, ternaryConstantGlobalInit) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int g = 1 ? 4 : 5;

        int main() {
            printf("%d", g);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4");
}

// Selected arm's false path must not execute either.
TEST(Compiler, ternaryFalseArmOnly) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int out;
            int unused;
            out = 0;
            unused = 0 ? (out = 7) : (out = 9);
            printf("%d %d", out, unused);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("9 9");
}

// C 6.5.15: array arms decay; different lengths are still pointer-compatible.
TEST(Compiler, ternaryDecaysDifferentLengthStringArrays) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            const char *p = 1 ? "short" : "much longer string";
            const char *q = 0 ? "short" : "much longer string";
            printf("%s %s", p, q);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("short much longer string");
}

// Git usage tables: const char *const usage_a[] vs usage_b[] of different N.
TEST(Compiler, ternaryDecaysDifferentLengthPointerArrays) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        static const char *const usage_a[] = { "a", "b", 0 };
        static const char *const usage_b[] = { "x", 0 };
        int main(void) {
            const char *const *u = 1 ? usage_a : usage_b;
            const char *const *v = 0 ? usage_a : usage_b;
            printf("%s %s", u[0], v[0]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("a x");
}

// Git worktree shape: argv (pointer) vs compound array arm.
TEST(Compiler, ternaryPointerVsArrayOfPointers) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(int argc, const char **argv) {
            const char *self[] = { "self", 0 };
            const char **p = argc > 1 ? argv : self;
            printf("%s", p[0]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("self");
}

// Function designators in ternary arms decay to pointers.
TEST(Compiler, ternaryFunctionDesignatorArms) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        static int one(void) { return 1; }
        static int two(void) { return 2; }
        int main(void) {
            int (*fp)(void) = 1 ? one : two;
            printf("%d", fp());
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1");
}

// Git oidmap shape: cond ? free : NULL is a function pointer, not void*.
TEST(Compiler, ternaryFunctionPointerVsNull) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        static void freer(void *p) { (void)p; }
        int main(void) {
            void (*fp)(void *) = 1 ? freer : 0;
            void (*gp)(void *) = 0 ? freer : 0;
            printf("%d %d", fp != 0, gp == 0);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1");
}

// Git hook shape: struct* && function-pointer as logical scalars.
TEST(Compiler, logicalAndStructPointerAndFunctionPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct O {
            void *(*alloc)(void *);
            void *ctx;
        };
        static void *my_alloc(void *p) { return p; }
        int main(void) {
            struct O o;
            int x;
            o.alloc = my_alloc;
            o.ctx = &x;
            if (&o && o.alloc) {
                void *p = o.alloc(o.ctx);
                printf("%d", p == &x);
            }
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1");
}

TEST(Compiler, conditionalConvertsArmsToTheResultType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        void *memcpy(void *, const void *, unsigned long);
        volatile int one = 1;
        volatile int zero = 0;
        unsigned long long big = 18446744073709551516ull;
        int main() {
            unsigned __int128 top = (unsigned __int128)1 << 127;
            __int128 neg = -((__int128)1 << 70);
            double pz[2] = { 1.0, 2.0 };
            _Complex double z;
            memcpy(&z, pz, sizeof z);
            double a = one ? big : 1.0;
            float b = one ? big : 1.0f;
            long double c = one ? big : 1.0L;
            double d = zero ? 1.0 : big;
            double e = one ? top : 1.0;
            double f = one ? neg : 1.0;
            _Complex double w = one ? big : z;
            double ow[2];
            memcpy(ow, &w, sizeof ow);
            printf("%g %g %Lg %g %g %g %g %g", a, b, c, d, e, f, ow[0], ow[1]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1.84467e+19 1.84467e+19 1.84467e+19 1.84467e+19 1.70141e+38 -1.18059e+21 1.84467e+19 0");
}

TEST(Compiler, constantConditionalHasTheArmsCommonType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        enum { K = (int)(((1u ? 3856911228u : 0UL) + 2375356088u) % 13u) };
        char g[((0 ? 0UL : 4000000000u) + 4000000000u) % 13u + 1u];
        int main(void) {
            char a[((1 ? 4000000000u : sizeof(char)) * 3u) % 13u + 1u];
            printf("%d %lu %lu %lu", K, (unsigned long)sizeof g, (unsigned long)sizeof a,
                (unsigned long)(((1u ? 3856911228u : 0UL) + 2375356088u) % 13u));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 6 2 2");
}

TEST(Compiler, constantConditionalTakesTheTypeOfAnArmThatDoesNotFold) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int v;
        char a[(1 ? -1 : sizeof v) > 0 ? 2 : 1];
        enum { K = (1 ? -1 : sizeof v) > 0 };
        enum { G = (1 ? -1 : _Generic(0, int: 0u)) > 0 };
        enum { X = (1 ? -1 : 1UL / 0) > 0 };
        char b[(1 ? -1 : 1UL % 0) > 0 ? 2 : 1];
        int main(void) {
            int r = 0;
            switch (1) { case (1 ? -1 : sizeof v) > 0: r = 1; break; default: r = 0; }
            printf("%lu %d %d %d %d %lu", (unsigned long)sizeof a, K, G, r, X, (unsigned long)sizeof b);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 1 1 1 1 2");
}

} // namespace
