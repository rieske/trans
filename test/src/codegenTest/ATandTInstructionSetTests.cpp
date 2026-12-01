#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "codegen/InstructionSet.h"
#include "codegen/MemoryOperand.h"
#include "codegen/Register.h"

#include <memory>
#include <string>
#include <vector>

namespace {

using namespace testing;
using namespace codegen;

InstructionSet instructions { AsmSyntax::Att };

const type::sysv::GprForm upper32Zero { 4, type::sysv::GprExtend::Zero };
const type::sysv::GprForm fullWord { 8, type::sysv::GprExtend::None };

std::vector<std::string> texts(const std::vector<Emitted>& emitted) {
    std::vector<std::string> result;
    for (const Emitted& e : emitted) {
        result.push_back(e.text);
    }
    return result;
}

TEST(ATandTInstructionSet, emitsPreamble) {
    EXPECT_THAT(instructions.preamble({}), Eq("\n.section .data\n"
            "\n.section .text\n\n"));
}

TEST(ATandTInstructionSet, preambleAlignsDataObject) {
    GlobalVariable gv;
    gv.name = "x";
    gv.sizeInBytes = 8;
    gv.alignBytes = 8;
    gv.emission = ObjectEmission::DefineInternal;
    EXPECT_THAT(instructions.preamble({}, { gv }), Eq("\n.section .data\n"
            "\n.section .bss\n"
            "\t.align 8\n"
            "x:\n\t.zero 8\n"
            "\n.section .text\n\n"));
}

TEST(ATandTInstructionSet, preambleEmitsOnlyRequestedExterns) {
    EXPECT_THAT(instructions.preamble({}, {}, { "printf", "strtod" }),
            Eq(".extern printf\n"
                    ".extern strtod\n"
                    "\n.section .data\n"
                    "\n.section .text\n\n"));
}

TEST(ATandTInstructionSet, emitsMovToMemoryWithOffset) {
    Register source { "src" };
    Register memoryBase { "memBase" };
    EXPECT_THAT(instructions.mov(source, MemoryOperand::at(memoryBase, 42)), Eq("movq %src, 42(%memBase)"));
}

TEST(ATandTInstructionSet, emitsMovToMemoryWithoutOffset) {
    Register source { "src" };
    Register memoryBase { "memBase" };
    EXPECT_THAT(instructions.mov(source, MemoryOperand::at(memoryBase, 0)), Eq("movq %src, (%memBase)"));
}

TEST(ATandTInstructionSet, emitsNarrowExtends) {
    Register addr { "rax" };
    Register dest { "rbx" };
    EXPECT_THAT(instructions.loadByteZeroExtend(MemoryOperand::at(addr, 0), dest).text, Eq("movzbq (%rax), %rbx"));
    EXPECT_THAT(instructions.loadWordSignExtend(MemoryOperand::at(addr, 0), dest).text, Eq("movswq (%rax), %rbx"));
    EXPECT_THAT(instructions.loadWordZeroExtend(MemoryOperand::at(addr, 0), dest).text, Eq("movzwq (%rax), %rbx"));
}

TEST(ATandTInstructionSet, extendsInARegister) {
    Register reg { "rax" };
    EXPECT_THAT(instructions.signExtend(reg, 1).text, Eq("movsbq %al, %rax"));
    EXPECT_THAT(instructions.zeroExtend(reg, 1).text, Eq("movzbq %al, %rax"));
    EXPECT_THAT(instructions.signExtend(reg, 2).text, Eq("movswq %ax, %rax"));
    EXPECT_THAT(instructions.zeroExtend(reg, 2).text, Eq("movzwq %ax, %rax"));
    EXPECT_THAT(instructions.signExtend(reg, 4).text, Eq("movslq %eax, %rax"));
    EXPECT_THAT(instructions.zeroExtend(reg, 4).text, Eq("movl %eax, %eax"));
}

TEST(ATandTInstructionSet, emitsQuadSubtract) {
    Register reg { "reg" };
    EXPECT_THAT(instructions.sub(reg, 42).text, Eq("subq $42, %reg"));
}

TEST(ATandTInstructionSet, emitsCqo) {
    EXPECT_THAT(instructions.cqo(), Eq("cqto"));
}

TEST(ATandTInstructionSet, emitsUnsignedDiv) {
    Register dst { "rdi" };
    EXPECT_THAT(instructions.div(dst).text, Eq("divq %rdi"));
}

TEST(ATandTInstructionSet, emitsAdcSbbAndUnsignedJumps) {
    Register src { "rsi" };
    Register dst { "rdi" };
    EXPECT_THAT(instructions.adc(src, dst), Eq("adcq %rsi, %rdi"));
    EXPECT_THAT(instructions.sbb(src, dst), Eq("sbbq %rsi, %rdi"));
    EXPECT_THAT(instructions.ja("L"), Eq("ja L"));
    EXPECT_THAT(instructions.jb("L"), Eq("jb L"));
    EXPECT_THAT(instructions.jae("L"), Eq("jae L"));
    EXPECT_THAT(instructions.jbe("L"), Eq("jbe L"));
}

TEST(ATandTInstructionSet, emitsDoubleShiftAndLogicalShr) {
    Register src { "rsi" };
    Register dst { "rdi" };
    EXPECT_THAT(instructions.shld(src, dst), Eq("shldq %cl, %rsi, %rdi"));
    EXPECT_THAT(instructions.shrd(src, dst), Eq("shrdq %cl, %rsi, %rdi"));
    EXPECT_THAT(instructions.lshr(dst, 8).text, Eq("shrq %cl, %rdi"));
    EXPECT_THAT(instructions.lshr(dst, 4).text, Eq("shrl %cl, %edi"));
    EXPECT_THAT(instructions.shl(dst, 4).text, Eq("shll %cl, %edi"));
    EXPECT_THAT(instructions.shr(dst, 4).text, Eq("sarl %cl, %edi"));
    EXPECT_THAT(instructions.add(src, dst, 4).text, Eq("addl %esi, %edi"));
    EXPECT_THAT(instructions.cmp(dst, 1, 4), Eq("cmpl $1, %edi"));
    EXPECT_THAT(instructions.cdq(), Eq("cltd"));
}

TEST(ATandTInstructionSet, emitsLoadGot) {
    Register target { "rax" };
    EXPECT_THAT(instructions.loadGot("printf", target),
            Eq("movq printf@GOTPCREL(%rip), %rax"));
}

TEST(ATandTInstructionSet, globalOperandWithOffset) {
    Register dest { "rbx" };
    EXPECT_THAT(instructions.mov(MemoryOperand::global("g", 8), dest).text, Eq("movq g+8(%rip), %rbx"));
}

TEST(ATandTInstructionSet, emitsCallPlt) {
    EXPECT_THAT(instructions.callPlt("printf"), Eq("call printf@plt"));
}

TEST(ATandTInstructionSet, asmSymbolIsIdentity) {
    EXPECT_THAT(instructions.asmSymbol("abs"), Eq("abs"));
    EXPECT_THAT(instructions.asmSymbol("L$str1"), Eq("L$str1"));
}

TEST(ATandTInstructionSet, globlAndExternUseRawElfNames) {
    EXPECT_THAT(instructions.globl("abs"), Eq(".globl abs"));
    EXPECT_THAT(instructions.externDirective("abs"), Eq(".extern abs"));
}

TEST(ATandTInstructionSet, callNamedRegisterLikeLabelIsDirect) {
    EXPECT_THAT(instructions.call("r10"), Eq("call r10"));
}

TEST(ATandTInstructionSet, emitsCallIndirect) {
    Register target { "r10" };
    EXPECT_THAT(instructions.callIndirect(target), Eq("call *%r10"));
}

TEST(ATandTInstructionSet, emitsX87LoadStore) {
    Register base { "rbp" };
    EXPECT_THAT(instructions.loadX87(MemoryOperand::at(base, -16)), Eq("fldt -16(%rbp)"));
    EXPECT_THAT(instructions.storeX87(MemoryOperand::at(base, -16)), Eq("fstpt -16(%rbp)"));
    EXPECT_THAT(instructions.loadX87(MemoryOperand::at(base, -8), 8), Eq("fldl -8(%rbp)"));
    EXPECT_THAT(instructions.faddp(), Eq("faddp %st, %st(1)"));
    EXPECT_THAT(instructions.fsubp(), Eq("fsubrp %st, %st(1)"));
    EXPECT_THAT(instructions.fucomip(), Eq("fucomip %st(1), %st"));
}

TEST(ATandTInstructionSet, emitsBswapWidths) {
    Register rax { "rax" };
    EXPECT_THAT(texts(instructions.bswap(rax, 2)), ElementsAre("rolw $8, %ax", "andq $0xffff, %rax"));
    EXPECT_THAT(texts(instructions.bswap(rax, 4)), ElementsAre("bswap %eax"));
    EXPECT_THAT(texts(instructions.bswap(rax, 8)), ElementsAre("bswap %rax"));
}

TEST(ATandTInstructionSet, emitsCtzWidths) {
    Register rax { "rax" };
    EXPECT_THAT(instructions.ctz(rax, 4).text, Eq("bsfl %eax, %eax"));
    EXPECT_THAT(instructions.ctz(rax, 8).text, Eq("bsfq %rax, %rax"));
}


TEST(ATandTInstructionSet, arithmeticLeavesTheFormOfItsWidth) {
    Register a { "rax" };
    Register b { "rbx" };
    using Binary = Emitted (InstructionSet::*)(const Register&, const Register&, int) const;
    const Binary binaries[] = { &InstructionSet::add, &InstructionSet::sub, &InstructionSet::and_,
            &InstructionSet::or_, &InstructionSet::xor_ };
    for (Binary op : binaries) {
        EXPECT_EQ((instructions.*op)(a, b, 4).form, upper32Zero);
        EXPECT_EQ((instructions.*op)(a, b, 8).form, fullWord);
    }
    using Unary = Emitted (InstructionSet::*)(const Register&, int) const;
    const Unary unaries[] = { &InstructionSet::imul, &InstructionSet::idiv, &InstructionSet::div,
            &InstructionSet::neg, &InstructionSet::not_, &InstructionSet::inc, &InstructionSet::dec,
            &InstructionSet::shl, &InstructionSet::shr, &InstructionSet::lshr, &InstructionSet::ctz };
    for (Unary op : unaries) {
        EXPECT_EQ((instructions.*op)(a, 4).form, upper32Zero);
        EXPECT_EQ((instructions.*op)(a, 8).form, fullWord);
    }
    EXPECT_EQ(instructions.add(a, 8).form, fullWord);
    EXPECT_EQ(instructions.sub(a, 8).form, fullWord);
}

TEST(ATandTInstructionSet, loadsLeaveTheFormOfWhatTheyLoad) {
    Register addr { "rax" };
    Register dest { "rbx" };
    const MemoryOperand source = MemoryOperand::at(addr, 0);
    using type::sysv::GprExtend;
    EXPECT_EQ(instructions.loadByteSignExtend(source, dest).form, (type::sysv::GprForm { 1, GprExtend::Sign }));
    EXPECT_EQ(instructions.loadByteZeroExtend(source, dest).form, (type::sysv::GprForm { 1, GprExtend::Zero }));
    EXPECT_EQ(instructions.loadWordSignExtend(source, dest).form, (type::sysv::GprForm { 2, GprExtend::Sign }));
    EXPECT_EQ(instructions.loadWordZeroExtend(source, dest).form, (type::sysv::GprForm { 2, GprExtend::Zero }));
    EXPECT_EQ(instructions.loadDwordSignExtend(source, dest).form, (type::sysv::GprForm { 4, GprExtend::Sign }));
    EXPECT_EQ(instructions.movDword(source, dest).form, upper32Zero);
    EXPECT_EQ(instructions.mov(source, dest).form, fullWord);
}

TEST(ATandTInstructionSet, extensionsLeaveTheFormTheyExtendFrom) {
    Register reg { "rax" };
    using type::sysv::GprExtend;
    EXPECT_EQ(instructions.signExtend(reg, 1).form, (type::sysv::GprForm { 1, GprExtend::Sign }));
    EXPECT_EQ(instructions.zeroExtend(reg, 2).form, (type::sysv::GprForm { 2, GprExtend::Zero }));
    EXPECT_EQ(instructions.signExtend(reg, 4).form, (type::sysv::GprForm { 4, GprExtend::Sign }));
    EXPECT_EQ(instructions.zeroExtend(reg, 4).form, upper32Zero);
}

TEST(ATandTInstructionSet, bswapLeavesTheFormOfItsLastWrite) {
    Register rax { "rax" };
    EXPECT_EQ(instructions.bswap(rax, 2).back().form, fullWord);
    EXPECT_EQ(instructions.bswap(rax, 4).back().form, upper32Zero);
    EXPECT_EQ(instructions.bswap(rax, 8).back().form, fullWord);
}

}
