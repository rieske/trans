#include "TestFixtures.h"

namespace {

TEST(Compiler, multipleDeclaratorsInOneDecl) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a, b, c;
            a = 1;
            b = 2;
            c = 3;
            printf("%d %d %d", a, b, c);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 2 3");
}

TEST(Compiler, initializedLocals) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a = 4;
            int b = 5;
            printf("%d %d", a, b);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("4 5");
}

TEST(Compiler, innerBlockShadowsOuter) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1;
            {
                int a;
                a = 2;
                printf("%d", a);
            }
            printf(" %d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 1");
}

TEST(Compiler, innerBlockSeparateVariable) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1;
            {
                int b;
                b = 2;
                printf("%d", b);
            }
            printf(" %d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 1");
}

// Sibling blocks each introduce their own `a`; must not clash with each other or outer `a`.
TEST(Compiler, siblingBlocksShadowIndependently) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            int a;
            a = 1;
            {
                int a;
                a = 2;
                printf("%d", a);
            }
            {
                int a;
                a = 3;
                printf(" %d", a);
            }
            printf(" %d", a);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 3 1");
}

// C: parameters and the function's outermost block share one scope - cannot redeclare a parameter.
TEST(Compiler, parameterRedeclaredInOutermostBlockRejected) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int f(int a) {
            int a;
            a = 2;
            return a;
        }

        int main() {
            printf("%d", f(1));
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("declaration conflicts");
}

// Nested block may shadow a parameter (distinct inner scope).
TEST(Compiler, parameterShadowedInNestedBlock) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int f(int a) {
            {
                int a;
                a = 2;
                printf("%d", a);
            }
            printf(" %d", a);
            return 0;
        }

        int main() {
            f(1);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 1");
}

// Using a parameter in the outermost body (same scope as the parameter) must work.
TEST(Compiler, parameterUsedInOutermostBlock) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int f(int a) {
            printf("%d", a);
            return a;
        }

        int main() {
            printf(" %d", f(7));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("7 7");
}


// A local may shadow a function name (legal C); the function remains callable outside the block.
TEST(Compiler, localShadowsFunctionName) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int answer() {
            return 42;
        }

        int main() {
            {
                int answer;
                answer = 7;
                printf("%d ", answer);
            }
            printf("%d", answer());
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("7 42");
}

