#include "TestFixtures.h"

#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <random>
#include <string>

namespace {

class ProgramGenerator {
  public:
    explicit ProgramGenerator(unsigned seed) : rng { seed } {}

    std::string generate() {
        variableCount = between(5, 14);
        expressionDepthLimit = between(2, 3);
        const std::string pbTarget = between(0, 1) ? "&ub" : "&gul";
        const std::string zType = choose({ "unsigned", "unsigned long", "unsigned char", "unsigned short" });
        // The helpers are called through volatile pointers so the inliner cannot see their bodies.
        // gz and z are written only next to a restore() call and never read, so results do not
        // depend on whether the call or the write comes first. w0-w2 are written only as values that
        // nothing else in the same expression reads. gn is reached only through the volatile pn,
        // because only volatile accesses have a count gcc and trans must agree on.
        std::string out = R"(#define TAG(e) _Generic((e), int: 1, unsigned: 2, long: 3, unsigned long: 4, default: 5)
int printf(const char *, ...);
unsigned long opqBody(unsigned long x) { return x * 3 + 1; }
void touchBody(unsigned *p, unsigned long *q) { *p = *p * 5 + 3; *q = *q * 7 + 1; }
short mixBody(signed char a, short b, int c) { return (short)((unsigned)a * 3u + (unsigned)b - (unsigned)c); }
unsigned long (*volatile opq)(unsigned long) = opqBody;
short (*volatile mix)(signed char, short, int) = mixBody;
void (*volatile touch)(unsigned *, unsigned long *) = touchBody;
unsigned g[16] = { 3, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5, 8, 9, 7, 9, 3 };
unsigned long gl[16] = { 2, 7, 1, 8, 2, 8, 1, 8, 2, 8, 4, 5, 9, 0, 4, 5 };
unsigned gu;
unsigned long gul;
typedef enum FE fe_t;
enum FE { FE1 = 1 };
enum FW { FW1 = 0x100000007, FW2 = 3u, FW3 = FW2 - 4 > 0 ? 5 : 6 };
enum FU { FU1 = (unsigned __int128)1 << 127, FU2 = 1 };
unsigned gz;
)" + zType + R"( *pz;
unsigned long restoreBody(void) { gz = 7; *pz = 9; return 0; }
unsigned long (*volatile restore)(void) = restoreBody;
volatile unsigned vg0 = 3;
volatile unsigned long vg1 = 5;
volatile signed char vg2 = 7;
volatile unsigned short vg3 = 11;
volatile unsigned vga[4] = { 1, 2, 3, 4 };
volatile struct { unsigned long a; unsigned short b; unsigned c : 5; } vgr = { 13, 17, 19 };
struct { long d : 8; unsigned long e : 20; unsigned long f : 32; } gbf = { -3, 1000, 7 };
volatile unsigned *vq = vga + 2;
unsigned long gn = 19;
struct Watched { volatile void *address; unsigned long size; const char *name; };
const struct Watched watched[] = { { &vg0, sizeof vg0, "vg0" }, { &vg1, sizeof vg1, "vg1" },
    { &vg2, sizeof vg2, "vg2" }, { &vg3, sizeof vg3, "vg3" }, { &vga, sizeof vga, "vga" }, { &vgr, sizeof vgr, "vgr" },
    { &gn, sizeof gn, "gn" } };
const int watchedCount = sizeof watched / sizeof *watched;
)";
        const Members fileTag = members("gt");
        out += "struct GT { " + fileTag.body + "} gt;\n" + scopedTagFunction() + prototypeScopeFunction() + "int main(void) {\n";
        for (int i = 0; i < variableCount; ++i) {
            const std::string type = choose({ "unsigned", "unsigned long", "unsigned char", "unsigned short",
                    "signed char", "short", "int" });
            const std::string init = std::to_string(between(0, 100));
            const std::string qualifier = between(0, 3) == 0 ? "volatile " : "";
            out += "  " + qualifier + type + " v" + std::to_string(i) + " = (" + type + ")opq(" + init + ");\n";
        }
        out += "  unsigned ua = (unsigned)opq(11);\n  unsigned long ub = opq(13);\n";
        out += "  unsigned *pa = &ua;\n  unsigned long *pb = " + pbTarget + ";\n";
        out += "  unsigned la[4] = { 0, 0, 0, 0 };\n  unsigned long lb[4] = { 0, 0, 0, 0 };\n";
        out += "  " + zType + " z = 9;\n  pz = &z;\n";
        out += "  unsigned long w0 = 1;\n  unsigned short w1 = 65535;\n  unsigned char w2 = 255;\n";
        out += "  fe_t ev = FE1;\n";
        out += "  volatile unsigned long *pn = &gn;\n";
        out += "  unsigned long tags = 0;\n";
        for (int i = 0; i < 3; ++i) {
            const std::string k = "(int)((" + constant(0) + ") % 2147483647u)";
            out += "  { enum { K = " + k + " }; printf(\"%d %d \", K, " + k + "); }\n";
        }
        const std::string n = "(" + constant(0) + ") % 13u + 1u";
        out += "  { char kd[" + n + "]; printf(\"%lu %lu \", (unsigned long)sizeof kd, (unsigned long)(" + n + ")); }\n";
        out += packedRecord();
        out += semaBoundRecord();
        out += scopedTagBlock(fileTag);
        out += scopedStatement();
        out += "  printf(\"%ld \", prototypeScope());\n";
        const int statementCount = between(10, 30);
        for (int i = 0; i < statementCount; ++i) {
            out += statement(0);
        }
        out += "  unsigned long h = 0;\n  for (int k = 0; k < 16; k++) h = h * 31 + g[k] + gl[k] * 7;\n";
        for (int i = 0; i < variableCount; ++i) {
            out += "  printf(\"%lu \", (unsigned long)v" + std::to_string(i) + ");\n";
        }
        out += "  printf(\"%lu %u %u \", w0, (unsigned)w1, (unsigned)w2);\n";
        out += "  printf(\"%lu %lu \", tags, (unsigned long)ev);\n";
        out += "  printf(\"%ld %lu %lu \", (long)gbf.d, (unsigned long)gbf.e, (unsigned long)gbf.f);\n";
        out += "  printf(\"%u %lu %d %u %u %u %u %u %lu %u %d %lu \", vg0, vg1, vg2, vg3, vga[0], vga[1], vga[2],"
               " vga[3], vgr.a, vgr.b, vgr.c, *pn);\n";
        out += "  printf(\"%u %lu %u %u %u %u %lu %lu %lu %lu %u %lu %lu\\n\", ua, ub, la[0], la[1], la[2], la[3],"
               " lb[0], lb[1], lb[2], lb[3], gu, gul, h);\n  return 0;\n}\n";
        return out;
    }

