#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "codegen/StackMachine.h"
#include "codegen/InstructionSet.h"
#include "codegen/IrBuilders.h"
#include "codegen/IrStringTable.h"
#include "codegen/JumpCondition.h"

#include <algorithm>
#include <deque>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

using testing::StrEq;
using namespace codegen;

TEST(Register, getNameIsStored) {
    Register r { "rax" };
    EXPECT_EQ(r.getName(), "rax");
    EXPECT_EQ(&r.getName(), &r.getName());
}

TEST(Amd64Registers, classListsHaveFixedSizes) {
    Amd64Registers regs;
    EXPECT_EQ(regs.getGeneralPurposeRegisters().size(), 14u);
    EXPECT_EQ(regs.getCallerSavedRegisters().size(), 8u);
    EXPECT_EQ(regs.getCalleeSavedRegisters().size(), 5u);
    EXPECT_EQ(regs.getIntegerArgumentRegisters().size(), 6u);
    EXPECT_EQ(regs.getGeneralPurposeRegisters()[0], &regs.getRetrievalRegister());
    EXPECT_EQ(regs.getIntegerArgumentRegisters()[0]->getName(), "rdi");
}

TEST(Amd64Registers, classListsAreStored) {
    Amd64Registers regs;
    EXPECT_EQ(&regs.getGeneralPurposeRegisters(), &regs.getGeneralPurposeRegisters());
    EXPECT_EQ(&regs.getCallerSavedRegisters(), &regs.getCallerSavedRegisters());
    EXPECT_EQ(&regs.getCalleeSavedRegisters(), &regs.getCalleeSavedRegisters());
    EXPECT_EQ(&regs.getIntegerArgumentRegisters(), &regs.getIntegerArgumentRegisters());
}

TEST(Amd64Registers, bindingAValueAgainMovesItToTheNewRegister) {
    Amd64Registers regs;
    Value value { 1, 0, Type::INTEGRAL, 8 };
    regs.bind(regs.getRetrievalRegister(), value);

    regs.bind(regs.getCounterRegister(), value);

    EXPECT_EQ(regs.registerOf(value), &regs.getCounterRegister());
    EXPECT_EQ(regs.valueIn(regs.getRetrievalRegister()), nullptr);
}

TEST(Amd64Registers, bindingIntoARegisterHoldingAnotherValueIsAnInternalError) {
    Amd64Registers regs;
    Value held { 1, 0, Type::INTEGRAL, 8 };
    Value other { 2, 1, Type::INTEGRAL, 8 };
    regs.bind(regs.getRetrievalRegister(), held);

    EXPECT_THROW(regs.bind(regs.getRetrievalRegister(), other), std::logic_error);
}

TEST(Amd64Registers, bindingAMultiWordValueIsAnInternalError) {
    Amd64Registers regs;
    Value wide { 1, 0, Type::INTEGRAL, 16 };

    EXPECT_THROW(regs.bind(regs.getRetrievalRegister(), wide), std::logic_error);
}

class StackMachineTest: public testing::Test {
public:
    StackMachineTest() :
            registers { std::make_unique<Amd64Registers>() },
            generalPurposeRegisters { registers->getGeneralPurposeRegisters() },
            rax { generalPurposeRegisters[0] },
            rbx { generalPurposeRegisters[1] },
            rcx { generalPurposeRegisters[2] }
    {
    }

protected:
    int n(std::string_view text) {
        return names.intern(text);
    }

    Value intValue(std::string name) {
        return { names.intern(std::move(name)), 0, Type::INTEGRAL, 8 };
    }

    void expectCode(std::string expectedCode) {
        EXPECT_THAT(assemblyCode.str(), StrEq(expectedCode));
    }

    bool holds(Register* reg, const Value& value) {
        const Value* held = registers->valueIn(*reg);
        return held && held->id() == value.id();
    }

    void expectRegisterContains(Register* reg, Value val) {
        EXPECT_TRUE(holds(reg, val));
    }

    Value narrow(std::string name, int index, int size, type::sysv::GprExtend ext) {
        type::sysv::Classification cls = type::sysv::integerScalar(size);
        cls.gprExtend = ext;
        return { names.intern(std::move(name)), index, Type::INTEGRAL, size, cls };
    }

    void expectNarrowAdd(int size, type::sysv::GprExtend ext, const std::string& extension) {
        Value a = narrow("a", 0, size, ext);
        Value b = narrow("b", 1, size, ext);
        Value r = narrow("r", 2, size, ext);
        registers->bind(*rax, a);
        registers->bind(*rbx, b);
        StackMachine stackMachine { &assemblyCode, att, *registers, names };
        stackMachine.setScope({ a, b, r });
        stackMachine.add(a.id(), b.id(), r.id());
        expectCode("\tmovq %rax, %rcx\n\taddl %ebx, %ecx\n" + extension);
        expectRegisterContains(rcx, r);
    }

    void expectRegisterCachedWiden(Value operand, Value result, bool signHighWord, const std::string& code) {
        registers->bind(*rax, operand);
        StackMachine stackMachine { &assemblyCode, att, *registers, names };
        stackMachine.setScope({ operand, result });
        stackMachine.widenInteger(operand.id(), result.id(), signHighWord);
        expectCode(code);
        expectRegisterContains(rbx, result);
    }

