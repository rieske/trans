#include "TestFixtures.h"

#include <string>

namespace {

// Catalog of compile-time rejection contracts. One row = one diagnostic pin.
// Prefer full product message fragments over generic "error" / "not implemented".
struct SemanticErrorCase {
    const char *name;
    const char *source;
    const char *errorFragment;
};

class SemanticErrorCatalog : public testing::TestWithParam<SemanticErrorCase> {};

TEST_P(SemanticErrorCatalog, RejectsWithMessage) {
    const SemanticErrorCase &c = GetParam();
    SourceProgram program{c.source};
    program.compile();
    program.assertCompilationErrors(c.errorFragment);
}

INSTANTIATE_TEST_SUITE_P(Compiler, SemanticErrorCatalog, testing::Values(
    SemanticErrorCase{
        "switchOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                switch (v()) { }
                return 0;
            }
        )prg",
        "switch quantity is not an integer",
    },
    SemanticErrorCase{
        "subscriptByVoidCall",
        R"prg(
            void v(void) { }
            int a[3];
            int main(void) {
                return a[v()];
            }
        )prg",
        "invalid type for operator[]",
    },
    SemanticErrorCase{
        "assignFromVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                int x;
                x = v();
                return x;
            }
        )prg",
        "can't convert void to int",
    },
    SemanticErrorCase{
        "ifOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                if (v()) { return 1; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "whileOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                while (v()) { break; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "forOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                for (; v(); ) { break; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "doWhileOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                do { break; } while (v());
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "logicalNotOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                return !v();
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "conditionalOnVoidCall",
        R"prg(
            void v(void) { }
            int main(void) {
                return v() ? 1 : 0;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "voidCallAsArgument",
        R"prg(
            void v(void) { }
            int f(int x) { return x; }
            int main(void) {
                return f(v());
            }
        )prg",
        "can't convert void to int",
    },
    SemanticErrorCase{
        "voidCastAsArgument",
        R"prg(
            int f(int x) { return x; }
            int main(void) {
                int x;
                x = 0;
                return f((void)x);
            }
        )prg",
        "can't convert void to int",
    },
    SemanticErrorCase{
        "castStructToInt",
        R"prg(
            struct S { int m; };
            int main(void) {
                struct S s = { 42 }; return (int)s;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "castUnionToInt",
        R"prg(
            union U { int m; };
            int main(void) {
                union U u = { 42 }; return (int)u;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "logicalAndOnStruct",
        R"prg(
            struct S { int m; };
            int main(void) {
                struct S s = { 1 }; return s && 1;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "logicalOrOnStruct",
        R"prg(
            struct S { int m; };
            int main(void) {
                struct S s = { 1 }; return 1 || s;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "staticInitFromObjectShadowingEnumerator",
        R"prg(
            enum { A = 5 };
            int main(void) {
                static int A = 7, B = A;
                return B;
            }
        )prg",
        "global initializer is not a constant expression",
    },
    SemanticErrorCase{
        "staticIntegerFromFloatingBeyond128Bits",
        R"prg(
            long x = 1e300;
            int main(void) {
                return 0;
            }
        )prg",
        "global initializer is not a constant expression",
    },
    SemanticErrorCase{
        "ifOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S s = { 1 };
                if (s) { return 1; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "whileOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S s = { 1 };
                while (s) { break; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "forOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S s = { 1 };
                for (; s; ) { break; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "doWhileOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S s = { 1 };
                do { break; } while (s);
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "conditionalOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S s = { 1 };
                return s ? 1 : 0;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "ifOnUnion",
        R"prg(
            int main(void) {
                union U { int m; }; union U u = { 1 };
                if (u) { return 1; }
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "logicalNotOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S s = { 1 };
                return !s;
                return 0;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "switchOnArray",
        R"prg(
            int main(void) {
                int a[3];
                switch (a) {
                case 1:
                    break;
                }
                return 0;
            }
        )prg",
        "switch quantity is not an integer",
    },
    SemanticErrorCase{
        "switchOnDouble",
        R"prg(
            int main(void) {
                double d = 1;
                switch (d) {
                case 1:
                    break;
                }
                return 0;
            }
        )prg",
        "switch quantity is not an integer",
    },
    SemanticErrorCase{
        "switchOnPointer",
        R"prg(
            int main(void) {
                int x; int *p = &x;
                switch (p) {
                case 1:
                    break;
                }
                return 0;
            }
        )prg",
        "switch quantity is not an integer",
    },
    SemanticErrorCase{
        "switchOnStruct",
        R"prg(
            int main(void) {
                struct S { int m; }; struct S v = { 1 };
                switch (v) {
                case 1:
                    break;
                }
                return 0;
            }
        )prg",
        "switch quantity is not an integer",
    },
    SemanticErrorCase{
        "addressOfArithmeticResult",
        R"prg(
            int main(void) {
                int *p = &(1 + 2);
                return 0;
            }
        )prg",
        "lvalue required",
    },
    SemanticErrorCase{
        "addressOfCallResult",
        R"prg(
            int f(void) { return 1; }
            int main(void) {
                int *p = &f();
                return 0;
            }
        )prg",
        "lvalue required",
    },
    SemanticErrorCase{
        "inlineOnVariable",
        R"prg(
            inline int x;
            int main(void) { return 0; }
        )prg",
        "function specifier",
    },
    SemanticErrorCase{
        "noreturnOnVariable",
        R"prg(
            noreturn int x;
            int main(void) { return 0; }
        )prg",
        "function specifier",
    },
    SemanticErrorCase{
        "inlineOnParameter",
        R"prg(
            int f(inline int x) { return x; }
            int main(void) { return 0; }
        )prg",
        "function specifier",
    },
    SemanticErrorCase{
        "noreturnReturns",
        R"prg(
            noreturn void die(void) { return; }
            int main(void) { return 0; }
        )prg",
        "noreturn",
    },
    SemanticErrorCase{
        "voidVariable",
        R"prg(
            int main() {
                void a;
                return 0;
            }
        )prg",
        ":3: error: variable `a` declared void",
    },
    SemanticErrorCase{
        "undeclaredIdentifier",
        R"prg(
            int printf(const char *, ...);
            int scanf(const char *, ...);
            int main() {
                printf("%d", noSuchVariable);
                return 0;
            }
        )prg",
        "symbol `noSuchVariable` is not defined",
    },
    SemanticErrorCase{
        "assignToRvalue",
        R"prg(
            int main() {
                3 = 1;
                return 0;
            }
        )prg",
        ":3: error: lvalue required on the left side of assignment",
    },
    SemanticErrorCase{
        "assignToUnaryPlus",
        R"prg(
            int main() {
                int a;
                a = 5;
                (+a) = 7;
                return 0;
            }
        )prg",
        ":5: error: lvalue required on the left side of assignment",
    },
    SemanticErrorCase{
        "arityTooManyArgs",
        R"prg(
            int f(int x) {
                return x;
            }

            int main() {
                f(1, 2);
                return 0;
            }
        )prg",
        "no match for function",
    },
    SemanticErrorCase{
        "arityTooFewArgs",
        R"prg(
            int add(int a, int b) {
                return a + b;
            }

            int main() {
                add(1);
                return 0;
            }
        )prg",
        "no match for function",
    },
    SemanticErrorCase{
        "variadicTooFewNamedArgs",
        R"prg(
            int first(int n, ...) {
                return n;
            }

            int main() {
                first();
                return 0;
            }
        )prg",
        "no match for function",
    },
    SemanticErrorCase{
        "prototypeNestedConstPointerMismatch",
        R"prg(
            int f(int *p);
            int f(const int *p) {
                return *p;
            }

            int main() {
                return 0;
            }
        )prg",
        "definition conflicts with previous",
    },
    SemanticErrorCase{
        "prototypeVariadicMismatch",
        R"prg(
            int first(int n);
            int first(int n, ...) {
                return n;
            }

            int main() {
                return first(1);
            }
        )prg",
        "definition conflicts with previous",
    },
    SemanticErrorCase{
        "unaryDerefNonPointer",
        R"prg(
            int main() {
                int a;
                a = 1;
                *a = 2;
                return 0;
            }
        )prg",
        "invalid type argument of ‘unary *’",
    },
    SemanticErrorCase{
        "postfixIncrementRvalue",
        R"prg(
            int main() {
                3++;
                return 0;
            }
        )prg",
        "lvalue required as increment operand",
    },
    SemanticErrorCase{
        "prefixIncrementRvalue",
        R"prg(
            int main() {
                ++3;
                return 0;
            }
        )prg",
        "lvalue required as increment operand",
    },
    SemanticErrorCase{
        "postfixDecrementRvalue",
        R"prg(
            int main() {
                3--;
                return 0;
            }
        )prg",
        "lvalue required as increment operand",
    },
    SemanticErrorCase{
        "voidNamedParameter",
        R"prg(
            int f(void x) {
                return 0;
            }

            int main() {
                return 0;
            }
        )prg",
        "function argument ‘x’ declared void",
    },
    SemanticErrorCase{
        "duplicateFunctionDefinition",
        R"prg(
            int f() {
                return 1;
            }

            int f() {
                return 2;
            }

            int main() {
                return 0;
            }
        )prg",
        "conflicts with previous",
    },
    SemanticErrorCase{
        "subscriptOnNonPointer",
        R"prg(
            int main() {
                int a;
                a = 0;
                a[0] = 1;
                return 0;
            }
        )prg",
        "invalid type for operator[]",
    },
    SemanticErrorCase{
        "pointerPlusPointer",
        R"prg(
            int main() {
                int a;
                int *p;
                int *q;
                p = &a;
                q = &a;
                p = p + q;
                return 0;
            }
        )prg",
        "invalid operands to pointer arithmetic",
    },
    SemanticErrorCase{
        "pointerTimesInt",
        R"prg(
            int main() {
                int a;
                int *p;
                p = &a;
                p = p * 2;
                return 0;
            }
        )prg",
        "invalid operands to binary operator",
    },
    SemanticErrorCase{
        "duplicateStructureMember",
        R"prg(
            struct S { int x; int x; };
            int main(void) { return 0; }
        )prg",
        "duplicate structure member name",
    },
    SemanticErrorCase{
        "duplicateUnionMember",
        R"prg(
            union U { int x; int x; };
            int main(void) { return 0; }
        )prg",
        "duplicate union member name",
    },
    SemanticErrorCase{
        "voidArrayVariable",
        R"prg(
            int main(void) {
                void a[3];
                return 0;
            }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "voidArrayParameter",
        R"prg(
            int f(void a[3]) { return 0; }
            int main(void) { return 0; }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "parenthesizedVoidArrayParameter",
        R"prg(
            int f(void (a[3])) { return 0; }
            int main(void) { return 0; }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "voidArrayTypedef",
        R"prg(
            typedef void a[3];
            int main(void) { return 0; }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "voidArrayFunctionReturn",
        R"prg(
            void (*f())[3] { return 0; }
            int main(void) { return 0; }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "voidArrayStructMember",
        R"prg(
            struct S { void a[3]; int x; };
            int main(void) { return 0; }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "voidArrayStructMemberParam",
        R"prg(
            struct S { int (*p)(void a[3]); };
            int main(void) { return 0; }
        )prg",
        "array of incomplete type",
    },
    SemanticErrorCase{
        "incompleteLocalArray",
        R"prg(
            int main() {
                int a[];
                return 0;
            }
        )prg",
        "incomplete type",
    },
    SemanticErrorCase{
        "incompleteFileScopeArray",
        R"prg(
            int a[];
            int main() {
                return 0;
            }
        )prg",
        "incomplete type",
    },
    SemanticErrorCase{
        "genericNoMatch",
        R"prg(
            int main() {
                return _Generic(0, char: 1);
            }
        )prg",
        "no matching association",
    },
    SemanticErrorCase{
        "genericDuplicateDefault",
        R"prg(
            int main() {
                return _Generic(0, default: 1, default: 2);
            }
        )prg",
        "duplicate default",
    },
    SemanticErrorCase{
        "genericMultipleMatch",
        R"prg(
            int main() {
                return _Generic(0, int: 1, int: 2);
            }
        )prg",
        "multiple matching associations",
    },
    SemanticErrorCase{
        "genericTypeofAssociationUnknown",
        R"prg(
            int main() {
                return _Generic(0, typeof(nope): 1);
            }
        )prg",
        "cannot determine type of typeof operand",
    },
    SemanticErrorCase{
        "typeofOperandFloatingModulo",
        R"prg(
            int main(void) {
                typeof(1.0 % 2.0) x = 0;
                return (int)x;
            }
        )prg",
        "invalid operands to % (integer type required)",
    },
    SemanticErrorCase{
        "typeofOperandStructComparisonAtFileScope",
        R"prg(
            struct S { int a; } s;
            typeof(s < s) x;
            int main(void) { return x; }
        )prg",
        "invalid operands to relational operator",
    },
    SemanticErrorCase{
        "typeofOperandStructLogicalAnd",
        R"prg(
            struct S { int a; } s;
            int main(void) {
                typeof(s && 1) x = 0;
                return x;
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "typeofOperandFloatingSubscript",
        R"prg(
            int arr[3];
            double d;
            int main(void) {
                typeof(arr[d]) x = 0;
                return x;
            }
        )prg",
        "invalid type for operator[]",
    },
    SemanticErrorCase{
        "typeofOperandBitFieldAddress",
        R"prg(
            struct B { unsigned c : 3; } b;
            int main(void) {
                typeof(&b.c) p = 0;
                return p != 0;
            }
        )prg",
        "cannot take address of bit-field",
    },
    SemanticErrorCase{
        "typeofOperandBitFieldSizeof",
        R"prg(
            struct B { unsigned c : 3; } b;
            int main(void) {
                typeof(sizeof b.c) n = 0;
                return (int)n;
            }
        )prg",
        "invalid application of sizeof to a bit-field",
    },
    SemanticErrorCase{
        "typeofOperandInCast",
        R"prg(
            int main(void) {
                return (int)(typeof(1.0 % 2.0))0;
            }
        )prg",
        "invalid operands to % (integer type required)",
    },
    SemanticErrorCase{
        "typeofOperandInSizeofTypeNameWithDeclarator",
        R"prg(
            struct S { int a; } s;
            int main(void) {
                return (int)sizeof(typeof(s < s) *);
            }
        )prg",
        "invalid operands to relational operator",
    },
    SemanticErrorCase{
        "typeofOperandInGenericAssociation",
        R"prg(
            struct S { int a; } s;
            int main(void) {
                return _Generic(0, typeof(s && 1): 1, default: 0);
            }
        )prg",
        "used a non-scalar value where a scalar is required",
    },
    SemanticErrorCase{
        "genericMatchingArmUndeclared",
        R"prg(
            int main() {
                return _Generic(0, int: nope);
            }
        )prg",
        "symbol `nope` is not defined",
    },
    SemanticErrorCase{
        "genericUndeclaredControlling",
        R"prg(
            int main() {
                return _Generic(nope, int: 1, default: 2);
            }
        )prg",
        "symbol `nope` is not defined",
    },
    SemanticErrorCase{
        "breakOutsideLoop",
        R"prg(
            int main() {
                break;
                return 0;
            }
        )prg",
        "not in loop",
    },
    SemanticErrorCase{
        "continueOutsideLoop",
        R"prg(
            int main() {
                continue;
                return 0;
            }
        )prg",
        "not in loop",
    },
    SemanticErrorCase{
        "globalCollidesWithFunction",
        R"prg(
            int foo;

            int foo() {
                return 0;
            }

            int main() {
                return 0;
            }
        )prg",
        "conflicts with global variable of the same name",
    },
    SemanticErrorCase{
        "declarationCollidesWithFunction",
        R"prg(
            int foo() {
                return 1;
            }

            int foo;

            int main() {
                return 0;
            }
        )prg",
        "declaration conflicts with function of the same name",
    },
    SemanticErrorCase{
        "nonConstantGlobalInitializer",
        R"prg(
            int f() {
                return 1;
            }

            int g = f();

            int main() {
                return 0;
            }
        )prg",
        "global initializer is not a constant expression",
    },
    // ~ folds for constants; non-constant operand still fails global init.
    SemanticErrorCase{
        "bitwiseNotGlobalNotConstant",
        R"prg(
            int x;
            int g = ~x;

            int main() {
                return 0;
            }
        )prg",
        "global initializer is not a constant expression",
    },
    SemanticErrorCase{
        "staticFunctionAfterNonStaticPrototype",
        R"prg(
            int f(void);
            static int f(void) {
                return 1;
            }
            int main(void) {
                return f();
            }
        )prg",
        "static declaration of `f` follows non-static",
    },
    SemanticErrorCase{
        "staticFunctionPrototypeAfterNonStatic",
        R"prg(
            int f(void);
            static int f(void);
            int main(void) {
                return 0;
            }
        )prg",
        "static declaration of `f` follows non-static",
    },
    SemanticErrorCase{
        "staticObjectAfterExtern",
        R"prg(
            extern int x;
            static int x;
            int main(void) {
                return 0;
            }
        )prg",
        "static declaration of `x` follows non-static",
    },
    SemanticErrorCase{
        "staticObjectAfterTentative",
        R"prg(
            int x;
            static int x;
            int main(void) {
                return 0;
            }
        )prg",
        "static declaration of `x` follows non-static",
    },
    SemanticErrorCase{
        "nonStaticObjectAfterStatic",
        R"prg(
            static int x;
            int x;
            int main(void) {
                return 0;
            }
        )prg",
        "non-static declaration of `x` follows static",
    },
    SemanticErrorCase{
        "twoObjectInitializers",
        R"prg(
            int x = 1;
            int x = 2;
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "twoObjectInitializersAfterNonConstant",
        R"prg(
            int f(void);
            int x = f();
            int x = 2;
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "objectTypeMismatchOnRedecl",
        R"prg(
            extern int x;
            extern long x;
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "objectQualifierMismatchOnRedecl",
        R"prg(
            extern int x;
            extern const int x;
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "arrayBoundMismatchOnRedecl",
        R"prg(
            extern char a[2];
            char a[1];
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "multidimInnerBoundMismatchOnRedecl",
        R"prg(
            extern int a[][3];
            int a[2][4];
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "incompleteArrayQualifierMismatchOnRedecl",
        R"prg(
            extern char a[];
            const char a[1];
            int main(void) {
                return 0;
            }
        )prg",
        "declaration conflicts",
    },
    SemanticErrorCase{
        "complexRelationalLt",
        R"prg(
            int main() {
                _Complex float a;
                _Complex float b;
                return a < b;
            }
        )prg",
        "invalid operands to relational",
    },
    SemanticErrorCase{
        "complexRelationalGe",
        R"prg(
            int main() {
                _Complex double a;
                return a >= 1.0;
            }
        )prg",
        "invalid operands to relational",
    },
    SemanticErrorCase{
        "complexRemainder",
        R"prg(
            int main() {
                _Complex float a;
                a = 1.0f;
                return (int)(a % a);
            }
        )prg",
        "invalid operands to %",
    },
    SemanticErrorCase{
        "compareStructAndInt",
        R"prg(
            struct S { int x; };
            int main(void) {
                struct S s;
                return s == 1;
            }
        )prg",
        "invalid operands to relational operator",
    },
    SemanticErrorCase{
        "compareIntAndStruct",
        R"prg(
            struct S { int x; };
            int main(void) {
                struct S s;
                return 1 == s;
            }
        )prg",
        "invalid operands to relational operator",
    },
    SemanticErrorCase{
        "bitwiseStructAndInt",
        R"prg(
            struct S { int x; };
            int main(void) {
                struct S s;
                return s & 1;
            }
        )prg",
        "invalid operands to bitwise operator",
    },
    SemanticErrorCase{
        "bitwiseFloatAndInt",
        R"prg(
            int main(void) {
                float f;
                return (int)(f & 1);
            }
        )prg",
        "invalid operands to bitwise operator",
    },
    SemanticErrorCase{
        "complexBitwiseAnd",
        R"prg(
            int main() {
                _Complex float a;
                a = 1.0f;
                return (int)(a & a);
            }
        )prg",
        "invalid operands to bitwise",
    },
    SemanticErrorCase{
        "complexShiftLeft",
        R"prg(
            int main() {
                _Complex float a;
                a = 1.0f;
                return (int)(a << 1);
            }
        )prg",
        "argument of type int required for shift",
    },
    SemanticErrorCase{
        "complexShiftCount",
        R"prg(
            int main() {
                _Complex float a;
                a = 1.0f;
                return 1 << a;
            }
        )prg",
        "argument of type int required for shift",
    },
    SemanticErrorCase{
        "complexPrefixIncrement",
        R"prg(
            int main() {
                _Complex float a;
                ++a;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "complexPrefixDecrement",
        R"prg(
            int main() {
                _Complex double a;
                --a;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "complexPostfixIncrement",
        R"prg(
            int main() {
                _Complex float a;
                a++;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "complexPostfixDecrement",
        R"prg(
            int main() {
                _Complex long double a;
                a--;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "structPrefixIncrement",
        R"prg(
            struct S { int x; };
            int main() {
                struct S s;
                ++s;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "unionPostfixDecrement",
        R"prg(
            union U { int x; };
            int main() {
                union U u;
                u--;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "arrayPrefixIncrement",
        R"prg(
            int main() {
                int a[2];
                ++a;
                return 0;
            }
        )prg",
        "invalid operand to increment",
    },
    SemanticErrorCase{
        "bitFieldAddressOf",
        R"prg(
            struct S { int x:3; };
            int main() {
                struct S s;
                int *p;
                p = &s.x;
                return 0;
            }
        )prg",
        "cannot take address of bit-field",
    },
    SemanticErrorCase{
        "bitFieldSizeof",
        R"prg(
            struct S { int x:3; };
            int main() {
                struct S s;
                return sizeof s.x;
            }
        )prg",
        "sizeof",
    },
    SemanticErrorCase{
        "bitFieldWidthTooWide",
        R"prg(
            struct S { int x:33; };
            int main() {
                return 0;
            }
        )prg",
        "error: width of bit-field exceeds its type",
    },
    SemanticErrorCase{
        "bitFieldNamedZeroWidth",
        R"prg(
            struct S { int x:0; };
            int main() {
                return 0;
            }
        )prg",
        "zero width for bit-field",
    },
    SemanticErrorCase{
        "bitFieldNonIntegerType",
        R"prg(
            struct S { float f:3; };
            int main() {
                return 0;
            }
        )prg",
        "bit-field",
    },
    SemanticErrorCase{
        "bitFieldInt128Type",
        R"prg(
            struct S { __int128 x:8; };
            int main() {
                return 0;
            }
        )prg",
        "bit-field type is too wide",
    },
    SemanticErrorCase{
        "bitFieldOffsetof",
        R"prg(
            struct S { int x:3; int y; };
            int main() {
                return (int)__builtin_offsetof(struct S, x);
            }
        )prg",
        "error: cannot compute offset of bit-field",
    },
    SemanticErrorCase{
        "offsetofMissingMember",
        R"prg(
            struct S { int y; };
            int main() {
                return (int)__builtin_offsetof(struct S, x);
            }
        )prg",
        "error: no member named",
    },
    SemanticErrorCase{
        "offsetofIncomplete",
        R"prg(
            struct S;
            int main() {
                return (int)__builtin_offsetof(struct S, x);
            }
        )prg",
        "offsetof on incomplete type",
    },
    SemanticErrorCase{
        "newlineInStringLiteral",
        R"prg(
            int main() {
                char *s = "hello
world";
                return 0;
            }
        )prg",
        "newline encountered in string literal",
    },
    SemanticErrorCase{
        "invalidFloatingExponent",
        R"prg(
            int main() {
                return 1e;
            }
        )prg",
        "Can't reach next state",
    },
    SemanticErrorCase{
        "floatRemainder",
        R"prg(
            int main() {
                return 1.0 % 2.0;
            }
        )prg",
        "invalid operands to % (integer type required)",
    },
    SemanticErrorCase{
        "sizeofIncompleteArrayBeforeCompletion",
        R"prg(
            extern char a[];
            int f(void) {
                return sizeof a;
            }
            char a[1];
            int main(void) {
                return f();
            }
        )prg",
        "incomplete type",
    },
    SemanticErrorCase{
        "flexibleArrayMemberBraceInit",
        R"prg(
            struct S { int n; int data[]; };
            struct S s = { 1, { 2, 3 } };
            int main(void) { return 0; }
        )prg",
        "initialization of a flexible array member",
    },
    SemanticErrorCase{
        "flexibleArrayMemberDesignatedInit",
        R"prg(
            struct S { int n; int data[]; };
            struct S s = { .n = 1, .data = { 2 } };
            int main(void) { return 0; }
        )prg",
        "initialization of a flexible array member",
    },
    SemanticErrorCase{
        "flexibleArrayMemberPositionalInit",
        R"prg(
            struct S { int n; int data[]; };
            struct S s = { 1, 2 };
            int main(void) { return 0; }
        )prg",
        "initialization of a flexible array member",
    },
    SemanticErrorCase{
        "flexibleArrayMemberLocalBraceInit",
        R"prg(
            int main(void) {
                struct S { int n; int data[]; } s = { 1, { 2 } };
                return 0;
            }
        )prg",
        "initialization of a flexible array member",
    },
    SemanticErrorCase{
        "flexibleArrayMemberCompoundLiteral",
        R"prg(
            struct S { int n; int data[]; };
            int main(void) {
                return ((struct S){ 1, { 2 } }).n;
            }
        )prg",
        "initialization of a flexible array member",
    },
    SemanticErrorCase{
        "vlaBraceInit",
        R"prg(
            int main(void) {
                int n = 3;
                int a[n] = { 1, 2, 3 };
                return 0;
            }
        )prg",
        "array brace initializers for incomplete arrays are not implemented",
    },
    SemanticErrorCase{
        "zeroLengthArrayBraceInit",
        R"prg(
            int main(void) {
                int a[0] = { 1 };
                return 0;
            }
        )prg",
        "array brace initializers for incomplete arrays are not implemented",
    },
    SemanticErrorCase{
        "typedefWithScalarInitializer",
        R"prg(
            typedef int a = 1;
        )prg",
        ":2: error: typedef `a` is initialized",
    },
    SemanticErrorCase{
        "typedefWithInitializerInBlock",
        R"prg(
            int main(void) {
                typedef int a = 1;
                return 0;
            }
        )prg",
        ":3: error: typedef `a` is initialized",
    },
    SemanticErrorCase{
        "functionInitializedLikeVariable",
        R"prg(
            int f() = 1;
        )prg",
        ":2: error: function `f` is initialized like a variable",
    },
    SemanticErrorCase{
        "statementExpressionAtFileScope",
        R"prg(
            int g = ({ int q; q = 3; q; });
        )prg",
        ":2: error: statement expression outside a function",
    },
    SemanticErrorCase{
        "structTagRedefinedInTheSameScope",
        R"prg(
            struct S { int x; };
            struct S { char c; };
        )prg",
        ":3: error: redefinition of `struct S`",
    },
    SemanticErrorCase{
        "unionTagRedefinedInTheSameBlock",
        R"prg(
            int main(void) { union U { int a; }; union U { char c; }; return 0; }
        )prg",
        ":2: error: redefinition of `union U`",
    },
    SemanticErrorCase{
        "enumTagRedefinedInTheSameScope",
        R"prg(
            enum E { A };
            enum E { B };
        )prg",
        ":3: error: redefinition of `enum E`",
    },
    SemanticErrorCase{
        "structTagUsedAsAUnion",
        R"prg(
            struct S;
            union S *p;
        )prg",
        ":3: error: `S` defined as wrong kind of tag",
    },
    SemanticErrorCase{
        "structTagRedefinedAsAnEnum",
        R"prg(
            struct S { int x; };
            enum S { Q };
        )prg",
        ":3: error: `S` defined as wrong kind of tag",
    },
    SemanticErrorCase{
        "qualifiedUnionTagReferenceOfAnOuterStructTag",
        R"prg(
            struct U { int a; };
            int main(void) { const union U; return 0; }
        )prg",
        ":3: error: `U` defined as wrong kind of tag",
    },
    SemanticErrorCase{
        "enumForwardDeclarationOfAnOuterStructTag",
        R"prg(
            struct U { int a; };
            int main(void) { enum U; return 0; }
        )prg",
        ":3: error: `U` defined as wrong kind of tag",
    },
    SemanticErrorCase{
        "unionPointerToAnOuterStructTag",
        R"prg(
            struct U { int a; };
            int main(void) { union U *p = 0; (void)p; return 0; }
        )prg",
        ":3: error: `U` defined as wrong kind of tag",
    },
    SemanticErrorCase{
        "structTagRedefinedWithAMemberOfAnUnnamedStructType",
        R"prg(
            struct S { struct { int a; } in; };
            struct S { struct { int a; } in; };
        )prg",
        ":3: error: redefinition of `struct S`",
    },
    SemanticErrorCase{
        "structTagRedefinedAsPacked",
        R"prg(
            struct S { int i; char c; };
            struct __attribute__((packed)) S { int i; char c; };
        )prg",
        ":3: error: redefinition of `struct S`",
    },
    SemanticErrorCase{
        "structTagRedefinedWithRenamedMembers",
        R"prg(
            struct S { int a; };
            struct S { int b; };
        )prg",
        ":3: error: redefinition of `struct S`",
    },
    SemanticErrorCase{
        "structTagRedefinedWithAnAnonymousStructForAnAnonymousUnion",
        R"prg(
            struct S { union { int a; }; };
            struct S { struct { int a; }; };
        )prg",
        ":3: error: redefinition of `struct S`",
    },
    SemanticErrorCase{
        "structTagRedefinedWithAnotherBitFieldWidth",
        R"prg(
            struct S { int a : 3; };
            struct S { int a : 4; };
        )prg",
        ":3: error: redefinition of `struct S`",
    },
    SemanticErrorCase{
        "structTagRedefinedWithoutAZeroWidthBitField",
        R"prg(
            struct A { int b : 3; int : 0; int d : 2; };
            struct A { int b : 3; int d : 2; };
        )prg",
        ":3: error: redefinition of `struct A`",
    },
    SemanticErrorCase{
        "structTagRedefinedWithoutAnUnnamedBitField",
        R"prg(
            struct A { char c; int : 4; int d; };
            struct A { char c; int d; };
        )prg",
        ":3: error: redefinition of `struct A`",
    },
    SemanticErrorCase{
        "bareUnionDeclarationOfAStructTagInTheSameScope",
        R"prg(
            struct U { int a; };
            union U;
        )prg",
        ":3: error: `U` defined as wrong kind of tag",
    },
    SemanticErrorCase{
        "parameterNamedLikeATypedefHidesItFromLaterParameters",
        R"prg(
            typedef int T;
            void f(int T, T x);
        )prg",
        ":3: error: unexpected token: T",
    },
    SemanticErrorCase{
        "enumeratorFromTheParametersCannotBeRedeclaredInTheBody",
        R"prg(
            int g(enum E { B = 3 } e) { enum F { B = 4 }; return B; }
        )prg",
        ":2: error: redefinition of enumerator `B`",
    }
), [](const testing::TestParamInfo<SemanticErrorCase> &info) { return std::string{info.param.name}; });