  private:
    int between(int low, int high) {
        return low + static_cast<int>(rng() % static_cast<unsigned>(high - low + 1));
    }

    std::string choose(std::initializer_list<const char*> items) {
        return items.begin()[between(0, static_cast<int>(items.size()) - 1)];
    }

    std::string variable() {
        return "v" + std::to_string(between(0, variableCount - 1));
    }

    std::string expression(int depth) {
        switch (between(0, depth < expressionDepthLimit ? 12 : 5)) {
        case 0:
            return variable();
        case 1:
            return between(0, 3) ? std::to_string(between(0, 50)) : choose({ "FW1", "FW2", "FW3" });
        case 2:
            return "*pa";
        case 3:
            return "*pb";
        case 4:
            return choose({ "ua", "ub", "gu", "gul", "la[1]", "lb[2]", "ev", "gbf.d", "gbf.e", "gbf.f" });
        case 5:
            return volatileObject(depth);
        case 6:
            return "g[(" + expression(depth + 1) + ") & 15]";
        case 7:
            return "gl[(" + expression(depth + 1) + ") & 15]";
        case 8: {
            const std::string left = expression(depth + 1);
            const std::string op = choose({ "+", "-", "*", "&", "|", "^" });
            const std::string right = expression(depth + 1);
            return "(" + left + " " + op + " " + right + ")";
        }
        case 9:
            return "opq(" + expression(depth + 1) + ")";
        case 10: {
            const std::string a = expression(depth + 1);
            const std::string b = expression(depth + 1);
            const std::string c = expression(depth + 1);
            return "mix(" + a + ", " + b + ", " + c + ")";
        }
        case 11:
            if (between(0, 1)) {
                return "sizeof(" + choose({ "char", "short", "int", "long", "long long" }) + ")";
            }
            return "sizeof (+(" + expression(depth + 1) + "))";
        default: {
            const std::string operand = expression(depth + 1);
            return "(" + operand + " >> " + std::to_string(between(0, 7)) + ")";
        }
        }
    }

