#include "TestFixtures.h"

namespace {

TEST(Compiler, postfixDoesNotClobberASimilarlyNamedLocal) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int x = 1;
        int main(void) {
            int x_pre = 5;
            x++;
            printf("%d %d", x_pre, x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5 2");
}

TEST(Compiler, postfixInAFileScopeInitializerLeavesTheNamespaceAlone) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int y = 1;
        int g = sizeof(y++);
        int y_pre;
        int main(void) {
            printf("%d %d", g, y_pre);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 0");
}

TEST(Compiler, increments) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            scanf("%d", &n);
            printf("%d ", n++);
            printf("%d ", n);
            printf("%d ", ++n);
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();

    program.runAndExpect("1", "1 2 3 3");
    program.runAndExpect("0", "0 1 2 2");
    program.runAndExpect("-1", "-1 0 1 1");
    program.runAndExpect("-3", "-3 -2 -1 -1");
}

TEST(Compiler, decrements) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            scanf("%d", &n);
            printf("%d ", n--);
            printf("%d ", n);
            printf("%d ", --n);
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();

    program.runAndExpect("3", "3 2 1 1");
    program.runAndExpect("2", "2 1 0 0");
    program.runAndExpect("1", "1 0 -1 -1");
    program.runAndExpect("-1", "-1 -2 -3 -3");
}

TEST(Compiler, incrementsFunctions) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int pre(int i) {
            return ++i;
        }

        int post(int i) {
            return i++;
        }

        int main() {
            int n;
            scanf("%d", &n);
            printf("%d ", pre(n));
            printf("%d ", post(n));
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();

    program.runAndExpect("1", "2 1 1");
    program.runAndExpect("0", "1 0 0");
    program.runAndExpect("-1", "0 -1 -1");
    program.runAndExpect("-3", "-2 -3 -3");
}

TEST(Compiler, decrementsFunctions) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int pre(int i) {
            return --i;
        }

        int post(int i) {
            return i--;
        }

        int main() {
            int n;
            scanf("%d", &n);
            printf("%d ", pre(n));
            printf("%d ", post(n));
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();

    program.runAndExpect("3", "2 3 3");
    program.runAndExpect("2", "1 2 2");
    program.runAndExpect("1", "0 1 1");
    program.runAndExpect("-1", "-2 -1 -1");
}

TEST(Compiler, incrementsFunctionsPointers) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        void pre(int* i) {
            ++(*i);
            return;
        }

        void post(int* i) {
            (*i)++;
            return;
        }

        int main() {
            int n;
            scanf("%d", &n);
            pre(&n);
            printf("%d\n", n);
            post(&n);
            printf("%d\n", n);
            return 0;
        }
    )prg"};

    program.compile();

    program.runAndExpect("1", "2\n3\n");
    program.runAndExpect("0", "1\n2\n");
    program.runAndExpect("-1", "0\n1\n");
    program.runAndExpect("-3", "-2\n-1\n");
}

TEST(Compiler, incrementStructMember) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int main() {
            struct S s;
            s.x = 1;
            ++s.x;
            printf("%d", s.x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2");
}

TEST(Compiler, prefixIncrementThroughPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            int* p;
            n = 5;
            p = &n;
            ++(*p);
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();
    program.runAndExpect("6");
}

TEST(Compiler, starPostfixAssignStoresThroughSavedPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int a[2];
            int *p;
            a[0] = 1;
            a[1] = 2;
            p = a;
            *p++ = 9;
            printf("%d %d %d", a[0], a[1], *p);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("9 2 2");
}

TEST(Compiler, parenStarPostfixMemberAssignStoresThroughSavedPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; int y; };
        int main() {
            struct S s[2];
            struct S *p;
            s[0].x = 1;
            s[0].y = 2;
            s[1].x = 3;
            s[1].y = 4;
            p = s;
            (*p++).y = 9;
            printf("%d %d %d %d", s[0].x, s[0].y, s[1].y, p->x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 9 4 3");
}

TEST(Compiler, postfixIncrementThroughPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            int* p;
            n = 5;
            p = &n;
            (*p)++;
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();
    program.runAndExpect("6");
}

TEST(Compiler, prefixDecrementThroughPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            int* p;
            n = 5;
            p = &n;
            --(*p);
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();
    program.runAndExpect("4");
}

TEST(Compiler, postfixDecrementThroughPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            int* p;
            n = 5;
            p = &n;
            (*p)--;
            printf("%d", n);
            return 0;
        }
    )prg"};

    program.compile();
    program.runAndExpect("4");
}

