#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "codegen/InstructionSet.h"
#include "codegen/MemoryOperand.h"
#include "codegen/Register.h"

namespace {

using namespace testing;
using namespace codegen;

InstructionSet instructions { AsmSyntax::Intel };

TEST(IntelInstructionSet, asmSymbolPrefixesSourceNames) {
    EXPECT_THAT(instructions.asmSymbol("abs"), Eq("$abs"));
    EXPECT_THAT(instructions.asmSymbol("mov"), Eq("$mov"));
    EXPECT_THAT(instructions.asmSymbol("rax"), Eq("$rax"));
}

TEST(IntelInstructionSet, asmSymbolLeavesAlreadyEscapedNames) {
    EXPECT_THAT(instructions.asmSymbol("$t0"), Eq("$t0"));
}

TEST(IntelInstructionSet, asmSymbolLeavesEmptyName) {
    EXPECT_THAT(instructions.asmSymbol(""), Eq(""));
}

TEST(IntelInstructionSet, preambleAlignsDataObject) {
    GlobalVariable gv;
    gv.name = "x";
    gv.sizeInBytes = 8;
    gv.alignBytes = 8;
    gv.emission = ObjectEmission::DefineInternal;
    EXPECT_THAT(instructions.preamble({}, { gv }), Eq("default rel\n"
            "\nsection .data\n"
            "\nsection .bss\n"
            "\talign 8\n"
            "\t$x resb 8\n"
            "\nsection .text\n\n"));
}

TEST(IntelInstructionSet, globlAndExternUseRawElfNames) {
    EXPECT_THAT(instructions.globl("abs"), Eq("global abs"));
    EXPECT_THAT(instructions.externDirective("abs"), Eq("extern abs"));
}

TEST(IntelInstructionSet, callPltEscapesLibcName) {
    EXPECT_THAT(instructions.callPlt("abs"), Eq("call $abs wrt ..plt"));
}

TEST(IntelInstructionSet, loadGotEscapesLibcName) {
    Register target { "rax" };
    EXPECT_THAT(instructions.loadGot("abs", target),
            Eq("mov rax, [rel $abs wrt ..got]"));
}

TEST(IntelInstructionSet, leaGlobalEscapesLabel) {
    Register dest { "rbx" };
    EXPECT_THAT(instructions.lea(MemoryOperand::global("neg"), dest),
            Eq("lea rbx, [rel $neg]"));
}

TEST(IntelInstructionSet, globalOperandWithOffset) {
    Register dest { "rbx" };
    EXPECT_THAT(instructions.mov(MemoryOperand::global("g", 8), dest).text, Eq("mov rbx, [rel $g+8]"));
}

TEST(IntelInstructionSet, labelEscapesReservedWord) {
    EXPECT_THAT(instructions.label("abs"), Eq("$abs:"));
}

TEST(IntelInstructionSet, emitsDwordIntegerOps) {
    Register src { "rsi" };
    Register dst { "rdi" };
    EXPECT_THAT(instructions.lshr(dst, 8).text, Eq("shr rdi, cl"));
    EXPECT_THAT(instructions.lshr(dst, 4).text, Eq("shr edi, cl"));
    EXPECT_THAT(instructions.shl(dst, 4).text, Eq("shl edi, cl"));
    EXPECT_THAT(instructions.shr(dst, 4).text, Eq("sar edi, cl"));
    EXPECT_THAT(instructions.add(src, dst, 4).text, Eq("add edi, esi"));
    EXPECT_THAT(instructions.cmp(dst, 1, 4), Eq("cmp edi, 1"));
    EXPECT_THAT(instructions.cdq(), Eq("cdq"));
}

TEST(IntelInstructionSet, extendsInARegister) {
    Register reg { "rax" };
    EXPECT_THAT(instructions.signExtend(reg, 1).text, Eq("movsx rax, al"));
    EXPECT_THAT(instructions.zeroExtend(reg, 1).text, Eq("movzx rax, al"));
    EXPECT_THAT(instructions.signExtend(reg, 2).text, Eq("movsx rax, ax"));
    EXPECT_THAT(instructions.zeroExtend(reg, 2).text, Eq("movzx rax, ax"));
    EXPECT_THAT(instructions.signExtend(reg, 4).text, Eq("movsxd rax, eax"));
    EXPECT_THAT(instructions.zeroExtend(reg, 4).text, Eq("mov eax, eax"));
}

} // namespace