    std::string volatileObject(int depth) {
        if (depth < expressionDepthLimit && between(0, 7) == 0) {
            return "vga[(" + expression(depth + 1) + ") & 3]";
        }
        return choose({ "vg0", "vg1", "vg2", "vg3", "vgr.a", "vgr.b", "vgr.c", "*vq", "*pn" });
    }

    std::string lvalue() {
        switch (between(0, 8)) {
        case 0:
            return variable();
        case 1:
            return "*pa";
        case 2:
            return "*pb";
        case 3:
            return choose({ "ua", "ub", "gu", "gul", "ev", "gbf.d", "gbf.e", "gbf.f" });
        case 4:
            return "la[(" + expression(1) + ") & 3]";
        case 5:
            return "lb[(" + expression(1) + ") & 3]";
        case 6:
            return "g[(" + expression(1) + ") & 15]";
        case 7:
            return volatileObject(1);
        default:
            return "gl[(" + expression(1) + ") & 15]";
        }
    }

    std::string unpromotedOperand() {
        std::string object;
        switch (between(0, 3)) {
        case 0:
            object = variable();
            break;
        case 1:
            object = choose({ "*pa", "*pb", "ua", "ub", "gu", "gul", "ev", "vg0", "vg1", "vg2", "vg3", "vgr.a",
                    "vgr.b", "*vq" });
            break;
        case 2:
            object = "la[(" + expression(1) + ") & 3]";
            break;
        default:
            object = "vga[(" + expression(1) + ") & 3]";
        }
        switch (between(0, 4)) {
        case 0:
            return object;
        case 1:
            return "(" + object + " = " + expression(1) + ")";
        case 2:
            return object + "++";
        case 3:
            return "--" + object;
        default:
            return "(" + expression(1) + ", " + object + ")";
        }
    }

    std::string restoredWrite() {
        const std::string target = choose({ "gz", "z", "*pz" });
        switch (between(0, 2)) {
        case 0: {
            const std::string op = choose({ "=", "+=", "-=", "*=", "&=", "|=", "^=" });
            const std::string value = expression(1);
            return "(" + target + " " + op + " " + value + ")";
        }
        case 1:
            return "(" + choose({ "++", "--" }) + target + ")";
        default:
            return "((" + target + ")" + choose({ "++", "--" }) + ")";
        }
    }

    std::string step(const std::string& target) {
        const std::string op = choose({ "++", "--" });
        return between(0, 1) ? op + "(" + target + ")" : "(" + target + ")" + op;
    }

    std::string block(int depth, int maxStatements) {
        const int count = between(1, maxStatements);
        std::string body;
        for (int i = 0; i < count; ++i) {
            body += statement(depth + 1);
        }
        return body;
    }

