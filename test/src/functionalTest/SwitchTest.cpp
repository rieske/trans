#include "TestFixtures.h"

namespace {

TEST(Compiler, switchBasicCases) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            scanf("%ld", &a);
            switch (a) {
                case 1:
                    printf("%d", 10);
                    break;
                case 2:
                    printf("%d", 20);
                    break;
                case 3:
                    printf("%d", 30);
                    break;
            }
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1", "10");
    program.runAndExpect("2", "20");
    program.runAndExpect("3", "30");
}

TEST(Compiler, switchDefault) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            scanf("%ld", &a);
            switch (a) {
                case 1:
                    printf("%d", 1);
                    break;
                default:
                    printf("%d", 0);
                    break;
            }
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1", "1");
    program.runAndExpect("0", "0");
    program.runAndExpect("99", "0");
}

TEST(Compiler, switchFallThrough) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            int s;
            s = 0;
            scanf("%ld", &a);
            switch (a) {
                case 1:
                    s = s + 1;
                case 2:
                    s = s + 2;
                    break;
                case 3:
                    s = s + 4;
                    break;
            }
            printf("%d", s);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1", "3");
    program.runAndExpect("2", "2");
    program.runAndExpect("3", "4");
}

TEST(Compiler, switchNoMatchNoDefault) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            scanf("%ld", &a);
            switch (a) {
                case 1:
                    printf("%d", 1);
                    break;
            }
            printf("%d", 9);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2", "9");
    program.runAndExpect("1", "19");
}

TEST(Compiler, switchBreakExits) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1;
            switch (a) {
                case 1:
                    printf("%d", 1);
                    break;
                    printf("%d", 2);
                default:
                    printf("%d", 3);
            }
            printf("%d", 4);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("14");
}

TEST(Compiler, switchCaseOutsideIsError) {
    SourceProgram program{R"prg(
        int main() {
            case 1:
                return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("case label not within a switch");
}

TEST(Compiler, switchMultipleDefaultIsError) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1;
            switch (a) {
                default:
                    printf("%d", 1);
                    break;
                default:
                    printf("%d", 2);
                    break;
            }
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("multiple default labels");
}

// continue is only valid in a loop, not in a bare switch (cont is null on switch frame).
TEST(Compiler, continueInsideSwitchIsError) {
    SourceProgram program{R"prg(
        int main() {
            int a;
            a = 1;
            switch (a) {
                case 1:
                    continue;
            }
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("`continue` statement not in loop");
}

TEST(Compiler, switchDuplicateCaseIsError) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1;
            switch (a) {
                case 1:
                    printf("%d", 1);
                    break;
                case 1:
                    printf("%d", 2);
                    break;
            }
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("duplicate case value");
}

// continue in a loop that contains a switch still targets the loop.
TEST(Compiler, continueInLoopAroundSwitch) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int i;
            int sum;
            i = 0;
            sum = 0;
            while (i < 3) {
                i = i + 1;
                switch (i) {
                    case 2:
                        continue;
                    default:
                        sum = sum + i;
                        break;
                }
            }
            printf("%d", sum);
            return 0;
        }
    )prg"};
    program.compile();
    // i=1 sum=1; i=2 continue; i=3 sum=4
    program.runAndExpect("4");
}

TEST(Compiler, switchAcceptsEveryIntegerControllingType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        enum E { A = 1 };
        struct Bits { int b : 3; };
        int pick(int v) {
            switch (v) {
            case 1:
                return 1;
            default:
                return 0;
            }
        }
        int main(void) {
            char c = 1;
            long long l = 1;
            unsigned u = 1;
            _Bool t = 1;
            enum E e = A;
            struct Bits s = { 1 };
            int n = 0;
            switch (c) { case 1: n += 1; break; }
            switch (l) { case 1: n += 2; break; }
            switch (u) { case 1: n += 4; break; }
            switch (t) { case 1: n += 8; break; }
            switch (e) { case A: n += 16; break; }
            switch (s.b) { case 1: n += 32; break; }
            printf("%d %d", n, pick(1));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("63 1");
}

TEST(Compiler, switchOnLongMatchesCaseValuesWiderThanInt) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            long s = 0;
            long x = 0;
            switch (x) { case 0x100000000L: s += 10; break; case 0: s += 1; }
            unsigned long u = 0x80000000UL;
            switch (u) { case 0x80000000UL: s += 100; }
            printf("%ld", s);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("101");
}

TEST(Compiler, switchOnInt128MatchesItsCaseValues) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int n = 0;
            unsigned __int128 w = (unsigned __int128)1 << 64;
            switch (w) { case 0: n += 4; break; case (unsigned __int128)1 << 64: n += 2; }
            printf("%d", n);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2");
}

TEST(Compiler, switchCaseValuesEqualAfterConversionAreDuplicates) {
    SourceProgram program{R"prg(
        int main(void) {
            unsigned u = 0;
            switch (u) { case 0xFFFFFFFFu: case -1: return 1; }
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("duplicate case value");
}

TEST(Compiler, switchRejectsAPointerCaseValue) {
    SourceProgram program{R"prg(
        int main(void) {
            int x = 0;
            switch (x) { case (char *)0: return 1; }
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("case label is not an integer constant expression");
}

} // namespace