TEST(Compiler, postfixIncrementThroughPointerExpressionValue) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            int* p;
            int old;
            n = 5;
            p = &n;
            old = (*p)++;
            printf("%d %d", old, n);
            return 0;
        }
    )prg"};

    program.compile();
    program.runAndExpect("5 6");
}

TEST(Compiler, prefixIncrementThroughPointerExpressionValue) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int n;
            int* p;
            int neu;
            n = 5;
            p = &n;
            neu = ++(*p);
            printf("%d %d", neu, n);
            return 0;
        }
    )prg"};

    program.compile();
    program.runAndExpect("6 6");
}

TEST(Compiler, floatIncrementAddsOne) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            float f;
            f = 1.5f;
            printf("%d ", (int)++f);
            printf("%d ", (int)f++);
            printf("%d", (int)f);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 2 3");
}

TEST(Compiler, floatDecrementSubtractsOne) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            float f;
            f = 3.5f;
            printf("%d ", (int)--f);
            printf("%d ", (int)f--);
            printf("%d", (int)f);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 2 1");
}

TEST(Compiler, doubleIncrementAddsOne) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            double d;
            d = 10.0;
            ++d;
            printf("%d ", (int)d);
            d--;
            printf("%d", (int)d);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("11 10");
}

TEST(Compiler, longDoubleIncrementAddsOne) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            long double x;
            x = 4.0L;
            ++x;
            printf("%d ", (int)x);
            --x;
            printf("%d", (int)x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5 4");
}

TEST(Compiler, floatIncrementThroughPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            float f;
            float *p;
            f = 1.5f;
            p = &f;
            ++(*p);
            printf("%d", (int)f);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2");
}

TEST(Compiler, postfixThroughACommaYieldsTheOldValue) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int x = 5;
            int r = (0, x++);
            printf("%d %d", r, x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5 6");
}

TEST(Compiler, postfixThroughAStatementExpressionYieldsTheOldValue) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int x = 5;
            int r = ({ x++; });
            printf("%d %d", r, x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5 6");
}

TEST(Compiler, prefixYieldsTheNewValueBeforeALaterCall) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int x;
        int *gp;
        int reset(void) { x = 1; *gp = 1; return 0; }
        int h(int a, int c) { return a + c; }
        int main(void) {
            int y = 1;
            gp = &y;
            x = 1;
            int r1 = (++x) + reset();
            int r2 = (--x) + reset();
            int r3 = h(++x, reset());
            int r4 = (++y) + reset();
            int r5 = (--*gp) + reset();
            printf("%d %d %d %d %d", r1, r2, r3, r4, r5);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 0 2 2 0");
}

TEST(Compiler, boolBitFieldIncrementNormalizes) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct B { _Bool g : 1; } s;
        int main(void) {
            s.g = 1;
            s.g++;
            int a = s.g;
            s.g = 1;
            ++s.g;
            int b = s.g;
            s.g = 1;
            int c = ++s.g;
            printf("%d %d %d", a, b, c);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 1 1");
}

TEST(Compiler, typeofIncrementDropsQualifiers) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            volatile int a = 0;
            typeof(a++) b = 0;
            typeof(--a) c = 0;
            printf("%d%d", _Generic(&b, int *: 1, volatile int *: 2, default: 0),
                    _Generic(&c, int *: 1, volatile int *: 2, default: 0));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("11");
}

TEST(Compiler, typeofResolvedAfterParsingDropsQualifiers) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        #define K(x) _Generic(&x, int *: 1, volatile int *: 2, default: 0)
        volatile int arr[2];
        int main(void) {
            typeof(0[arr]) a = 0;
            typeof(a++) b = 0;
            typeof(--a) c = 0;
            typeof(a = 1) d = 0;
            typeof((0, a)) e = 0;
            printf("%d%d%d%d%d", K(a), K(b), K(c), K(d), K(e));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("21111");
}

}