    Procedure testProc(std::string name, std::vector<Value> locals = {}, std::vector<Value> args = {},
            bool memoryReturn = false, bool variadic = false) {
        Procedure procedure;
        procedure.name = names.intern(std::move(name));
        procedure.frame.locals = std::move(locals);
        procedure.frame.arguments = std::move(args);
        procedure.memoryReturn = memoryReturn;
        procedure.variadic = variadic;
        internProcedureTemps(names, procedure);
        return procedure;
    }

    IrStringTable names;
    InstructionSet att { AsmSyntax::Att };
    InstructionSet intel { AsmSyntax::Intel };
    Amd64Registers extraRegs;
    std::unique_ptr<Amd64Registers> registers;
    std::stringstream assemblyCode { };

    std::vector<Register*> generalPurposeRegisters;

    Register* rax;
    Register* rbx;
    Register* rcx;

    Value v1 { names.intern("v1"), 0, Type::INTEGRAL, 8 };
    Value v2 { names.intern("v2"), 1, Type::INTEGRAL, 8 };
    Value v3 { names.intern("v3"), 2, Type::INTEGRAL, 8 };

private:

};

TEST_F(StackMachineTest, procedureCall_doesNotPushUnusedCallerSavedRegisters) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };

    stackMachine.callProcedure(n("procedure"));

    expectCode("\txorq %rax, %rax\n"
            "\tcall procedure@plt\n");
}

TEST_F(StackMachineTest, functionAddress_leaDefinedProcedure) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    Value fp = intValue("fp");
    stackMachine.registerDefinedProcedure(n("foo"));
    stackMachine.startProcedure(testProc("foo", { fp }, { }));
    assemblyCode.str("");

    stackMachine.functionAddress(n("foo"), n("fp"));

    expectCode("\tlea rax, [rel $foo]\n");
}

TEST_F(StackMachineTest, functionAddress_loadsExternViaGot) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    Value fp = intValue("fp");
    stackMachine.registerDefinedProcedure(n("proc"));
    stackMachine.startProcedure(testProc("proc", { fp }, { }));
    assemblyCode.str("");

    stackMachine.functionAddress(n("printf"), n("fp"));

    expectCode("\tmov rax, [rel $printf wrt ..got]\n");
}

TEST_F(StackMachineTest, assignLabelAddress_leaPoolLabel) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    Value s = intValue("s");
    stackMachine.startProcedure(testProc("proc", { s }, { }));
    assemblyCode.str("");

    stackMachine.assignLabelAddress(n("L$str1"), n("s"));

    expectCode("\tlea rax, [rel $L$str1]\n");
}

TEST_F(StackMachineTest, callProcedure_sameTuDoesNotUsePlt) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.registerDefinedProcedure(n("foo"));

    stackMachine.callProcedure(n("foo"));

    expectCode("\txor rax, rax\n"
            "\tcall $foo\n");
}

TEST_F(StackMachineTest, callProcedure_externUsesPlt) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };

    stackMachine.callProcedure(n("printf"));

    expectCode("\txor rax, rax\n"
            "\tcall $printf wrt ..plt\n");
}

// Target already in a callee-saved reg survives spillCallerSavedRegisters → mov to r10.
TEST_F(StackMachineTest, callProcedureIndirect_movesRegisterTargetToR10) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    Value junk = intValue("junk");
    Value fp = { names.intern("fp"), 1, Type::INTEGRAL, 8 };
    stackMachine.startProcedure(testProc("proc", { junk, fp }, { }));
    // Occupy rax so the next functionAddress binds fp to rbx (callee-saved).
    stackMachine.functionAddress(n("a"), n("junk"));
    stackMachine.functionAddress(n("foo"), n("fp"));
    assemblyCode.str("");

    stackMachine.callProcedureIndirect(n("fp"));

    // Spill junk from rax (retrieval reg), then mov callee-saved fp → r10 and call.
    expectCode("\tmov [rbp + -16], rax\n"
            "\txor rax, rax\n"
            "\tmov r10, rbx\n"
            "\tcall r10\n");
}

TEST_F(StackMachineTest, callProcedureIndirect_loadsMemoryTargetToR10) {
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    Value fp = intValue("fp");
    stackMachine.startProcedure(testProc("proc", { fp }, { }));
    assemblyCode.str("");

    stackMachine.callProcedureIndirect(n("fp"));

    // Local starts in a frame slot; load into r10 then indirect call.
    EXPECT_THAT(assemblyCode.str(), testing::HasSubstr("call r10"));
    EXPECT_THAT(assemblyCode.str(), testing::HasSubstr("r10"));
}

TEST_F(StackMachineTest, procedureCall_storesAllDirtyCallerSavedRegisters) {
    std::deque<Value> values;
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        registers->bind(*reg, values.emplace_back(names.intern(reg->getName()), 0, Type::INTEGRAL, 4));
    }
    StackMachine stackMachine { &assemblyCode, att, *registers, names };

    stackMachine.callProcedure(n("procedure"));

    expectCode("\tmovl %eax, (%rsp)\n"
            "\tmovl %ecx, (%rsp)\n"
            "\tmovl %edx, (%rsp)\n"
            "\tmovl %esi, (%rsp)\n"
            "\tmovl %edi, (%rsp)\n"
            "\tmovl %r8d, (%rsp)\n"
            "\tmovl %r9d, (%rsp)\n"
            "\tmovl %r10d, (%rsp)\n"
            "\tmovl %r11d, (%rsp)\n"
            "\txorq %rax, %rax\n"
            "\tcall procedure@plt\n");
}