// Needs Not(HasSubstr(...)): the catalog asserts with HasSubstr alone, so reporting every
// declarator instead of only the initialized one would still satisfy it.
TEST(Compiler, typedefReportsOnlyTheInitializedDeclarator) {
    SourceProgram program{R"prg(
        typedef int a, b = 1;
    )prg"};
    program.compile();
    program.assertCompilationErrors(":2: error: typedef `b` is initialized");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("typedef `a`")));
}

TEST(Compiler, bitFieldWidthNotConstantIsError) {
    SourceProgram program{R"prg(
        int n;
        struct S { int x:n; };
        int main() { return 0; }
    )prg"};
    program.compile();
    program.assertCompilationErrors("bit-field width is not a constant");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("parsing failed")));
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("Error: bit-field")));
}

TEST(Compiler, bitFieldWidthTooWideIsSinkError) {
    SourceProgram program{R"prg(
        struct S { int x:33; };
        int main() { return 0; }
    )prg"};
    program.compile();
    program.assertCompilationErrors("error: width of bit-field exceeds its type");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("parsing failed")));
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("Error: width")));
}

TEST(Compiler, newlineInStringIsSinkError) {
    SourceProgram program{R"prg(
        int main() {
            char *s = "hello
world";
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("newline encountered in string literal");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("parsing failed")));
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("Error: newline")));
}