    std::string statement(int depth) {
        const std::string indent(static_cast<std::size_t>(2 * depth + 2), ' ');
        const int kind = between(0, 15);
        if (kind <= 4) {
            const std::string target = lvalue();
            const std::string op = choose({ "=", "+=", "^=", "|=" });
            const std::string value = expression(0);
            return indent + target + " " + op + " " + value + ";\n";
        }
        if (kind == 5) {
            return indent + choose({ "touch(pa, pb);", "ub = opq(ub);" }) + "\n";
        }
        if (kind == 6) {
            const std::string first = step(lvalue());
            switch (between(0, 2)) {
            case 0:
                return indent + first + ";\n";
            case 1:
                return indent + first + ", " + step(lvalue()) + ";\n";
            default: {
                const std::string condition = expression(0);
                return indent + "(" + condition + ") & 1 ? " + first + " : " + step(lvalue()) + ";\n";
            }
            }
        }
        if (kind == 7 && depth < 2) {
            const std::string counter = "i" + std::to_string(depth);
            const std::string increment = between(0, 1) ? "++" + counter : counter + "++";
            const std::string header = between(0, 2) == 0
                    ? "int " + counter + " = -1; ++" + counter + " < 3;"
                    : "int " + counter + " = 0; " + counter + " < 3; " + increment;
            const std::string body = block(depth, 4);
            return indent + "for (" + header + ") {\n" + body + indent + "}\n";
        }
        if (kind == 8 && depth < 2) {
            const std::string condition = expression(0);
            const std::string body = block(depth, 3);
            return indent + "if ((" + condition + ") & 1) {\n" + body + indent + "}\n";
        }
        if (kind == 10) {
            const std::string target = lvalue();
            const std::string op = choose({ "=", "+=", "^=", "|=" });
            const std::string write = restoredWrite();
            const std::string sum = between(0, 1) ? write + " + restore()" : "restore() + " + write;
            const std::string rest = expression(1);
            return indent + "restore();\n" + indent + target + " " + op + " " + sum + " + " + rest + ";\n";
        }
        if (kind == 11) {
            const std::string w = choose({ "w0", "w1", "w2" });
            if (depth < 2 && between(0, 1)) {
                const std::string op = choose({ "++", "--" });
                const std::string body = block(depth, 3);
                return indent + "if (" + op + w + ") {\n" + body + indent + "}\n";
            }
            const std::string target = lvalue();
            const std::string op = choose({ "=", "+=", "^=", "|=" });
            const std::string writeOp = choose({ "=", "+=", "-=", "*=", "&=", "|=", "^=" });
            const std::string value = expression(1);
            const std::string rest = expression(1);
            return indent + target + " " + op + " (" + w + " " + writeOp + " " + value + ") + " + rest + ";\n";
        }
        if (kind == 12) {
            return vlaBlockWithChangedBounds(indent);
        }
        if (kind == 13) {
            if (between(0, 1)) {
                return indent + "(void)" + expression(0) + ";\n";
            }
            const std::string read = volatileObject(1);
            return indent + "{ unsigned long da = 0; int dk = 0; do da += *pn ^ " + read
                    + "; while (++dk < 3); ub ^= da; }\n";
        }
        if (kind == 14) {
            const std::string e = between(0, 1) ? "+(" + expression(0) + ")" : unpromotedOperand();
            return indent + "tags = tags * 37 + TAG(" + e + ") * 6 + TAG((typeof(" + e + "))0);\n";
        }
        if (kind == 15 && depth < 2) {
            const std::string type = choose({ "signed char", "unsigned char", "short", "unsigned short", "int",
                    "unsigned", "long", "unsigned long", "__int128", "unsigned __int128" });
            const std::string base = constant(0);
            std::string out = indent + "switch ((" + type + ")((" + base + ") + ((" + expression(0) + ") & 3))) {\n";
            for (const char* offset : { "0", "1", "2" }) {
                out += indent + "case (" + base + ") + " + offset + ":\n" + block(depth, 2);
                if (between(0, 1)) {
                    out += indent + "  break;\n";
                }
            }
            return out + indent + "default:\n" + block(depth, 2) + indent + "}\n";
        }
        return indent + "ua = " + expression(0) + ";\n";
    }