TEST_F(StackMachineTest, callDoesNotStoreDeadExpressionTempInCallerSaved) {
    Value temp { names.intern("t"), 0, Type::INTEGRAL, 8 };
    temp.markExpressionTemp();
    Procedure procedure = testProc("proc", { temp }, { });
    procedure.body = { ir::call(n("foo")) };

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");
    registers->bind(*rcx, temp);

    stackMachine.emit(ir::call(n("foo")));

    EXPECT_THAT(assemblyCode.str(), testing::HasSubstr("call"));
    EXPECT_THAT(assemblyCode.str(), testing::Not(testing::HasSubstr("rcx")));
    EXPECT_THAT(assemblyCode.str(), testing::Not(testing::HasSubstr("ecx")));
}

TEST_F(StackMachineTest, retrieveIntoARegisterBoundValueDropsTheStaleCopy) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.startProcedure(testProc("proc", { v1, v2, v3 }, { }));
    stackMachine.add(v1.id(), v2.id(), v3.id());
    const auto holdsV3 = [&](Register* reg) { return holds(reg, v3); };
    const auto stale = std::ranges::find_if(generalPurposeRegisters, holdsV3);
    ASSERT_NE(stale, generalPurposeRegisters.end());

    stackMachine.emit(ir::retrieve(v3.id()));

    EXPECT_FALSE(holdsV3(*stale));
}

TEST_F(StackMachineTest, addressOfARegisterBoundValueWritesItBackFirst) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.startProcedure(testProc("proc", { v1, v2, v3 }, { }));
    stackMachine.add(v1.id(), v2.id(), v3.id());
    const auto holdsV3 = [&](Register* reg) { return holds(reg, v3); };
    const auto stale = std::ranges::find_if(generalPurposeRegisters, holdsV3);
    ASSERT_NE(stale, generalPurposeRegisters.end());
    assemblyCode.str("");

    stackMachine.emit(ir::addressOf(v3.id(), v1.id()));

    const std::string code = assemblyCode.str();
    EXPECT_NE(code.find("lea"), std::string::npos);
    EXPECT_LT(code.find("mov"), code.find("lea"));
    EXPECT_FALSE(holdsV3(*stale));
}

TEST_F(StackMachineTest, x87StoreIntoARegisterBoundValueDropsTheStaleCopy) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    Value a { names.intern("a"), 0, Type::FLOATING, 8 };
    Value b { names.intern("b"), 1, Type::FLOATING, 8 };
    Value r { names.intern("r"), 2, Type::FLOATING, 8 };
    Value ld { names.intern("ld"), 3, Type::FLOATING, 16 };
    stackMachine.startProcedure(testProc("proc", { a, b, r, ld }, { }));
    stackMachine.add(a.id(), b.id(), r.id());
    const auto holdsR = [&](Register* reg) { return holds(reg, r); };
    const auto stale = std::ranges::find_if(generalPurposeRegisters, holdsR);
    ASSERT_NE(stale, generalPurposeRegisters.end());

    stackMachine.emit(ir::assign(ld.id(), r.id()));

    EXPECT_FALSE(holdsR(*stale));
}

TEST_F(StackMachineTest, anInPlaceOperationLeavesItsResultInOneRegister) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.startProcedure(testProc("proc", { v1, v2, v3 }, { }));
    stackMachine.add(v1.id(), v2.id(), v3.id());

    stackMachine.andCommand(v3.id(), v2.id(), v3.id());

    const auto holdsV3 = [&](Register* reg) { return holds(reg, v3); };
    EXPECT_EQ(std::ranges::count_if(generalPurposeRegisters, holdsV3), 1);
}

// Variadic ABI: AL must be 0 when no vector args are passed (e.g. printf with integers only)
TEST_F(StackMachineTest, procedureCall_clearsRaxForVariadicAlRequirement) {
    StackMachine stackMachine { &assemblyCode, att, extraRegs, names };
    Value value = intValue("value");
    stackMachine.startProcedure(testProc("proc", { value }, { }));
    assemblyCode.str("");

    stackMachine.procedureArgument(value.id());
    stackMachine.callProcedure(n("printf"));

    expectCode("\tmovq -16(%rbp), %rdi\n"
            "\txorq %rax, %rax\n"
            "\tcall printf@plt\n");
}

TEST_F(StackMachineTest, procedureStart_storesCalleeSavedRegisters) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };

    stackMachine.startProcedure(testProc("proc", { }, { }));

    expectCode(".globl proc\n"
            "proc:\n"
            "\tpushq %rbp\n"
            "\tmovq %rsp, %rbp\n"
            "\tsubq $8, %rsp\n"
            "\tpushq %rbx\n"
            "\tpushq %r12\n"
            "\tpushq %r13\n"
            "\tpushq %r14\n"
            "\tpushq %r15\n");
}

