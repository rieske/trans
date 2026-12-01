#include "SysVAbiInteropHarness.h"

namespace {

using sysv_abi_interop::Compiler;
using sysv_abi_interop::linkRunExpect;

// Callees that trust SysV 32/64-bit extension (no re-extend from dil/di).
constexpr const char* kNarrowGprLibGcc = R"prg(
        int take_uc32(unsigned char);
        int take_sc32(char);
        int take_us32(unsigned short);
        long take_ui64(unsigned);
        __asm__(
            ".text\n"
            ".globl take_uc32\n"
            "take_uc32:\n"
            "  movl %edi, %eax\n"
            "  ret\n"
            ".globl take_sc32\n"
            "take_sc32:\n"
            "  movl %edi, %eax\n"
            "  ret\n"
            ".globl take_us32\n"
            "take_us32:\n"
            "  movl %edi, %eax\n"
            "  ret\n"
            ".globl take_ui64\n"
            "take_ui64:\n"
            "  movq %rdi, %rax\n"
            "  ret\n"
        );
    )prg";

constexpr const char* kNarrowGprMainTrans = R"prg(
        int printf(const char *, ...);
        int take_uc32(unsigned char);
        int take_sc32(char);
        int take_us32(unsigned short);
        long take_ui64(unsigned);
        int main(void) {
            unsigned char uc[1];
            char sc[1];
            unsigned short us[2];
            unsigned ui;
            long wid;
            uc[0] = 255;
            sc[0] = -1;
            us[0] = 65535;
            us[1] = 1;
            ui = 0;
            ui = ui - 1;
            wid = take_ui64(ui);
            printf("%d %d %d %d", take_uc32(uc[0]), take_sc32(sc[0]), take_us32(us[0]),
                    (int)(wid > 0));
            return 0;
        }
    )prg";

constexpr const char* kNarrowGprLibTrans = R"prg(
        int take_uc(unsigned char c) {
            return c;
        }
        int take_sc(char c) {
            return c;
        }
        int take_us(unsigned short s) {
            return s;
        }
        unsigned take_ui(unsigned u) {
            return u;
        }
        long take_si(int i) {
            return i;
        }
    )prg";

constexpr const char* kNarrowGprMainGcc = R"prg(
        int printf(const char *, ...);
        int take_uc(unsigned char);
        int take_sc(char);
        int take_us(unsigned short);
        unsigned take_ui(unsigned);
        int main(void) {
            printf("%d %d %d %d", take_uc(255), take_sc(-1), take_us(65535), (int)take_ui(4294967295u));
            return 0;
        }
    )prg";

// Narrow arguments and return values whose upper register bits are not extended.
constexpr const char* kDirtyArgsMainGcc = R"prg(
        int printf(const char *, ...);
        int call_dirty_uc(void);
        int call_dirty_sc(void);
        int call_dirty_us(void);
        long call_dirty_si(void);
        __asm__(
            ".text\n"
            ".globl call_dirty_uc\n"
            "call_dirty_uc:\n"
            "  movabsq $0x1234567890abcdff, %rdi\n"
            "  jmp take_uc\n"
            ".globl call_dirty_sc\n"
            "call_dirty_sc:\n"
            "  movabsq $0x1234567890abcdff, %rdi\n"
            "  jmp take_sc\n"
            ".globl call_dirty_us\n"
            "call_dirty_us:\n"
            "  movabsq $0x1234567890abffff, %rdi\n"
            "  jmp take_us\n"
            ".globl call_dirty_si\n"
            "call_dirty_si:\n"
            "  movabsq $0x12345678ffffffff, %rdi\n"
            "  jmp take_si\n"
        );
        int main(void) {
            printf("%d %d %d %ld", call_dirty_uc(), call_dirty_sc(), call_dirty_us(), call_dirty_si());
            return 0;
        }
    )prg";

constexpr const char* kDirtyReturnsLibGcc = R"prg(
        signed char ret_sc(void);
        unsigned short ret_us(void);
        int ret_si(void);
        __asm__(
            ".text\n"
            ".globl ret_sc\n"
            "ret_sc:\n"
            "  movabsq $0x1234567890abcd80, %rax\n"
            "  ret\n"
            ".globl ret_us\n"
            "ret_us:\n"
            "  movabsq $0x1234567890abfffe, %rax\n"
            "  ret\n"
            ".globl ret_si\n"
            "ret_si:\n"
            "  movabsq $0x12345678fffffffe, %rax\n"
            "  ret\n"
        );
    )prg";

constexpr const char* kDirtyReturnsMainTrans = R"prg(
        int printf(const char *, ...);
        signed char ret_sc(void);
        unsigned short ret_us(void);
        int ret_si(void);
        int main(void) {
            long a = ret_sc();
            long b = ret_us();
            long c = ret_si();
            printf("%ld %ld %ld", a, b, c);
            return 0;
        }
    )prg";

TEST(SysVAbi, narrowArgumentsAreExtendedByTheTransCallee) {
    ASSERT_NO_FATAL_FAILURE(linkRunExpect(
            "sysv_narrow_dirty_args", Compiler::Trans, Compiler::Gcc,
            kNarrowGprLibTrans, kDirtyArgsMainGcc, "255 -1 65535 -1"));
}

TEST(SysVAbi, narrowReturnValuesAreExtendedByTheTransCaller) {
    ASSERT_NO_FATAL_FAILURE(linkRunExpect(
            "sysv_narrow_dirty_returns", Compiler::Gcc, Compiler::Trans,
            kDirtyReturnsLibGcc, kDirtyReturnsMainTrans, "-128 65534 -2"));
}

TEST(SysVAbi, narrowGprExtend_transCallsGcc) {
    ASSERT_NO_FATAL_FAILURE(linkRunExpect(
            "sysv_narrow_gpr_tg", Compiler::Gcc, Compiler::Trans,
            kNarrowGprLibGcc, kNarrowGprMainTrans, "255 -1 65535 1"));
}

TEST(SysVAbi, narrowGprExtend_gccCallsTrans) {
    ASSERT_NO_FATAL_FAILURE(linkRunExpect(
            "sysv_narrow_gpr_gt", Compiler::Trans, Compiler::Gcc,
            kNarrowGprLibTrans, kNarrowGprMainGcc, "255 -1 65535 -1"));
}
} // namespace