TEST(Compiler, compoundAssignRejectsPointerOperands) {
    SourceProgram program{R"prg(
        int main() {
            int a[2];
            int i = 0;
            int *p = a;
            int *q = a;
            i += p;
            p *= 2;
            p += q;
            return 0;
        }
    )prg"};
    program.compile();
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":7: error: invalid operands to compound assignment"));
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":8: error: invalid operands to compound assignment"));
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":9: error: invalid operands to compound assignment"));
}

TEST(Compiler, compoundAssignRejectsNonIntegerOperands) {
    SourceProgram program{R"prg(
        int main() {
            int i = 7;
            double d = 1.0;
            i %= 2.0;
            d &= 1;
            i <<= 1.5;
            return 0;
        }
    )prg"};
    program.compile();
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":5: error: invalid operands to compound assignment"));
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":6: error: invalid operands to compound assignment"));
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":7: error: invalid operands to compound assignment"));
}

TEST(Compiler, compoundAssignRejectsArrayTarget) {
    SourceProgram program{R"prg(
        struct S { int arr[2]; int x; } s;
        int m[2][2];
        int main() {
            s.arr += 1;
            m[0] -= 1;
            return 0;
        }
    )prg"};
    program.compile();
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":5: error: invalid operands to compound assignment"));
    EXPECT_THAT(program.getCompilationErrors(), HasSubstr(":6: error: invalid operands to compound assignment"));
}