TEST_F(StackMachineTest, o0SingleReturnMatchesGcc) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setOptLevel(0);
    stackMachine.startProcedure(testProc("proc", { }, { }));
    assemblyCode.str("");

    stackMachine.returnFromProcedure();
    stackMachine.endProcedure();

    expectCode("\tleave\n"
            "\tret\n");
}

TEST_F(StackMachineTest, o0AddDoesNotUseCalleeSaved) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setOptLevel(0);
    Value a = intValue("a");
    Value b = intValue("b");
    Value r = intValue("r");
    stackMachine.startProcedure(testProc("proc", { a, b, r }, {}));
    assemblyCode.str("");

    stackMachine.add(a.id(), b.id(), r.id());

    EXPECT_THAT(assemblyCode.str(), testing::Not(testing::HasSubstr("%rbx")));
    EXPECT_THAT(assemblyCode.str(), testing::Not(testing::HasSubstr("%r12")));
}

TEST_F(StackMachineTest, o0TwoReturnsShareEpilogue) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setOptLevel(0);
    Procedure procedure = testProc("proc", { }, { });
    procedure.body.push_back(Instruction { Op::VoidReturn });
    procedure.body.push_back(Instruction { Op::VoidReturn });
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");

    stackMachine.returnFromProcedure();
    stackMachine.returnFromProcedure();
    stackMachine.endProcedure();

    expectCode("\tjmp __epi1\n"
            "\tjmp __epi1\n"
            "__epi1:\n"
            "\tleave\n"
            "\tret\n");
}

TEST_F(StackMachineTest, procedureReturn_returnsWithNoCalleeRegistersSaved) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };

    stackMachine.returnFromProcedure();

    expectCode("\tleave\n"
            "\tret\n");
}

TEST_F(StackMachineTest, procedureReturn_popsCalleeSavedRegisters) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.startProcedure(testProc("proc", { }, { }));
    assemblyCode.str("");

    stackMachine.returnFromProcedure();

    expectCode("\tleaq -48(%rbp), %rsp\n"
            "\tpopq %r15\n"
            "\tpopq %r14\n"
            "\tpopq %r13\n"
            "\tpopq %r12\n"
            "\tpopq %rbx\n"
            "\tleave\n"
            "\tret\n");
}

TEST_F(StackMachineTest, procedureArgumentPassing_firstIntegerArgumentIsPassedInRDI) {
    StackMachine stackMachine { &assemblyCode, att, extraRegs, names };
    Value value = intValue("value");
    stackMachine.startProcedure(testProc("proc", { value }, { }));
    assemblyCode.str("");

    stackMachine.procedureArgument(value.id());
    stackMachine.callProcedure(n("procedure"));

    expectCode("\tmovq -16(%rbp), %rdi\n"
            "\txorq %rax, %rax\n"
            "\tcall procedure@plt\n");
}

// Odd number of stack args needs 8-byte padding so RSP is 16-byte aligned before call
TEST_F(StackMachineTest, procedureCall_padsStackForOddNumberOfStackArguments) {
    StackMachine stackMachine { &assemblyCode, att, extraRegs, names };
    std::vector<Value> locals;
    for (int i = 0; i < 7; ++i) {
        locals.push_back({ names.intern("a" + std::to_string(i)), i, Type::INTEGRAL, 8 });
    }
    stackMachine.startProcedure(testProc("proc", locals, { }));
    assemblyCode.str("");

    for (const auto& local : locals) {
        stackMachine.procedureArgument(local.id());
    }
    stackMachine.callProcedure(n("procedure"));

    expectCode("\tmovq -64(%rbp), %rdi\n"
            "\tmovq -56(%rbp), %rsi\n"
            "\tmovq -48(%rbp), %rdx\n"
            "\tmovq -40(%rbp), %rcx\n"
            "\tmovq -32(%rbp), %r8\n"
            "\tmovq -24(%rbp), %r9\n"
            "\tsubq $16, %rsp\n"
            "\tmovq -16(%rbp), %rax\n"
            "\tmovq %rax, (%rsp)\n"
            "\txorq %rax, %rax\n"
            "\tcall procedure@plt\n"
            "\taddq $16, %rsp\n");
}

// The seventh integer is an eightbyte on the stack. A narrow scalar is extended
// the same way as a register argument, so the upper half is not leftover stack.
void expectNarrowStackArg(IrStringTable& names, std::stringstream& assemblyCode, InstructionSet& syntax,
        Amd64Registers& regs, Value seventh, const char* seventhLoad) {
    StackMachine stackMachine { &assemblyCode, syntax, regs, names };
    std::vector<Value> locals;
    for (int i = 0; i < 6; ++i) {
        locals.push_back({ names.intern("a" + std::to_string(i)), i, Type::INTEGRAL, 8 });
    }
    locals.push_back(std::move(seventh));
    Procedure procedure;
    procedure.name = names.intern("proc");
    procedure.frame.locals = std::move(locals);
    internProcedureTemps(names, procedure);
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");
    assemblyCode.clear();
    for (int i = 0; i < 6; ++i) {
        stackMachine.procedureArgument(names.intern("a" + std::to_string(i)));
    }
    stackMachine.procedureArgument(names.intern("n"));
    stackMachine.callProcedure(names.intern("procedure"));

    const std::string expected =
            std::string("\tmovq -64(%rbp), %rdi\n"
            "\tmovq -56(%rbp), %rsi\n"
            "\tmovq -48(%rbp), %rdx\n"
            "\tmovq -40(%rbp), %rcx\n"
            "\tmovq -32(%rbp), %r8\n"
            "\tmovq -24(%rbp), %r9\n"
            "\tsubq $16, %rsp\n")
            + seventhLoad
            + "\txorq %rax, %rax\n"
            "\tcall procedure@plt\n"
            "\taddq $16, %rsp\n";
    EXPECT_THAT(assemblyCode.str(), StrEq(expected));
}