    struct Members {
        std::string body;
        std::string stores;
        std::string format;
        std::string values;
        std::string last;
    };

    Members members(const std::string& object) {
        const int memberCount = between(2, 4);
        Members out;
        for (int i = 0; i < memberCount; ++i) {
            const std::string type = choose({ "char", "short", "int", "long", "unsigned char", "unsigned short",
                    "unsigned", "unsigned long" });
            const std::string member = object + ".m" + std::to_string(i);
            out.body += type + " m" + std::to_string(i) + "; ";
            out.stores += member + " = (" + type + ")opq(" + std::to_string(between(0, 100000)) + "); ";
            out.format += " %ld";
            out.values += ", (long)" + member;
        }
        out.last = "m" + std::to_string(memberCount - 1);
        return out;
    }

    std::string scopedTagFunction() {
        const Members inner = members("gt");
        return "void scopedTag(void) { struct GT { " + inner.body + "} gt; " + inner.stores + "printf(\"%lu"
                + inner.format + " \", (unsigned long)sizeof gt" + inner.values + "); }\n";
    }

    std::string scopedTagBlock(const Members& fileTag) {
        const Members inner = members("gt");
        return "  { struct GT { struct GT *next; " + inner.body + "} gt; " + inner.stores + "printf(\"%lu %lu"
                + inner.format + " \", (unsigned long)sizeof gt, (unsigned long)sizeof *gt.next" + inner.values
                + "); }\n  scopedTag();\n  " + fileTag.stores + "printf(\"%lu %lu" + fileTag.format
                + " \", (unsigned long)sizeof(struct GT), (unsigned long)__builtin_offsetof(struct GT, "
                + fileTag.last + ")" + fileTag.values + ");\n" + scopedTagLoop() + scopedTagLoop();
    }

    std::string scopedTagLoop() {
        const Members inner = members("gf");
        const Members body = members("gb");
        return "  for (struct GF { " + inner.body + "} gf = { 0 }, *gfp = &gf; gfp; gfp = 0) { " + inner.stores
                + "printf(\"%lu" + inner.format + " \", (unsigned long)sizeof gf" + inner.values + "); }\n"
                + "  for (struct GF { " + inner.body + "} *gfp = 0; !gfp; gfp = (void *)1) printf(\"%lu \", "
                + "(unsigned long)sizeof(struct GF { " + body.body + "}));\n";
    }

    std::string prototypeScopeFunction() {
        const std::string a = std::to_string(between(0, 1000));
        const std::string b = std::to_string(between(0, 1000));
        const std::string functions[] = {
            "long ps(long fe_t, struct PS { long a; } *p) { fe_t += p->a; return fe_t; }\n"
                    "long prototypeScope(void) { struct { long a; } x = { " + b + " }; return ps(" + a + ", (void *)&x); }\n",
            "long ps(long (*cb)(long fe_t), long y) { fe_t z = FE1; return y + z + (cb != 0); }\n"
                    "long prototypeScope(void) { return ps(0, " + a + "); }\n",
            "void ps(enum PSE { PSB = " + a + " } e);\ntypedef long PSB;\n"
                    "long prototypeScope(void) { PSB x = " + b + "; return (long)sizeof x + x; }\n",
            "long ps(enum PSE { PSB = " + a + " } e) { return PSB + e; }\n"
                    "long prototypeScope(void) { return ps(" + b + "); }\n",
            "static long psv;\nlong (*ps(long a))(long (*cb)(long fe_t)) { fe_t z = FE1; psv = a + z; return 0; }\n"
                    "long prototypeScope(void) { ps(" + a + "); return psv; }\n",
            "long ps(enum PSE { PSB = " + a + " } e) { char c[PSB + 1]; __typeof__(c) d; return (long)sizeof d + e; }\n"
                    "long prototypeScope(void) { return ps(" + b + "); }\n",
            "static long psv;\nlong (*ps(long a))[sizeof(struct { long (*m)(long fe_t); })] { fe_t z = FE1; psv = a + z; return 0; }\n"
                    "long prototypeScope(void) { ps(" + a + "); return psv; }\n",
            "long prototypeScope(void) {\n"
                    "  void psg(long fe_t);\n"
                    "  long (*fp)(long p[({ fe_t q = FE1; q + " + a + "; })]) = 0;\n"
                    "  return " + b + " + (fp == 0);\n"
                    "}\n",
        };
        return functions[between(0, static_cast<int>(std::size(functions)) - 1)];
    }

