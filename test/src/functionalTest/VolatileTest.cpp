#include "TestFixtures.h"

#include <algorithm>
#include <regex>
#include <sstream>

namespace {

void expectKeeps(const char* source, const char* output, const char* intel, const char* att) {
    SourceProgram program { source, { "-save-temps" } };
    program.compile();
    program.runAndExpect(output);
    EXPECT_THAT(program.readAssembly(), AnyOf(HasSubstr(intel), HasSubstr(att)));
}

TEST(Compiler, volatileAddReloads) {
    expectKeeps(R"prg(int printf(const char *, ...);
        int main(void) {
            volatile int x;
            int y;
            x = 1;
            y = x + 1;
            printf("%d", y);
            return 0;
        }
    )prg", "2", "add ", "addl");
}

TEST(Compiler, volatileSubtractSelfReloads) {
    expectKeeps(R"prg(int printf(const char *, ...);
        int main(void) {
            volatile int x;
            int y;
            x = 1;
            y = x - x;
            printf("%d", y);
            return 0;
        }
    )prg", "0", "sub eax", "subl");
}

std::string mainAssembly(const std::string& text) {
    const auto at = text.rfind("main:");
    if (at == std::string::npos) {
        return {};
    }
    return text.substr(at);
}

std::vector<std::string> mainLinesMatching(const char* source, const char* output, const std::regex& pattern) {
    SourceProgram program { source, { "-save-temps" } };
    program.compile();
    program.runAndExpect(output);
    std::istringstream lines { mainAssembly(program.readAssembly()) };
    std::vector<std::string> matching;
    for (std::string line; std::getline(lines, line);) {
        if (std::regex_search(line, pattern)) {
            matching.push_back(line);
        }
    }
    return matching;
}

void expectMainAccesses(const char* source, const char* output, const std::string& symbol, std::size_t accesses) {
    EXPECT_EQ(mainLinesMatching(source, output, std::regex { symbol }).size(), accesses);
}

const std::regex throughPointer { R"(\(%r(?!bp\b|sp\b|ip\b)[a-z0-9]+\)|\[r(?!bp\b|sp\b|el\b)[a-z0-9]+)" };
const std::regex narrowRegister { R"(%e[a-z]{2}\b|%r[0-9]+d\b|\be[a-z]{2}\b|\br[0-9]+d\b)" };
const std::regex x87Access { R"(\bfld|\bfstp)" };

std::size_t countMatching(const std::vector<std::string>& lines, const std::regex& pattern) {
    return static_cast<std::size_t>(std::count_if(lines.begin(), lines.end(),
            [&](const std::string& line) { return std::regex_search(line, pattern); }));
}

TEST(Compiler, volatileLongDoubleIsReadOnce) {
    expectMainAccesses(R"prg(int printf(const char *, ...);
        volatile long double gld = 2.5L;
        int main(void) {
            printf("%d", (int)gld);
            return 0;
        }
    )prg", "2", "gld", 1);
}

TEST(Compiler, volatileLongDoubleIsReadAndWrittenOnce) {
    expectMainAccesses(R"prg(int printf(const char *, ...);
        volatile long double gld = 2.5L;
        int main(void) {
            long double x = gld;
            gld = x;
            printf("%d", (int)x);
            return 0;
        }
    )prg", "2", "gld", 2);
}

TEST(Compiler, volatileComplexLongDoubleIsAccessedPerElement) {
    expectMainAccesses(R"prg(int printf(const char *, ...);
        volatile _Complex long double gcl = 2.5L;
        int main(void) {
            _Complex long double x = gcl;
            gcl = x;
            printf("%d", (int)x);
            return 0;
        }
    )prg", "2", "gcl", 4);
}

TEST(Compiler, volatileComplexFloatIsAccessedPerElement) {
    const auto accesses = mainLinesMatching(R"prg(int printf(const char *, ...);
        volatile _Complex float gcf = 2.5f;
        int main(void) {
            _Complex float x = gcf;
            gcf = x;
            printf("%d", (int)x);
            return 0;
        }
    )prg", "2", std::regex { "gcf" });
    EXPECT_EQ(accesses.size(), 4u);
    EXPECT_EQ(countMatching(accesses, narrowRegister), 4u);
}

TEST(Compiler, volatileInt128IsAccessedPerWord) {
    expectMainAccesses(R"prg(int printf(const char *, ...);
        volatile __int128 gwide = 2;
        int main(void) {
            __int128 x = gwide;
            gwide = x;
            printf("%d", (int)x);
            return 0;
        }
    )prg", "2", "gwide", 4);
}

TEST(Compiler, volatileLongDoubleThroughAPointerIsAccessedOnceEachWay) {
    EXPECT_EQ(countMatching(mainLinesMatching(R"prg(int printf(const char *, ...);
        volatile long double gld = 2.5L;
        volatile long double *gp = &gld;
        int main(void) {
            long double x = *gp;
            *gp = x;
            printf("%d", (int)x);
            return 0;
        }
    )prg", "2", throughPointer), x87Access), 2u);
}

TEST(Compiler, volatileComplexFloatThroughAPointerIsAccessedPerElement) {
    EXPECT_EQ(countMatching(mainLinesMatching(R"prg(int printf(const char *, ...);
        volatile _Complex float gcf = 2.5f;
        volatile _Complex float *gp = &gcf;
        int main(void) {
            _Complex float x = *gp;
            *gp = x;
            printf("%d", (int)x);
            return 0;
        }
    )prg", "2", throughPointer), narrowRegister), 4u);
}

TEST(Compiler, volatileVlaBoundIsReadOnce) {
    expectMainAccesses(R"prg(int printf(const char *, ...);
        volatile int gi = 3;
        int main(void) {
            int a[gi];
            printf("%d %d", (int)sizeof a, (int)sizeof a);
            return 0;
        }
    )prg", "12 12", "gi", 1);
}

void expectInlinedVolatileSubtract(const char* source) {
    SourceProgram program { source, { "-save-temps" } };
    program.compile();
    program.runAndExpect("0");
    const std::string main = mainAssembly(program.readAssembly());
    if (functionalTestOptFlag() == "-O0") {
        EXPECT_THAT(main, HasSubstr("diff"));
        return;
    }
    EXPECT_THAT(main, AnyOf(HasSubstr("sub e"), HasSubstr("subl")));
}

TEST(Compiler, inlinedVolatileLocalSubtracts) {
    expectInlinedVolatileSubtract(R"prg(int printf(const char *, ...);
        static int diff(void) {
            volatile int x;
            int y;
            x = 1;
            y = x - x;
            return y;
        }
        int main(void) {
            printf("%d", diff());
            return 0;
        }
    )prg");
}

TEST(Compiler, inlinedVolatileParameterSubtracts) {
    expectInlinedVolatileSubtract(R"prg(int printf(const char *, ...);
        static int diff(volatile int x) {
            return x - x;
        }
        int main(void) {
            int a;
            a = 1;
            printf("%d", diff(a));
            return 0;
        }
    )prg");
}

TEST(Compiler, plainAddStillFolds) {
    SourceProgram program { R"prg(int printf(const char *, ...);
        int main(void) {
            int x;
            int y;
            x = 1;
            y = x + 1;
            printf("%d", y);
            return 0;
        }
    )prg" };
    program.compile();
    program.runAndExpect("2");
}

TEST(Compiler, volatileLocalKeepsValueAcrossLongjmp) {
    SourceProgram program { R"prg(#include <setjmp.h>
        int printf(const char *, ...);
        jmp_buf jb;
        int main(void) {
            volatile long seed = 1;
            long a = seed + 99;
            volatile long x = seed;
            long y = a + x;
            if (setjmp(jb) == 0) {
                x = x + 41;
                longjmp(jb, 1);
            }
            printf("%ld %ld", y, x);
            return 0;
        }
    )prg" };
    program.compile();
    program.runAndExpect("101 42");
}

TEST(Compiler, volatileParameterReadsIncomingValue) {
    SourceProgram program { R"prg(int printf(const char *, ...);
        static long twice(volatile long x) { return x + x; }
        int main(void) {
            long (*volatile call)(volatile long) = twice;
            printf("%ld", call(21));
            return 0;
        }
    )prg" };
    program.compile();
    program.runAndExpect("42");
}

} // namespace
