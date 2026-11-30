#include "TestFixtures.h"

namespace {

TEST(Compiler, assignArrayToPointerReadsFirstElement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[3];
            int *p;
            a[0] = 4;
            a[1] = 5;
            a[2] = 6;
            p = a;
            printf("%d %d %d", p[0], p[1], p[2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 5 6");
}

TEST(Compiler, storeThroughDecayedPointerWritesArray) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[2];
            int *p;
            a[0] = 1;
            a[1] = 2;
            p = a;
            p[1] = 9;
            printf("%d %d", a[0], a[1]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 9");
}

TEST(Compiler, comparePointerToArrayBothOrders) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[2];
            int *p;
            a[0] = 0;
            a[1] = 0;
            p = a;
            printf("%d %d %d", p == a, a == p, p != a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 0");
}

TEST(Compiler, comparePointerToOtherArrayIsUnequal) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[2];
            int b[2];
            int *p;
            a[0] = 0;
            b[0] = 0;
            p = a;
            printf("%d %d", p == b, a == b);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("0 0");
}

TEST(Compiler, gitStrbufSlopCompareShape) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        char slop[1];
        struct strbuf {
            char *buf;
        };
        int main() {
            struct strbuf sb;
            slop[0] = 0;
            sb.buf = slop;
            printf("%d %d", sb.buf != slop, slop[0]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("0 0");
}

TEST(Compiler, assignArrayToVoidPointerAndCastBack) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[2];
            void *v;
            int *p;
            a[0] = 3;
            a[1] = 8;
            v = a;
            p = v;
            printf("%d %d", p[0], p[1]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("3 8");
}

TEST(Compiler, returnFileScopeArrayAsPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int slop[2];
        int *addr(void) {
            return slop;
        }
        int main() {
            int *p;
            slop[0] = 1;
            slop[1] = 2;
            p = addr();
            printf("%d %d", p[0], p[1]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 2");
}

TEST(Compiler, castArrayToIntegerConvertsItsAddress) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int g[4];
        int main() {
            int n = 4;
            int a[4];
            int v[n];
            int m[2][3];
            int i = (int)a == (int)(long)&a[0];
            long l = (long)g == (long)&g[0];
            _Bool b = (_Bool)a;
            _Bool c = (_Bool)g;
            long vla = (long)v == (long)&v[0];
            long row = (long)m[1] == (long)&m[1][0];
            printf("%d %d %d %d %d %d", i, (int)l, b, c, (int)vla, (int)row);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 1 1 1 1");
}

TEST(Compiler, arrayInitializesBoolAsNonNull) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { char a[8]; } s;
        char g[64];
        int main() {
            int n = 4;
            char a[64];
            char a16[16];
            int v[n];
            _Bool b1 = a, b2 = g, b3 = a16, b4 = v, b5 = s.a, b6 = "x", b7 = { a };
            printf("%d %d %d %d %d %d %d", b1, b2, b3, b4, b5, b6, b7);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 1 1 1 1 1");
}

TEST(Compiler, arrayInitializesBoolMember) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct T { _Bool b; char *p; int x; };
        struct U { int pad; _Bool b; };
        int main() {
            char a[64];
            struct T t = { a, a, 7 };
            struct U u = { 3, a };
            printf("%d %d %d %d %d", t.b, t.p == a, t.x, u.pad, u.b);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 7 3 1");
}

TEST(Compiler, arrayAssignsToBoolAsNonNull) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { char a[8]; } s;
        char g[64];
        int main() {
            int n = 4;
            char a[64];
            char a16[16];
            int v[n];
            _Bool b1, b2, b3, b4, b5, b6;
            b1 = a, b2 = g, b3 = a16, b4 = v, b5 = s.a, b6 = "x";
            printf("%d %d %d %d %d %d", b1, b2, b3, b4, b5, b6);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 1 1 1 1");
}

TEST(Compiler, arrayReturnsAsBool) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        char g[64];
        _Bool global(void) { return g; }
        _Bool local(void) { char a[64]; a[0] = 1; return a; }
        _Bool literal(void) { return "x"; }
        _Bool small(void) { char a[16]; a[0] = 1; return a; }
        int main() {
            printf("%d %d %d %d", global(), local(), literal(), small());
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 1 1");
}

TEST(Compiler, arrayPassesAsBoolArgument) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        char g[64];
        int f(_Bool b, int x) { return b * 10 + x; }
        int main() {
            char a[64];
            char a16[16];
            printf("%d %d %d %d", f(a, 1), f(g, 2), f("x", 3), f(a16, 4));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("11 12 13 14");
}

TEST(Compiler, dereferenceArrayReadsFirstElement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int a[3]; } s = { { 7, 8, 9 } };
        int g[3] = { 4, 5, 6 };
        int gm[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
        int main() {
            int n = 3;
            int a[3] = { 1, 2, 3 };
            int v[n];
            int m[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
            struct S *ps = &s;
            v[0] = 11;
            *a = 9;
            printf("%d %d %d %d %d %d %d %d", *a, *g, *v, **m, *m[1], *gm[1], *s.a, *ps->a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("9 4 11 1 4 4 7 7");
}

TEST(Compiler, passArrayToPointerParameter) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int first(int *p) {
            return p[0];
        }
        int main() {
            int a[2];
            a[0] = 11;
            a[1] = 12;
            printf("%d", first(a));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("11");
}

TEST(Compiler, pointerArithmeticOnArray) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[3];
            int *p;
            a[0] = 1;
            a[1] = 2;
            a[2] = 3;
            p = a + 1;
            printf("%d %d", *p, *(a + 2));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 3");
}

TEST(Compiler, sizeofArrayStillDoesNotDecay) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[3];
            int *p;
            a[0] = 0;
            p = a;
            printf("%d %d", (int)sizeof(a), (int)sizeof(p));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("12 8");
}

TEST(Compiler, addressOfArrayIsPointerToArray) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[3];
            a[0] = 0;
            printf("%d %d", (int)sizeof(a), (int)sizeof(&a));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("12 8");
}

TEST(Compiler, assignToArrayIsError) {
    SourceProgram program{R"prg(
        int main() {
            int a[2];
            int b[2];
            a[0] = 0;
            b[0] = 0;
            a = b;
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("type mismatch");
}

TEST(Compiler, arrayInitializedFromPointerIsError) {
    SourceProgram program{R"prg(
        int main() {
            char *p = "x";
            char b[4] = p;
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("type mismatch");
}

TEST(Compiler, printfLocalCharArray) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            char s[6];
            s[0] = 'h';
            s[1] = 'e';
            s[2] = 'l';
            s[3] = 'l';
            s[4] = 'o';
            s[5] = 0;
            printf("%s", s);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("hello");
}

TEST(Compiler, printfFileScopeCharArray) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        char s[] = "hello";
        int main() {
            printf("%s", s);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("hello");
}

} // namespace
