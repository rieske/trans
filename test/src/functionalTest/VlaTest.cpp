#include "TestFixtures.h"

namespace {

TEST(Compiler, vlaLocalArray) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int a[n];
            a[0] = 1;
            a[1] = 2;
            a[2] = 3;
            printf("%d %d", a[0], a[2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 3");
}

TEST(Compiler, vlaPointerToVla) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int a[n];
            a[0] = 4;
            a[1] = 5;
            a[2] = 6;
            p = &a;
            printf("%d %d", (*p)[0], (*p)[2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 6");
}

TEST(Compiler, vlaPointerPlusInt) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int *q;
            int a[2][n];
            q = &a[0][0];
            q[0] = 1;
            q[1] = 2;
            q[2] = 3;
            q[3] = 4;
            q[4] = 5;
            q[5] = 6;
            p = a;
            printf("%d %d", (*(p + 1))[0], (*(p + 1))[2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 6");
}

TEST(Compiler, vlaIntPlusPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int *q;
            int a[2][n];
            q = &a[0][0];
            q[0] = 1;
            q[1] = 2;
            q[2] = 3;
            q[3] = 4;
            q[4] = 5;
            q[5] = 6;
            p = a;
            printf("%d %d", (*(1 + p))[0], (*(1 + p))[2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 6");
}

TEST(Compiler, vlaPointerIncrement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int *q;
            int a[3][n];
            q = &a[0][0];
            q[0] = 1;
            q[1] = 2;
            q[2] = 3;
            q[3] = 4;
            q[4] = 5;
            q[5] = 6;
            q[6] = 7;
            q[7] = 8;
            q[8] = 9;
            p = a;
            p++;
            printf("%d ", (*p)[0]);
            ++p;
            printf("%d", (*p)[0]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 7");
}

TEST(Compiler, vlaPointerDecrement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int a[9];
            a[0] = 1;
            a[1] = 2;
            a[2] = 3;
            a[3] = 4;
            a[4] = 5;
            a[5] = 6;
            a[6] = 7;
            a[7] = 8;
            a[8] = 9;
            p = (int (*)[n])&a[6];
            p--;
            printf("%d ", (*p)[0]);
            --p;
            printf("%d", (*p)[0]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 1");
}

TEST(Compiler, vlaPointerMinusPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int (*q)[n];
            int a[6];
            a[0] = 1;
            a[1] = 2;
            a[2] = 3;
            a[3] = 4;
            a[4] = 5;
            a[5] = 6;
            p = (int (*)[n])&a[3];
            q = (int (*)[n])&a[0];
            printf("%d", (int)(p - q));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1");
}

TEST(Compiler, vlaPointerMinusInt) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int a[6];
            a[0] = 1;
            a[1] = 2;
            a[2] = 3;
            a[3] = 4;
            a[4] = 5;
            a[5] = 6;
            p = (int (*)[n])&a[3];
            printf("%d %d", (*(p - 1))[0], (*(p - 1))[2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 3");
}

TEST(Compiler, vlaPointerSubscript) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 3;
            int (*p)[n];
            int *q;
            int a[2][n];
            q = &a[0][0];
            q[0] = 1;
            q[1] = 2;
            q[2] = 3;
            q[3] = 4;
            q[4] = 5;
            q[5] = 6;
            p = a;
            printf("%d %d", p[1][0], p[1][2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 6");
}

TEST(Compiler, vla2dInnerVariable) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            int *q;
            n = 3;
            int a[2][n];
            q = &a[0][0];
            q[0] = 1;
            q[1] = 2;
            q[2] = 3;
            q[3] = 4;
            q[4] = 5;
            q[5] = 6;
            printf("%d %d", a[1][0], a[1][2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 6");
}

TEST(Compiler, sizeofVlaObjectIsElementCount) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 4;
            int a[n];
            a[0] = 1;
            printf("%d", (int)sizeof(a) / (int)sizeof(a[0]));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4");
}

TEST(Compiler, vlaNestedInnerConstant) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main() {
            int n;
            n = 2;
            int a[n][2];
            a[0][0] = 1;
            a[0][1] = 2;
            a[1][0] = 3;
            a[1][1] = 4;
            printf("%d %d %d", a[0][0], a[1][1], (int)sizeof(a));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 4 16");
}

TEST(Compiler, vlaSizeAndRowStrideAreFixedWhenTheDeclarationIsReached) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int n = 3;
            int a[n][n];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    a[i][j] = i * 10 + j;
            n = 1;
            printf("%d %d %d %d", a[2][1], a[1][2], (int)sizeof a[0], (int)sizeof a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("21 12 12 36");
}

TEST(Compiler, pointerToVlaStrideIsFixedWhenTheDeclarationIsReached) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int b[3][3];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    b[i][j] = i * 3 + j;
            int n = 3;
            int (*p)[n] = b;
            n = 1;
            printf("%d %d %d", p[2][1], (int)sizeof *p, (int)(p + 1 - p));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("7 12 1");
}

TEST(Compiler, vlaBoundInAFunctionPointerReturnTypeIsFixedAtTheDeclaration) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int b[3][3];
        int (*get(void))[3] {
            return b;
        }
        int main(void) {
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    b[i][j] = i * 3 + j;
            int n = 3;
            int (*(*fp)(void))[n] = get;
            n = 1;
            printf("%d %d", fp()[1][1], (int)sizeof *fp());
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 12");
}

TEST(Compiler, vlaTypedefSizeIsFixedAtTheTypedef) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int n = 3;
            typedef int T[n];
            n = 9;
            T a;
            T b[2];
            b[1][2] = 5;
            printf("%d %d %d %d", (int)sizeof a, (int)sizeof(T), (int)sizeof b, b[1][2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("12 12 24 5");
}

TEST(Compiler, vlaBoundSideEffectHappensOnce) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int n = 3;
            int a[n++];
            printf("%d %d %d", (int)sizeof a, (int)sizeof a, n);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("12 12 4");
}

TEST(Compiler, vlaConditionalBoundIsLoweredOnce) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int n = 3;
            int c = 1;
            int a[c ? n : 2][n];
            a[2][2] = 7;
            printf("%d %d %d", (int)sizeof a, (int)sizeof a[0], a[2][2]);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("36 12 7");
}

TEST(Compiler, vlaInALoopIsSizedOnEachIteration) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int n = 2;
            int k = 0;
            for (int i = 0; i < 3; i++) {
                int a[n + i];
                k += (int)sizeof a;
            }
            printf("%d", k);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("36");
}

TEST(Compiler, vlaBoundStaysLiveAcrossLoopIterations) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int b[9];
            for (int i = 0; i < 9; i++)
                b[i] = i;
            void *v = b;
            int n = 3;
            int k = 0;
            for (int (*p)[n] = v; p < (int (*)[n])v + 3; p++)
                k += (*p)[0];
            int r = 4, c = 3;
            int a[r][c];
            for (int i = 0; i < r; i++)
                for (int j = 0; j < c; j++)
                    a[i][j] = i * 10 + j;
            int s = 0;
            for (int i = 0; i < (int)(sizeof a / sizeof *a); i++)
                s += a[i][1];
            printf("%d %d", k, s);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("9 64");
}

TEST(Compiler, vlaCastBoundSizesTheCastType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int b[3][3];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    b[i][j] = i * 3 + j;
            void *v = b;
            int n = 3;
            printf("%d %d", ((int (*)[n])v)[2][1], (int)sizeof *(int (*)[n])v);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("7 12");
}

TEST(Compiler, vlaCompoundLiteralBoundSizesTheLiteralType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int b[3][3];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    b[i][j] = i * 3 + j;
            void *v = b;
            int n = 3;
            printf("%d %d", ((int (*)[n]){v})[1][1], (int)sizeof *(int (*)[n]){v});
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 12");
}

TEST(Compiler, vlaTypeNamesAreSizedOnEachEvaluation) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int b[9];
            for (int i = 0; i < 9; i++)
                b[i] = i;
            void *v = b;
            int k = 0, s = 0, c1 = 0, c2 = 0, c3 = 0, m;
            for (m = 1; m <= 3; m++) {
                k += ((int (*)[m])v)[1][0];
                s += (int)sizeof(int[m]);
            }
            for (m = 1; (int)sizeof(int[m]) < 13; m++)
                c1++;
            m = 1;
            while (((int (*)[m])v)[1][0] < 3)
                m++, c2++;
            m = 1;
            do
                c3++, m++;
            while ((int)sizeof(int[m]) < 13);
            printf("%d %d %d %d %d", k, s, c1, c2, c3);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("6 24 3 2 3");
}

TEST(Compiler, fileScopeVlaIsSemanticError) {
    SourceProgram program{R"prg(
        int n;
        int a[n];
        int main() {
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("array size is not a non-negative constant expression");
}

TEST(Compiler, fileScopeTypeofVlaIsSemanticError) {
    SourceProgram program{R"prg(
        int n = 3;
        __typeof__(int (*)[n]) p;
        int main() {
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("array size is not a non-negative constant expression");
}

TEST(Compiler, staticVlaIsSemanticError) {
    SourceProgram program{R"prg(
        int main() {
            int n;
            n = 3;
            static int a[n];
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("array size is not a non-negative constant expression");
}

} // namespace