    std::string scopedStatement() {
        const std::string declare = "sizeof(enum { GE = " + std::to_string(between(1, 1000)) + " })";
        const std::string redeclare = "printf(\"%ld \", (long)(sizeof(enum { GE = " + std::to_string(between(1, 1000)) + " }) + GE));";
        const std::string use = "printf(\"%ld \", (long)GE);";
        const std::string statements[] = {
            "if (" + declare + ") " + use + " else " + use,
            "if (!GE) ; else printf(\"%ld \", (long)(" + declare + " + GE));",
            "switch (" + declare + ") { default: " + use + " }",
            "while (gi++ < 1 && " + declare + ") " + use,
            "do " + use + " while (printf(\"%ld \", (long)(" + declare + " + GE)) < 0);",
            "for (gi = 0; gi < 1 && " + declare + "; gi++) " + use,
            "if (" + std::string(between(0, 1) ? "!" : "") + declare + ") " + redeclare + " else " + redeclare,
            "if (!GE) gi = " + declare + "; else " + use,
            "switch (" + declare + ") default: " + redeclare,
            "for (gi = 0; gi < 1 && " + declare + "; gi++) " + redeclare,
            "if (sizeof(int (*)(int GE)) == 8) printf(\"%lu \", (unsigned long)sizeof(typeof(GE)));",
            "if (sizeof(int (*)(int fe_t)) == 8) { fe_t gv = FE1; printf(\"%d \", (int)gv); }",
            "if (sizeof(struct { void (*f)(struct GQ *); }) + sizeof(struct GQ { char c[" + std::to_string(between(1, 9))
                    + "]; })) { struct GQ q; printf(\"%lu \", (unsigned long)sizeof q); }",
        };
        return "  { long GE = " + std::to_string(between(0, 1000)) + "; int gi = 0; " + statements[between(0, 12)] + " " + use
                + " }\n";
    }

    std::string packedRecord() {
        const Members record = members("pr");
        const std::string body = "{ " + record.body + "}";
        const std::string packed = "__attribute__((packed))";
        const std::string declarations[] = {
            "struct PR " + body + " pr;",
            "struct " + packed + " PR " + body + " pr;",
            "struct PR " + body + " " + packed + " pr;",
            "struct PR " + body + " pr " + packed + ";",
            "typedef struct PR " + body + " PT " + packed + "; PT pr;",
            "typedef struct PR " + body + " " + packed + " PT; PT pr;",
        };
        const std::string& declaration = declarations[between(0, 5)];
        return "  { " + declaration + " " + record.stores + "printf(\"%lu %lu" + record.format
                + " \", (unsigned long)sizeof(struct PR), (unsigned long)__builtin_offsetof(struct PR, "
                + record.last + ")" + record.values + "); }\n";
    }

    std::string semaBoundRecord() {
        const Members record = members("sb");
        return "  { struct SB { unsigned u; char a[sizeof watched / sizeof *watched]; unsigned : "
                + std::to_string(between(1, 31)) + "; " + record.body + "} sb; " + record.stores + "printf(\"%lu %lu"
                + record.format + " \", (unsigned long)sizeof(struct SB), (unsigned long)((char *)&sb."
                + record.last + " - (char *)&sb)" + record.values + "); }\n";
    }