TEST_F(StackMachineTest, signedNarrowIntegerStackArgumentIsSignExtended) {
    type::sysv::Classification narrow = type::sysv::integerScalar(4);
    narrow.gprExtend = type::sysv::GprExtend::Sign;
    expectNarrowStackArg(names, assemblyCode, att, extraRegs,
            Value { names.intern("n"), 6, Type::INTEGRAL, 4, narrow },
            "\tmovslq -16(%rbp), %rax\n"
            "\tmovq %rax, (%rsp)\n");
}

TEST_F(StackMachineTest, unsignedNarrowIntegerStackArgumentIsZeroExtended) {
    expectNarrowStackArg(names, assemblyCode, att, extraRegs,
            Value { names.intern("n"), 6, Type::INTEGRAL, 4 },
            "\tmovl -16(%rbp), %eax\n"
            "\tmovq %rax, (%rsp)\n");
}

TEST_F(StackMachineTest, narrowAggregateStackArgumentKeepsItsWidth) {
    expectNarrowStackArg(names, assemblyCode, att, extraRegs,
            Value { names.intern("n"), 6, Type::INTEGRAL, 4,
                    type::sysv::scalar(type::sysv::Class::Integer, 4) },
            "\tleaq (%rsp), %rax\n"
            "\tleaq -16(%rbp), %rbx\n"
            "\tmovl (%rbx), %r10d\n"
            "\tmovl %r10d, (%rax)\n");
}

TEST_F(StackMachineTest, setScopeRejectsDuplicateInternId) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope({ v1 });
    EXPECT_THROW(stackMachine.setScope({ v1 }), std::logic_error);
}

TEST_F(StackMachineTest, sub_reg_reg) {
    // given
    registers->bind(*rax, v1);
    registers->bind(*rbx, v2);

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.sub(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq %rax, %rcx\n"
            "\tsubq %rbx, %rcx\n");

    expectRegisterContains(rax, v1);
    expectRegisterContains(rbx, v2);
    expectRegisterContains(rcx, v3);
}

TEST_F(StackMachineTest, sub_volatileExpressionTempResultStaysInRegister) {
    registers->bind(*rax, v1);
    registers->bind(*rbx, v2);
    Value temp = v3;
    temp.markExpressionTemp();
    temp.markVolatile();

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, temp });

    stackMachine.sub(v1.id(), v2.id(), temp.id());

    expectCode("\tmovq %rax, %rcx\n"
            "\tsubq %rbx, %rcx\n");
    expectRegisterContains(rcx, temp);
}

TEST_F(StackMachineTest, sub_volatileLocalResultIsStored) {
    registers->bind(*rax, v1);
    registers->bind(*rbx, v2);
    Value local = v3;
    local.markVolatile();

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, local });

    stackMachine.sub(v1.id(), v2.id(), local.id());

    expectCode("\tmovq %rax, %rcx\n"
            "\tsubq %rbx, %rcx\n"
            "\tmovq %rcx, 16(%rsp)\n");
    EXPECT_EQ(registers->valueIn(*rcx), nullptr);
}

TEST_F(StackMachineTest, sub_reg_mem) {
    // given
    registers->bind(*rax, v1);

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.sub(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq %rax, %rbx\n"
            "\tmovq 8(%rsp), %rcx\n"
            "\tsubq %rcx, %rbx\n");

    expectRegisterContains(rax, v1);
    expectRegisterContains(rbx, v3);
}

TEST_F(StackMachineTest, sub_mem_reg) {
    // given
    registers->bind(*rax, v2);

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.sub(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq (%rsp), %rbx\n"
            "\tsubq %rax, %rbx\n");

    expectRegisterContains(rax, v2);
    expectRegisterContains(rbx, v3);
}

TEST_F(StackMachineTest, sub_mem_mem) {
    // given
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.sub(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq (%rsp), %rax\n"
            "\tmovq 8(%rsp), %rbx\n"
            "\tsubq %rbx, %rax\n");

    expectRegisterContains(rax, v3);
}

TEST_F(StackMachineTest, add_signedIntResultIsSignExtendedInItsRegister) {
    expectNarrowAdd(4, type::sysv::GprExtend::Sign, "\tmovslq %ecx, %rcx\n");
}

TEST_F(StackMachineTest, add_unsignedCharResultIsZeroExtendedInItsRegister) {
    expectNarrowAdd(1, type::sysv::GprExtend::Zero, "\tmovzbq %cl, %rcx\n");
}