TEST(Compiler, charPromotedInArithmetic) {
    SourceProgram program{R"prg(int printf(const char *, ...);
int scanf(const char *, ...);
        int main() {
            char c;
            c = 2;
            printf("%d", c + 3);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5");
}

TEST(Compiler, functionsDefiningTheSameTagGetTheirOwnTypes) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        static long f(void) { struct item { char c; long v; } it = { 1, 42 }; return it.v + sizeof it; }
        static long g(void) { struct item { long v; char c[40]; } it = { 7 }; return it.v + sizeof it; }
        int main(void) { printf("%ld %ld", f(), g()); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("58 55");
}

TEST(Compiler, tagDefinedInAFunctionHidesTheFileScopeTagOnlyInsideIt) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int f(void) { struct S { char c; } s; return sizeof s; }
        struct S o;
        int main(void) { printf("%d %d", f(), (int)sizeof o); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("1 4");
}

TEST(Compiler, memberOfABlockScopeRecordNamesTheRecordBeingDefined) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { long a[4]; };
        int f(void) { struct S { struct S *next; char c; } s; s.next = &s; return sizeof *s.next; }
        int main(void) { printf("%d %d", f(), (int)sizeof(struct S)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("16 32");
}

TEST(Compiler, forwardDeclarationInABlockHidesTheOuterTag) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int f(void) { struct S; struct S *p; struct S { char c[3]; } t; p = &t; return sizeof *p; }
        int main(void) { printf("%d %d", f(), (int)sizeof(struct S)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("3 4");
}

TEST(Compiler, tagDefinedInANestedBlockEndsWithTheBlock) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int main(void) {
            int r;
            { struct S { char c[5]; } s; r = sizeof s; }
            struct S o;
            printf("%d %d", r, (int)sizeof o);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5 4");
}

TEST(Compiler, tagDefinedInALoopBodyEndsWithTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int main(void) {
            int r = 0;
            for (int i = 0; i < 1; i++) { struct S { char c[7]; } s; r = sizeof s; }
            printf("%d %d", r, (int)sizeof(struct S));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("7 4");
}

TEST(Compiler, tagDefinedInATypeNameEndsWithItsBlock) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int main(void) {
            int r;
            { r = sizeof(struct S { char c[9]; }); }
            printf("%d %d", r, (int)sizeof(struct S));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("9 4");
}

TEST(Compiler, tagDefinedInAStatementExpressionEndsWithIt) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; };
        int main(void) {
            int r = ({ struct S { char c[6]; } s; (int)sizeof s; });
            struct S o;
            printf("%d %d", r, (int)sizeof o);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("6 4");
}

TEST(Compiler, tagDefinedInAPrototypeParameterListEndsWithTheList) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct T { long x; };
        void g(struct T { char c; } *p);
        int main(void) { struct T t; printf("%d", (int)sizeof t); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("8");
}

TEST(Compiler, tagFirstNamedInAParameterListIsCompletedInTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int f(struct T *p) { struct T { int a; } t = { 5 }; p = &t; return p->a; }
        int main(void) { printf("%d", f(0)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("5");
}

TEST(Compiler, tagDefinedInAParameterListIsVisibleInTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int f(struct T { int a; } *p) { struct T t = { 3 }; return t.a + p->a; }
        int main(void) { struct { int a; } u = { 4 }; printf("%d", f((void *)&u)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("7");
}

TEST(Compiler, prototypesMayEachDefineTheSameTag) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        void g(struct T { int a; } *);
        void h(struct T { char c; } *);
        int main(void) { printf("ok"); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("ok");
}

TEST(Compiler, tagDefinedInsideARecordBodyHasTheEnclosingScope) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct O { struct I { int a; } i; };
        struct I x;
        int main(void) { printf("%d", (int)sizeof x); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("4");
}

TEST(Compiler, tagReferencedAfterAnInnerDefinitionEndsIsANewOuterTag) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            { struct S { char c[3]; } s; (void)s; }
            struct S *p = 0;
            (void)p;
            struct S { long l; } q;
            printf("%d", (int)sizeof q);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("8");
}

TEST(Compiler, tagDefinedInAnInitializerHasTheEnclosingScope) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int v[] = { (int)sizeof(struct Q { long a; }), 0 };
            struct W { int a[2]; } w = { { (int)sizeof(struct R { char c[3]; }), 1 } };
            struct Q q;
            struct R r;
            printf("%d %d %d %d", v[0], (int)sizeof q, w.a[0], (int)sizeof r);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("8 8 3 3");
}

TEST(Compiler, statementExpressionInAnInitializerScopesItsTags) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int a[] = { ({ struct S { char c[2]; } t; (int)sizeof t; }) };
            struct S { long l; } q;
            printf("%d %d", a[0], (int)sizeof q);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 8");
}

TEST(Compiler, enumTagDefinedInAFunctionHidesTheFileScopeTagOnlyInsideIt) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        enum E { A = 1 };
        int f(void) { enum E { B = 0x100000000 } e = B; return sizeof e; }
        enum E x;
        int main(void) { printf("%d %d", f(), (int)sizeof x); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("8 4");
}

TEST(Compiler, enumTagDefinedInANestedBlockEndsWithTheBlock) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        enum E { A = 1 };
        int main(void) {
            int r;
            { enum E { B = 0x100000000 } e = B; r = sizeof e; }
            enum E x;
            printf("%d %d", r, (int)sizeof x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("8 4");
}

TEST(Compiler, functionsDefiningTheSameEnumTagGetTheirOwnTypes) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        static int f(void) { enum E { A = 1 } e = A; return sizeof e; }
        static int g(void) { enum E { B = 0x100000000 } e = B; return sizeof e; }
        int main(void) { printf("%d %d", f(), g()); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("4 8");
}

TEST(Compiler, tagInAReturnedFunctionTypeParameterListStaysOutOfTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct T { long l; };
        int (*f(void))(struct T { char c; } *) { struct T t; printf("%d", (int)sizeof t); return 0; }
        int main(void) { f(); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("8");
}

TEST(Compiler, tagInAPrototypeNestedInATypeNameStaysOutOfTheNextBlock) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct T { long l; };
        int main(void) {
            if (sizeof(void (*)(int (*g)(struct T { char c[3]; } *))) == 8) { printf("%d", (int)sizeof(struct T)); }
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("8");
}

TEST(Compiler, parameterTagReachesTheBodyOfAFunctionReturningAFunctionPointer) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int g(void) { return 7; }
        int (*f(struct T { int a; } *p))(void) { struct T t = { 3 }; printf("%d %d ", t.a, p->a); return g; }
        int main(void) { struct { int a; } u = { 4 }; printf("%d", f((void *)&u)()); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("3 4 7");
}

TEST(Compiler, parameterTagReachesTheBodyPastARecordInTheReturnedParameterList) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int g(struct U { int b; } *q) { return q->b; }
        int (*f(struct T { int a; } *p))(struct U { int b; } *q) { struct T t = { 3 }; printf("%d %d ", t.a, p->a); return g; }
        int main(void) { struct { int a; } u = { 4 }; struct { int b; } w = { 7 }; printf("%d", f((void *)&u)((void *)&w)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("3 4 7");
}

TEST(Compiler, bareEnumDeclarationRefersToTheVisibleEnum) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        enum E { A, B = 0x100000000 };
        int main(void) { enum E; enum E x = B; printf("%d %d", (int)sizeof x, (int)sizeof(enum E)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("8 8");
}

TEST(Compiler, tagNamedInACompoundLiteralHasTheEnclosingScope) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct P { int a; };
        int main(void) {
            struct P p = (struct P){ (int)sizeof(struct R { char c[5]; }) };
            struct R r;
            { struct R { long l[2]; } s; (void)s; }
            printf("%d %d %d", p.a, (int)sizeof r, (int)sizeof(struct R));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("5 5 5");
}

TEST(Compiler, tagsDefinedInStatementHeadersEndWithTheStatement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            int r = 0;
            for (struct S { int a; } s = { 0 }; s.a < 2; s.a++) r += s.a;
            for (struct S { long a; char c; } s = { 0, 1 }; s.a < 1; s.a++) r += (int)sizeof s;
            if (sizeof(struct S { char c[3]; }) == 3) r += 100;
            while (sizeof(struct S { int a[2]; }) != 8) r = -1;
            switch (sizeof(struct S { char c[9]; })) { case 9: r += 1000; }
            do r += (int)sizeof(struct S { char c[5]; }) * 10000; while (0);
            struct S { char c[7]; } t;
            printf("%d %d", r, (int)sizeof t);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("51117 7");
}

TEST(Compiler, tagsDefinedInSubstatementsEndWithTheSubstatement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { long l; };
        int main(void) {
            int r = 0, q = 0, n = 0;
            for (struct S { int a; } s = { 0 }; s.a < 1; s.a++) r += sizeof(struct S { char c[5]; });
            while (sizeof(struct S { char c[7]; }) == 7 && r < 6) r += sizeof(struct S { char c; });
            switch (sizeof(struct S { int a[3]; })) case 12: r += sizeof(struct S { char c[4]; });
            if (r == 0) q = sizeof(struct S { char c[3]; }); else q = sizeof(struct S);
            if (sizeof(struct S { char c[9]; }) == 9) q += sizeof(struct S { char c[2]; }); else q = 0;
            do q += sizeof(struct S { char c[20]; }); while (++n < 2 && sizeof(struct S) != 8);
            printf("%d %d %d %d", r, q, n, (int)sizeof(struct S));
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("10 30 1 8");
}

TEST(Compiler, typedefShadowedInAForHeaderIsATypeAfterTheLoop) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int main(void) { int r = 0; for (int T = 0; T < 3; T++) r += T; T x = 5; printf("%d %d", r, x); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("3 5");
}

TEST(Compiler, identicalRedefinitionDeclaresTheSameType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct S { int x; char c; };
        struct S { int x; char c; };
        union U { int i; char c; };
        union U { int i; char c; };
        struct A { union { int i; char c; }; int b : 3; int : 0; int d : 2; };
        struct A { union { int i; char c; }; int b : 3; int : 0; int d : 2; };
        int main(void) {
            struct V { int n; } a = { 1 };
            struct V { int n; } b = { 2 };
            a = b;
            struct S s = { 3, 4 };
            union U u = { 5 };
            struct A x = { { 6 }, 1, 1 };
            printf("%d %d %d %d %d %d", a.n, s.x + s.c, u.i, (int)sizeof(struct S), x.i, (int)sizeof x);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("2 7 5 8 6 12");
}

TEST(Compiler, bareUnionDeclarationHidesAnOuterStructTag) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        struct U { int a; };
        int main(void) { union U; union U { char c; long l; } u; printf("%d", (int)sizeof u); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("8");
}

TEST(Compiler, enumeratorsDeclaredInStatementsEndWithTheirScope) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            long X = 5;
            int n = 0;
            if (sizeof(enum { X = 1 }) == 4) printf("%d ", (int)X); else printf("%d ", (int)X);
            if (!X) n = 1; else printf("%d ", (int)(sizeof(enum { X = 2 }) + X));
            if (sizeof(enum { X = 1 }) == 4) { typeof(X) t = 0; printf("%d ", (int)sizeof t); }
            switch (sizeof(enum { X = 3 })) { default: printf("%d ", (int)X); }
            while (n < 1 && sizeof(enum { X = 4 }) == 4) { printf("%d ", (int)X); n++; }
            n = 0;
            do printf("%d ", (int)X); while (sizeof(enum { X = 7 }) + X == 11 && n++ < 1);
            for (n = 0; n < (int)sizeof(enum { X = 8 }) - 3; n++) printf("%d ", (int)X);
            while (sizeof(enum { Y = 2 }) != 4) n = Y;
            int Y = 7;
            printf("%d %d", (int)X, Y);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1 6 4 3 4 5 5 8 5 7");
}

TEST(Compiler, enumeratorsDeclaredInSubstatementsHideTheHeaderAndEndWithTheSubstatement) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            long X = 5;
            int n = 0;
            if (sizeof(enum { X = 1 })) printf("%d ", (int)(sizeof(enum { X = 2 }) + X));
            if (!X) n = sizeof(enum { X = 2 }); else printf("%d ", (int)X);
            if (!sizeof(enum { X = 1 })) ; else printf("%d ", (int)(sizeof(enum { X = 3 }) + X));
            switch (sizeof(enum { X = 3 })) default: printf("%d ", (int)(sizeof(enum { X = 9 }) + X));
            for (n = 0; n < (int)sizeof(enum { X = 8 }) - 3; n++) printf("%d ", (int)(sizeof(enum { X = 9 }) + X));
            printf("%d", (int)X);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("6 5 7 13 13 5");
}

TEST(Compiler, typedefNamedParameterInAStatementHeaderStaysATypeInTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int main(void) { int r = 0; if (sizeof(int (*)(int T)) == 8) r = (T)1; printf("%d", r); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("1");
}

TEST(Compiler, parameterNamedInAStatementHeaderLeavesTheOuterObjectType) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) { long V = 5; if (sizeof(int (*)(int V)) == 8) printf("%d", (int)sizeof(typeof(V))); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("8");
}

TEST(Compiler, tagNamedInAMemberPrototypeInAStatementHeaderStaysOutOfTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int main(void) {
            if (sizeof(struct { void (*f)(struct T *); }) + sizeof(struct T { char c[3]; }) == 11) { struct T x; printf("%d", (int)sizeof x); }
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("3");
}

TEST(Compiler, typedefNamedParameterBeforeARecordParameterReachesTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int f(int T, struct S { int a; } *s) { T += s->a; return T; }
        int main(void) { struct { int a; } x = { 2 }; printf("%d", f(1, (void *)&x)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("3");
}

TEST(Compiler, typedefNamedParameterOfANestedPrototypeStaysOutOfTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int f(int (*cb)(int T), int y) { T z = y; return z + (cb != 0); }
        int main(void) { printf("%d", f(0, 5)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("5");
}

TEST(Compiler, typedefNamedParameterOfTheReturnTypesPrototypeStaysOutOfTheBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int (*f(int a))(int (*cb)(int T)) { T x = a; printf("%d", x); return 0; }
        int main(void) { f(5); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("5");
}

TEST(Compiler, enumeratorDeclaredInAPrototypeEndsWithThePrototype) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        void g(enum E { B = 3 } e);
        int B = 4;
        void h(enum F { C = 5 } f);
        typedef long C;
        int main(void) { C x = B; printf("%d", (int)(sizeof x + x)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("12");
}

TEST(Compiler, enumeratorDeclaredInADefinitionsParametersIsVisibleInItsBody) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int g(enum E { B = 3 } e) { return B + e; }
        int main(void) { printf("%d", g(1)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("4");
}

TEST(Compiler, typeofInABodyEvaluatesAnEnumeratorFromTheParameters) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        int g(enum E { B = 3 } e) { char a[B]; __typeof__(a) b; return sizeof b + e; }
        int main(void) { printf("%d", g(1)); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("4");
}

TEST(Compiler, definitionWithoutParametersAdoptsNoEarlierPrototype) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        struct S { int (*fp)(T T); };
        int f() { T y = 2; return y; }
        int main(void) { printf("%d", f()); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("2");
}

TEST(Compiler, statementExpressionInAParameterListAdoptsNoEarlierPrototype) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int main(void) {
            void g(int T);
            void (*fp)(int a[({ T x = 2; x; })]) = 0;
            printf("%d", fp == 0);
            return 0;
        }
    )prg"};
    program.compile();
    program.runAndExpect("1");
}

TEST(Compiler, recordMemberInTheReturnTypeLeavesTheDefinitionsParameters) {
    SourceProgram program{R"prg(int printf(const char *, ...);
        typedef int T;
        int (*f(int a))[sizeof(struct { int (*m)(int T); })] { T x = a; printf("%d", x); return 0; }
        int main(void) { f(3); return 0; }
    )prg"};
    program.compile();
    program.runAndExpect("3");
}

} // namespace