    std::string constant(int depth) {
        switch (between(0, depth < 3 ? 7 : 1)) {
        case 0:
            return std::to_string(rng()) + "u";
        case 1: {
            const unsigned long high = rng();
            const unsigned long low = rng();
            return std::to_string(high << 32 | low) + "UL";
        }
        case 2: {
            const std::string value = constant(depth + 1);
            const std::string op = choose({ "<<", ">>" });
            return "((" + value + ") + 0u " + op + " " + std::to_string(between(0, 31)) + ")";
        }
        case 3: {
            const std::string condition = constant(depth + 1);
            const std::string yes = constant(depth + 1);
            const std::string no = constant(depth + 1);
            return "(" + condition + " ? " + yes + " : " + no + ")";
        }
        case 4: {
            const std::string type = choose({ "unsigned char", "unsigned short", "unsigned", "unsigned long" });
            return "((" + type + ")(" + constant(depth + 1) + ") + 0u)";
        }
        case 5:
            return choose({ "FW1", "FW2", "FW3", "(FU2 - 2 > 0)", "sizeof(char)", "sizeof(short)", "sizeof(int)",
                    "sizeof(long)", "sizeof(long long)" });
        default: {
            const std::string left = constant(depth + 1);
            const std::string op = choose({ "+", "-", "*", "&", "|", "^", "<", "==" });
            const std::string right = constant(depth + 1);
            return "(" + left + " " + op + " " + right + ")";
        }
        }
    }

    std::string vlaBlockWithChangedBounds(const std::string& indent) {
        const std::string in = indent + "  ";
        std::string out = indent + "{\n";
        out += in + "int vr = (int)((" + expression(1) + ") & 3) + 1;\n";
        out += in + "int vc = (int)((" + expression(1) + ") & 3) + 1;\n";
        out += between(0, 1) ? in + "typedef unsigned long vt[vc];\n" + in + "vt va[vr];\n"
                             : in + "unsigned long va[vr][vc];\n";
        out += in + "for (int vi = 0; vi < vr; vi++)\n" + in + "  for (int vj = 0; vj < vc; vj++)\n";
        out += in + "    va[vi][vj] = " + expression(1) + " + (unsigned long)(vi * 7 + vj);\n";
        const bool viaPointer = between(0, 1);
        const std::string view = viaPointer ? "vp" : "va";
        if (viaPointer) {
            out += in + "unsigned long (*vp)[vc] = va;\n";
        }
        out += in + "ub += ((unsigned long (*)[vc])va)[vr - 1][vc - 1];\n";
        out += in + "ub += ((unsigned long (*)[vc]){va})[vr - 1][vc - 1];\n";
        out += in + "vr " + choose({ "=", "+=", "^=" }) + " (int)((" + expression(1) + ") & 3);\n";
        out += in + "vc " + choose({ "=", "+=", "^=" }) + " (int)((" + expression(1) + ") & 3);\n";
        out += in + "ub += sizeof va + sizeof *" + view + " + " + view + "[sizeof va / sizeof *" + view
                + " - 1][sizeof *" + view + " / sizeof **" + view + " - 1];\n";
        out += in + "for (int vk = 0; vk < (int)(sizeof va / sizeof *va); vk++)\n";
        out += in + "  ub += va[vk][0] + (unsigned long)vk;\n";
        return out + indent + "}\n";
    }

    std::mt19937 rng;
    int variableCount { 0 };
    int expressionDepthLimit { 0 };
};

class DifferentialFuzz : public testing::TestWithParam<int> {};

TEST_P(DifferentialFuzz, matchesGcc) {
    SourceProgram program { ProgramGenerator(static_cast<unsigned>(GetParam())).generate() };
    expectMatchesGcc(program);
}

int seedCount() {
    const char* seeds = std::getenv("TRANS_FUZZ_SEEDS");
    return seeds ? std::stoi(seeds) : 200;
}

INSTANTIATE_TEST_SUITE_P(Compiler, DifferentialFuzz, testing::Range(1, seedCount() + 1),
        [](const testing::TestParamInfo<int>& info) { return "seed" + std::to_string(info.param); });

}