TEST_F(StackMachineTest, add_unsignedIntResultIsAlreadyExtendedByThe32BitAdd) {
    expectNarrowAdd(4, type::sysv::GprExtend::Zero, "");
}

TEST_F(StackMachineTest, widen_registerCachedIntIsARegisterCopy) {
    expectRegisterCachedWiden(narrow("i", 0, 4, type::sysv::GprExtend::Sign),
            Value { names.intern("l"), 1, Type::INTEGRAL, 8 }, true, "\tmovq %rax, %rbx\n");
}

TEST_F(StackMachineTest, widen_signedCharToUnsignedStillZeroExtends) {
    expectRegisterCachedWiden(narrow("c", 0, 1, type::sysv::GprExtend::Sign),
            narrow("u", 1, 4, type::sysv::GprExtend::Zero), false, "\tmovq %rax, %rbx\n\tmovl %ebx, %ebx\n");
}

TEST_F(StackMachineTest, dereference_narrowLoadIsNotExtendedAgain) {
    Value p = intValue("p");
    Value c = narrow("c", 1, 1, type::sysv::GprExtend::Sign);
    registers->bind(*rax, p);
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope({ p, c });

    stackMachine.dereference(p.id(), c.id());

    expectCode("\tmovsbq (%rax), %rbx\n");
    expectRegisterContains(rbx, c);
}

TEST_F(StackMachineTest, narrowRegisterParameterIsExtendedInItsArgumentRegister) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    Value n = narrow("n", 0, 4, type::sysv::GprExtend::Sign);

    stackMachine.startProcedure(testProc("proc", { }, { n }));

    EXPECT_THAT(assemblyCode.str(), testing::HasSubstr("\tmovslq %edi, %rdi\n"));
    expectRegisterContains(registers->getIntegerArgumentRegisters()[0], n);
}

TEST_F(StackMachineTest, narrowReturnValueIsExtendedInRax) {
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    Value r = narrow("r", 0, 1, type::sysv::GprExtend::Sign);
    stackMachine.startProcedure(testProc("proc", { r }, { }));
    stackMachine.callProcedure(n("f"));
    assemblyCode.str("");

    stackMachine.emit(ir::retrieve(r.id()));

    expectCode("\tmovsbq %al, %rax\n");
    expectRegisterContains(rax, r);
}

TEST_F(StackMachineTest, add_reg_reg) {
    // given
    registers->bind(*rax, v1);
    registers->bind(*rbx, v2);

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.add(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq %rax, %rcx\n"
            "\taddq %rbx, %rcx\n");

    expectRegisterContains(rax, v1);
    expectRegisterContains(rbx, v2);
    expectRegisterContains(rcx, v3);
}

TEST_F(StackMachineTest, add_reg_mem) {
    // given
    registers->bind(*rax, v1);

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.add(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq %rax, %rbx\n"
            "\tmovq 8(%rsp), %rcx\n"
            "\taddq %rcx, %rbx\n");

    expectRegisterContains(rax, v1);
    expectRegisterContains(rbx, v3);
}

TEST_F(StackMachineTest, add_mem_reg) {
    // given
    registers->bind(*rax, v2);

    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.add(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq (%rsp), %rbx\n"
            "\taddq %rax, %rbx\n");

    expectRegisterContains(rax, v2);
    expectRegisterContains(rbx, v3);
}

TEST_F(StackMachineTest, add_mem_mem) {
    // given
    StackMachine stackMachine { &assemblyCode, att, *registers, names };
    stackMachine.setScope( { v1, v2, v3 });

    // when
    stackMachine.add(v1.id(), v2.id(), v3.id());

    // then
    expectCode("\tmovq (%rsp), %rax\n"
            "\tmovq 8(%rsp), %rbx\n"
            "\taddq %rbx, %rax\n");

    expectRegisterContains(rax, v3);
}

TEST_F(StackMachineTest, variadicPrologueDumpsGpAndXmmSaveArea) {
    Value named { names.intern("n"), 0, Type::INTEGRAL, 4 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("varfn", {}, { named }, false, true));

    const std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("rdi"));
    EXPECT_THAT(code, testing::HasSubstr("xmm0"));
}

TEST_F(StackMachineTest, nonVariadicPrologueDoesNotDumpXmmSaveArea) {
    Value named { names.intern("n"), 0, Type::INTEGRAL, 4 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("plain", {}, { named }, false, false));

    const std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::Not(testing::HasSubstr("xmm0")));
}

