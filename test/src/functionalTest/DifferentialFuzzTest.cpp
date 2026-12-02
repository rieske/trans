#include "TestFixtures.h"

#include "util/Process.h"

#include <cstdlib>
#include <initializer_list>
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
        // nothing else in the same expression reads.
        std::string out = R"(int printf(const char *, ...);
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
unsigned gz;
)" + zType + R"( *pz;
unsigned long restoreBody(void) { gz = 7; *pz = 9; return 0; }
unsigned long (*volatile restore)(void) = restoreBody;
int main(void) {
)";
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
        const int statementCount = between(10, 30);
        for (int i = 0; i < statementCount; ++i) {
            out += statement(0);
        }
        out += "  unsigned long h = 0;\n  for (int k = 0; k < 16; k++) h = h * 31 + g[k] + gl[k] * 7;\n";
        for (int i = 0; i < variableCount; ++i) {
            out += "  printf(\"%lu \", (unsigned long)v" + std::to_string(i) + ");\n";
        }
        out += "  printf(\"%lu %u %u \", w0, (unsigned)w1, (unsigned)w2);\n";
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
        switch (between(0, depth < expressionDepthLimit ? 10 : 4)) {
        case 0:
            return variable();
        case 1:
            return std::to_string(between(0, 50));
        case 2:
            return "*pa";
        case 3:
            return "*pb";
        case 4:
            return choose({ "ua", "ub", "gu", "gul", "la[1]", "lb[2]" });
        case 5:
            return "g[(" + expression(depth + 1) + ") & 15]";
        case 6:
            return "gl[(" + expression(depth + 1) + ") & 15]";
        case 7: {
            const std::string left = expression(depth + 1);
            const std::string op = choose({ "+", "-", "*", "&", "|", "^" });
            const std::string right = expression(depth + 1);
            return "(" + left + " " + op + " " + right + ")";
        }
        case 8:
            return "opq(" + expression(depth + 1) + ")";
        case 9: {
            const std::string a = expression(depth + 1);
            const std::string b = expression(depth + 1);
            const std::string c = expression(depth + 1);
            return "mix(" + a + ", " + b + ", " + c + ")";
        }
        default: {
            const std::string operand = expression(depth + 1);
            return "(" + operand + " >> " + std::to_string(between(0, 7)) + ")";
        }
        }
    }

    std::string lvalue() {
        switch (between(0, 7)) {
        case 0:
            return variable();
        case 1:
            return "*pa";
        case 2:
            return "*pb";
        case 3:
            return choose({ "ua", "ub", "gu", "gul" });
        case 4:
            return "la[(" + expression(1) + ") & 3]";
        case 5:
            return "lb[(" + expression(1) + ") & 3]";
        case 6:
            return "g[(" + expression(1) + ") & 15]";
        default:
            return "gl[(" + expression(1) + ") & 15]";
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
        const int kind = between(0, 12);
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
        return indent + "ua = " + expression(0) + ";\n";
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
    const std::string reference = program.getSourceFilePath() + ".gcc";
    const auto build = util::runProcess({ "gcc", "-w", "-O0", "-fsanitize=undefined", "-fsanitize-trap=all",
            "-o", reference, program.getSourceFilePath() });
    ASSERT_EQ(build.exitCode, 0) << build.stderrOutput;
    const auto expected = util::runProcess({ reference });
    if (expected.exitCode != 0) {
        GTEST_SKIP() << "undefined behavior in the gcc reference run";
    }

    program.compile();
    program.runAndExpect(expected.stdoutOutput);
}

int seedCount() {
    const char* seeds = std::getenv("TRANS_FUZZ_SEEDS");
    return seeds ? std::stoi(seeds) : 200;
}

INSTANTIATE_TEST_SUITE_P(Compiler, DifferentialFuzz, testing::Range(1, seedCount() + 1),
        [](const testing::TestParamInfo<int>& info) { return "seed" + std::to_string(info.param); });

}