TEST(Compiler, compoundAssignFunctionOperandReportsOneError) {
    SourceProgram program{R"prg(
        int f(void);
        int main() {
            int i = 0;
            i += f;
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("function designator used as a value is not supported");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("invalid operands to compound assignment")));
}

TEST(Compiler, assignFunctionOperandReportsOneError) {
    SourceProgram program{R"prg(
        int f(void);
        int main() {
            int i = 0;
            i = f;
            return 0;
        }
    )prg"};
    program.compile();
    const std::string errors = program.getCompilationErrors();
    const std::string message = ":5: error: function designator used as a value is not supported";
    program.assertCompilationErrors(message);
    EXPECT_EQ(errors.find(message), errors.rfind(message));
}

TEST(Compiler, compoundAssignToStructReportsOneError) {
    SourceProgram program{R"prg(
        struct S { int x; };
        int main() {
            struct S s;
            s += 1;
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("invalid operands to compound assignment");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("type mismatch")));
}

TEST(Compiler, floatRemainderIsError) {
    SourceProgram program{R"prg(
        int main() { return 1.0 % 2.0; }
    )prg"};
    program.compile();
    program.assertCompilationErrors("invalid operands to % (integer type required)");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("Error: multiplication")));
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("not implemented")));
}

TEST(Compiler, flexibleArrayMemberBraceInitIsSinkError) {
    SourceProgram program{R"prg(
        struct S { int n; int data[]; };
        struct S s = { 1, { 2, 3 } };
        int main(void) { return 0; }
    )prg"};
    program.compile();
    program.assertCompilationErrors("initialization of a flexible array member");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("not implemented")));
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("parsing failed")));
}