// Floating args go in xmm0.. and set AL for variadic callees (SysV).
TEST_F(StackMachineTest, intelFloatingArgumentUsesXmmAndSetsAl) {
    Value d { names.intern("d"), 0, Type::FLOATING, 8 };
    Value fmt { names.intern("fmt"), 1, Type::INTEGRAL, 8 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("caller", { d, fmt }, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.procedureArgument(fmt.id());
    stackMachine.procedureArgument(d.id());
    stackMachine.callProcedure(n("printf"));

    std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("xmm0"));
    EXPECT_THAT(code, testing::HasSubstr("call $printf"));
    // AL = number of vector registers used (mov to rax/eax both set AL).
    EXPECT_TRUE(code.find("mov rax, 1") != std::string::npos
            || code.find("mov eax, 1") != std::string::npos);
}

// float32 call arg is movd into xmm, not movq.
TEST_F(StackMachineTest, intelFloat32CallArgUsesMovd) {
    Value fmt { names.intern("fmt"), 0, Type::INTEGRAL, 8 };
    Value f { names.intern("f"), 1, Type::FLOATING, 4 };
    Value code { names.intern("code"), 2, Type::INTEGRAL, 8 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("caller", { fmt, f, code }, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.procedureArgument(fmt.id());
    stackMachine.procedureArgument(f.id());
    stackMachine.procedureArgument(code.id());
    stackMachine.callProcedure(n("callee"));

    std::string codeAsm = assemblyCode.str();
    EXPECT_THAT(codeAsm, testing::HasSubstr("movd xmm0"));
    EXPECT_THAT(codeAsm, testing::Not(testing::HasSubstr("movq xmm0")));
}

// AL counts xmm0..xmm7 only; a ninth float does not set AL to 9.
TEST_F(StackMachineTest, intelNinthFloatDoesNotCountTowardAl) {
    std::vector<Value> locals;
    for (int i = 0; i < 9; ++i) {
        locals.push_back({ names.intern("f" + std::to_string(i)), i, Type::FLOATING, 8 });
    }
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("caller", locals, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    for (int i = 0; i < 9; ++i) {
        stackMachine.procedureArgument(n("f" + std::to_string(i)));
    }
    stackMachine.callProcedure(n("callee"));

    std::string code = assemblyCode.str();
    EXPECT_TRUE(code.find("mov rax, 8") != std::string::npos
            || code.find("mov eax, 8") != std::string::npos);
    EXPECT_TRUE(code.find("mov rax, 9") == std::string::npos
            && code.find("mov eax, 9") == std::string::npos);
}

TEST_F(StackMachineTest, intelMultiWordArgumentCopiesOntoStack) {
    Value big { names.intern("big"), 0, Type::INTEGRAL, 24 };
    std::vector<Value> locals { big };
    std::vector<Value> namedArgs;
    for (int i = 0; i < 6; ++i) {
        namedArgs.push_back({ names.intern("a" + std::to_string(i)), i + 1, Type::INTEGRAL, 8 });
        locals.push_back(namedArgs.back());
    }
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("caller", locals, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    for (const auto& a : namedArgs) {
        stackMachine.procedureArgument(a.id());
    }
    stackMachine.procedureArgument(big.id());
    stackMachine.callProcedure(n("callee"));

    std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("sub rsp, 32"));
    EXPECT_THAT(code, testing::HasSubstr("add rsp, 32"));
}

TEST_F(StackMachineTest, intelCallWithMemoryReturnDestLeasIntoRdi) {
    Value dest { names.intern("dest"), 0, Type::INTEGRAL, 24 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("caller", { dest }, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.callProcedure(n("make"), dest.id());

    std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("lea rdi"));
    EXPECT_THAT(code, testing::HasSubstr("call $make"));
}

TEST_F(StackMachineTest, intelMemoryReturnCopiesObjectToSretAndLeavesPointerInRax) {
    Value ret { names.intern("ret"), 0, Type::INTEGRAL, 24 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("make", { ret }, {}, true));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.returnFromProcedure(ret.id());

    std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("rax"));
    EXPECT_THAT(code, testing::Not(testing::HasSubstr("mov rdx, rax")));
}

TEST_F(StackMachineTest, intelFloat32LvalueAssignUsesDword) {
    Value f { names.intern("f"), 0, Type::FLOATING, 4 };
    Value p { names.intern("p"), 1, Type::INTEGRAL, 8 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("storef", { f, p }, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.lvalueAssign(n("f"), n("p"));

    EXPECT_THAT(assemblyCode.str(), testing::HasSubstr("dword"));
}

// SSE path for double add: load bits, addsd, park result.
TEST_F(StackMachineTest, intelFloatingAddUsesAddsd) {
    Value a { names.intern("a"), 0, Type::FLOATING, 8 };
    Value b { names.intern("b"), 1, Type::FLOATING, 8 };
    Value r { names.intern("r"), 2, Type::FLOATING, 8 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("fadd", { a, b, r }, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.add(n("a"), n("b"), n("r"));

    std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("addsd"));
    EXPECT_THAT(code, testing::HasSubstr("xmm0"));
    EXPECT_THAT(code, testing::HasSubstr("xmm1"));
}

TEST_F(StackMachineTest, intelFloat32AddUsesAddss) {
    Value a { names.intern("a"), 0, Type::FLOATING, 4 };
    Value b { names.intern("b"), 1, Type::FLOATING, 4 };
    Value r { names.intern("r"), 2, Type::FLOATING, 4 };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(testProc("faddss", { a, b, r }, {}));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.add(n("a"), n("b"), n("r"));

    std::string code = assemblyCode.str();
    EXPECT_THAT(code, testing::HasSubstr("addss"));
    EXPECT_THAT(code, testing::Not(testing::HasSubstr("addsd")));
}

TEST_F(StackMachineTest, condJumpDiamondSpillsLiveArgNotDeadTemp) {
    Value a = intValue("a");
    Value t = intValue("t");
    t.markExpressionTemp();
    t.setLastUseOrdinal(2);
    Procedure procedure = testProc("f", { t }, { a });
    procedure.body = {
            ir::add(n("a"), n("a"), n("t")),
            ir::jump(n("else"), JumpCondition::IF_EQUAL),
            ir::ret(n("t")),
            ir::label(n("else")),
            ir::ret(n("a")),
    };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.emit(procedure.body[0]);
    stackMachine.emit(procedure.body[1]);

    expectCode("\tmov rax, rdi\n"
            "\tadd rax, rdi\n"
            "\tmov [rbp + -8], rdi\n"
            "\tje $else\n");
}

TEST_F(StackMachineTest, storeThroughPointerDoesNotSpillNonAddressTakenValues) {
    Value a = intValue("a");
    Value t = intValue("t");
    Value p = intValue("p");
    t.markExpressionTemp();
    t.setLastUseOrdinal(1);
    Procedure procedure = testProc("f", { t, p }, { a });
    procedure.body = {
            ir::add(n("a"), n("a"), n("t")),
            ir::lvalueAssign(n("t"), n("p")),
    };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.emit(procedure.body[0]);
    stackMachine.emit(procedure.body[1]);

    expectCode("\tmov rax, rdi\n"
            "\tadd rax, rdi\n"
            "\tmov rbx, [rbp + -16]\n"
            "\tmov [rbx], rax\n");
}

TEST_F(StackMachineTest, storeThroughPointerSpillsAddressTakenObject) {
    Value a = intValue("a");
    Value t = intValue("t");
    Value p = intValue("p");
    t.markExpressionTemp();
    t.setLastUseOrdinal(2);
    Procedure procedure = testProc("f", { t, p }, { a });
    procedure.body = {
            ir::addressOf(n("a"), n("p")),
            ir::add(n("a"), n("a"), n("t")),
            ir::lvalueAssign(n("t"), n("p")),
    };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.emit(procedure.body[0]);
    stackMachine.emit(procedure.body[1]);
    stackMachine.emit(procedure.body[2]);

    expectCode("\tmov [rbp + -8], rdi\n"
            "\tlea rax, [rbp + -8]\n"
            "\tmov rbx, [rbp + -8]\n"
            "\tmov rcx, [rbp + -8]\n"
            "\tadd rbx, rcx\n"
            "\tmov [rbp + -8], rcx\n"
            "\tmov [rax], rbx\n");
}

TEST_F(StackMachineTest, callStoresLiveArgNotDeadTemp) {
    Value a = intValue("a");
    Value t { names.intern("t"), 0, Type::INTEGRAL, 8 };
    Value junk1 { names.intern("j1"), 1, Type::INTEGRAL, 8 };
    Value junk2 { names.intern("j2"), 2, Type::INTEGRAL, 8 };
    t.markExpressionTemp();
    t.setLastUseOrdinal(1);
    Procedure procedure = testProc("f", { t, junk1, junk2 }, { a });
    procedure.body = {
            ir::add(n("a"), n("a"), n("t")),
            ir::call(n("foo")),
            ir::ret(n("a")),
    };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.registerDefinedProcedure(n("foo"));
    stackMachine.startProcedure(procedure);
    stackMachine.functionAddress(n("foo"), n("j1"));
    stackMachine.functionAddress(n("foo"), n("j2"));
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.emit(procedure.body[0]);
    stackMachine.emit(procedure.body[1]);

    expectCode("\tmov rcx, rdi\n"
            "\tadd rcx, rdi\n"
            "\tmov [rbp + -24], rax\n"
            "\tmov [rbp + -8], rdi\n"
            "\txor rax, rax\n"
            "\tcall $foo\n");
}

TEST_F(StackMachineTest, callStoresLoopCarriedTemp) {
    Value t { names.intern("t"), 0, Type::INTEGRAL, 8 };
    Value junk1 { names.intern("j1"), 1, Type::INTEGRAL, 8 };
    Value junk2 { names.intern("j2"), 2, Type::INTEGRAL, 8 };
    t.markExpressionTemp();
    t.setLastUseOrdinal(2);
    Procedure procedure = testProc("f", { t, junk1, junk2 }, {});
    procedure.body = {
            ir::label(n("L")),
            ir::add(n("t"), n("t"), n("t")),
            ir::call(n("foo")),
            ir::jump(n("L")),
    };
    StackMachine stackMachine { &assemblyCode, intel, extraRegs, names };
    stackMachine.registerDefinedProcedure(n("foo"));
    stackMachine.startProcedure(procedure);
    assemblyCode.str("");
    assemblyCode.clear();

    stackMachine.emit(procedure.body[0]);
    stackMachine.functionAddress(n("foo"), n("j1"));
    stackMachine.functionAddress(n("foo"), n("j2"));
    stackMachine.emit(procedure.body[1]);
    stackMachine.emit(procedure.body[2]);

    expectCode("$L:\n"
            "\tlea rax, [rel $foo]\n"
            "\tlea rbx, [rel $foo]\n"
            "\tmov rcx, [rbp + -32]\n"
            "\tmov rdx, [rbp + -32]\n"
            "\tadd rcx, rdx\n"
            "\tmov [rbp + -24], rax\n"
            "\tmov [rbp + -32], rcx\n"
            "\txor rax, rax\n"
            "\tcall $foo\n");
}

}