TEST(Compiler, vlaBraceInitIsNotFlexibleArrayMemberError) {
    SourceProgram program{R"prg(
        int main(void) {
            int n = 3;
            int a[n] = { 1, 2, 3 };
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("array brace initializers for incomplete arrays are not implemented");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("flexible array member")));
}

TEST(Compiler, zeroLengthArrayBraceInitIsNotFlexibleArrayMemberError) {
    SourceProgram program{R"prg(
        int main(void) {
            int a[0] = { 1 };
            return 0;
        }
    )prg"};
    program.compile();
    program.assertCompilationErrors("array brace initializers for incomplete arrays are not implemented");
    EXPECT_THAT(program.getCompilationErrors(), Not(HasSubstr("flexible array member")));
}

TEST(Compiler, flexibleArrayMemberPositionalInitReportsOnce) {
    SourceProgram program{R"prg(
        struct S { int n; int data[]; };
        struct S s = { 1, 2 };
        int main(void) { return 0; }
    )prg"};
    program.compile();
    program.assertCompilationErrors("initialization of a flexible array member");
    const std::string err = program.getCompilationErrors();
    const char* needle = "initialization of a flexible array member";
    const std::size_t first = err.find(needle);
    ASSERT_NE(first, std::string::npos);
    EXPECT_EQ(err.find(needle, first + 1), std::string::npos);
    EXPECT_THAT(err, Not(HasSubstr("not implemented")));
}

} // namespace
