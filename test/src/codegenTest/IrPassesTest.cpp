#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "codegen/GlobalVariable.h"
#include "codegen/Instruction.h"
#include "codegen/IrBuilders.h"
#include "codegen/IrPasses.h"
#include "codegen/Value.h"
#include "types/SysVClassify.h"

#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <string_view>

#include "codegen/IrStringTable.h"

namespace {

using namespace testing;
using namespace codegen;

struct IrN {
    IrStringTable& t;
    int operator()(std::string_view s) const { return t.intern(s); }
};

Procedure makeProc(IrStringTable& strings, std::string_view name, std::vector<Instruction> body,
        ProcedureFrame frame = {}) {
    Procedure p;
    p.name = strings.intern(name);
    p.frame = std::move(frame);
    p.body = std::move(body);
    internProcedureTemps(strings, p);
    return p;
}

codegen::Value integral(IrStringTable& strings, std::string_view name, int size = 4) {
    return codegen::Value { strings.intern(name), 0, codegen::Type::INTEGRAL, size };
}

codegen::Value floating(IrStringTable& strings, std::string_view name, int size = 8) {
    return codegen::Value { strings.intern(name), 0, codegen::Type::FLOATING, size };
}

ProcedureFrame ints(IrStringTable& strings, std::initializer_list<std::string_view> names, int size = 4) {
    ProcedureFrame frame;
    for (std::string_view name : names) {
        frame.locals.push_back(integral(strings, name, size));
    }
    return frame;
}

ProcedureFrame exprTemps(IrStringTable& strings, std::initializer_list<std::string_view> names,
        int size = 4) {
    ProcedureFrame frame = ints(strings, names, size);
    for (auto& local : frame.locals) {
        local.markExpressionTemp();
    }
    return frame;
}

TEST(IrPasses, sealProcedures_padsFallOffEnd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::assignConstant(n("1"), n("t0")) }));

    ir = sealProcedures(std::move(ir));

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 1\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, sealProcedures_doesNotPadExplicitReturn) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f",
            { ir::assignConstant(n("0"), n("t0")), ir::ret(n("t0")) },
            ProcedureFrame { { codegen::Value { n("t0"), 0, codegen::Type::INTEGRAL, 8 } }, {} }));

    ir = sealProcedures(std::move(ir));

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 0\n"
            "\tRETURN t0\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, sealProcedures_padsAfterFallthroughToExitLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::zeroCompare(n("x")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("y")),
            ir::label(n("end")),
    }));

    ir = sealProcedures(std::move(ir));

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tCMP x, 0\n"
            "\tJE end\n"
            "\tINC y\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, applyCfgPasses_removesRedundantGoto) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("L")),
            ir::label(n("L")),
            ir::inc(n("x")),
    }));

    ir = applyCfgPasses(std::move(ir));

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "L:\n"
            "\tINC x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, applyCfgPasses_keepsConditionalAndNonAdjacent) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::jump(n("M")),
            ir::label(n("L")),
            ir::inc(n("x")),
            ir::label(n("M")),
    }));

    ir = applyCfgPasses(std::move(ir));

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tJE L\n"
            "\tGOTO M\n"
            "L:\n"
            "\tINC x\n"
            "M:\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, applyCfgPasses_atO0KeepsLabeledDeadBlock) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("end")),
            ir::label(n("dead")),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }));

    ir = applyCfgPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tGOTO end\n"
            "dead:\n"
            "\tINC x\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, applyCfgPasses_atO0DoesNotThreadJumps) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::zeroCompare(n("x")),
            ir::jump(n("A"), JumpCondition::IF_EQUAL),
            ir::inc(n("y")),
            ir::jump(n("end")),
            ir::label(n("A")),
            ir::jump(n("B")),
            ir::label(n("B")),
            ir::inc(n("z")),
            ir::label(n("end")),
            ir::voidReturn(),
    }));

    ir = applyCfgPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), HasSubstr("JE A"));
    EXPECT_THAT(toString(ir), HasSubstr("A:"));
}

TEST(IrPasses, applyCfgPasses_atO1ThreadsAndDropsTrampoline) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::zeroCompare(n("x")),
            ir::jump(n("A"), JumpCondition::IF_EQUAL),
            ir::inc(n("y")),
            ir::jump(n("end")),
            ir::label(n("A")),
            ir::jump(n("B")),
            ir::label(n("B")),
            ir::inc(n("z")),
            ir::label(n("end")),
            ir::voidReturn(),
    }));

    ir = applyCfgPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tCMP x, 0\n"
            "\tJE B\n"
            "\tINC y\n"
            "\tGOTO end\n"
            "B:\n"
            "\tINC z\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, applyCfgPasses_atO1DropsLabeledDeadBlock) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("end")),
            ir::label(n("dead")),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }));

    ir = applyCfgPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_atO0StillRemovesJumpToNext) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("L")),
            ir::label(n("L")),
            ir::inc(n("x")),
    }));

    ir = runIrPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "L:\n"
            "\tINC x\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_composesSealAndPeephole) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("done")),
            ir::label(n("done")),
    }));

    ir = runIrPasses(std::move(ir));

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "done:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_addsTwoAssignConstants) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tt2 := 2\n"
            "\tt3 := 3\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_chainsInBlock) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::add(n("t3"), n("t2"), n("t4")),
            ir::ret(n("t4")),
    }, ints(ir.strings, { "t1", "t2", "t3", "t4" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tt2 := 2\n"
            "\tt3 := 3\n"
            "\tt4 := 5\n"
            "\tRETURN t4\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_assignOfKnownConstantBecomesConstant) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t0")),
            ir::assign(n("t0"), n("a")),
            ir::assignConstant(n("2"), n("t1")),
            ir::assign(n("t1"), n("b")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::ret(n("t2")),
    }, ints(ir.strings, { "t0", "a", "t1", "b", "t2" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 1\n"
            "\ta := 1\n"
            "\tt1 := 2\n"
            "\tb := 2\n"
            "\tt2 := 3\n"
            "\tRETURN t2\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_assignConvertsKnownConstantToTheDestinationType) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    type::sysv::Classification sign = type::sysv::integerScalar(1);
    sign.gprExtend = type::sysv::GprExtend::Sign;
    ProcedureFrame frame;
    frame.locals = {
        codegen::Value { n("sc"), 0, Type::INTEGRAL, 1, sign }, integral(ir.strings, "i1"),
        integral(ir.strings, "uc", 1), integral(ir.strings, "i2"),
        integral(ir.strings, "l", 8), integral(ir.strings, "i4"),
    };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("-1"), n("sc")),
            ir::assign(n("sc"), n("i1")),
            ir::assignConstant(n("255"), n("uc")),
            ir::assign(n("uc"), n("i2")),
            ir::assignConstant(n("0x100000002"), n("l")),
            ir::assign(n("l"), n("i4")),
            ir::ret(n("i1")),
    }, std::move(frame)));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tsc := -1\n"
            "\ti1 := 0xffffffff\n"
            "\tuc := 255\n"
            "\ti2 := 255\n"
            "\tl := 0x100000002\n"
            "\ti4 := 2\n"
            "\tRETURN i1\n"
            "ENDPROC f\n"));
}

// Fails if foldConstants is changed to collect escapes over the whole body up front, the way
// copyPropagate and eliminateDeadTemps do: x would be escaped from instruction 0, fold lost.

TEST(IrPasses, foldConstants_foldsBeforeAddressIsTakenLater) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("5"), n("x")),
            ir::assignConstant(n("1"), n("t1")),
            ir::add(n("x"), n("t1"), n("t2")),
            ir::addressOf(n("x"), n("p")),
            ir::ret(n("t2")),
    }, ints(ir.strings, { "x", "t1", "t2", "p" }, 8)));

    foldConstants(ir.procedures.front(), ir.strings);

    // x is still 5 where t2 is computed; the later &x cannot reach backwards.
    EXPECT_THAT(toString(ir), HasSubstr("\tt2 := 6\n"));
}

TEST(IrPasses, foldConstants_skipsMixedWithNonConst) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::add(n("t1"), n("x"), n("t2")),
            ir::ret(n("t2")),
    }, ints(ir.strings, { "t1", "t2", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tt2 := t1 + x\n"
            "\tRETURN t2\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_addZeroBecomesAssign) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("z")),
            ir::add(n("x"), n("z"), n("t")),
            ir::ret(n("t")),
    }, ints(ir.strings, { "z", "x", "t" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tz := 0\n"
            "\tt := x\n"
            "\tRETURN t\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_mulOneBecomesAssign) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("one")),
            ir::mul(n("one"), n("x"), n("t")),
            ir::ret(n("t")),
    }, ints(ir.strings, { "one", "x", "t" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("\tt := x\n"));
}

TEST(IrPasses, foldConstants_mulZeroBecomesConstant) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("z")),
            ir::mul(n("x"), n("z"), n("t")),
            ir::ret(n("t")),
    }, ints(ir.strings, { "z", "x", "t" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("\tt := 0\n"));
}

TEST(IrPasses, foldConstants_andSelfBecomesAssign) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::andOp(n("x"), n("x"), n("t")),
            ir::ret(n("t")),
    }, ints(ir.strings, { "x", "t" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("\tt := x\n"));
}

TEST(IrPasses, foldConstants_xorSelfBecomesZero) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::xorOp(n("x"), n("x"), n("t")),
            ir::ret(n("t")),
    }, ints(ir.strings, { "x", "t" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("\tt := 0\n"));
}

TEST(IrPasses, foldConstants_shiftZeroBecomesAssign) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("z")),
            ir::shl(n("x"), n("z"), n("t")),
            ir::ret(n("t")),
    }, ints(ir.strings, { "z", "x", "t" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("\tt := x\n"));
}

TEST(IrPasses, foldConstants_unaryMinusAndNot) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::unaryMinus(n("t1"), n("t2")),
            ir::assignConstant(n("0"), n("t3")),
            ir::unaryNot(n("t3"), n("t4")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t1", "t2", "t3", "t4" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tt2 := 0xffffffff\n"
            "\tt3 := 0\n"
            "\tt4 := 0xffffffff\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_divByZeroUnchanged) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("0"), n("t2")),
            ir::div(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tt2 := 0\n"
            "\tt3 := t1 / t2\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_andHexMask) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0xf"), n("t1")),
            ir::assignConstant(n("0x3"), n("t2")),
            ir::andOp(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 0xf\n"
            "\tt2 := 0x3\n"
            "\tt3 := 3\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_clearsAtLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::jump(n("L")),
            ir::label(n("L")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tGOTO L\n"
            "L:\n"
            "\tt2 := 2\n"
            "\tt3 := t1 + t2\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_skipsFloat) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame;
    frame.locals.push_back(floating(ir.strings, "t1"));
    frame.locals.push_back(floating(ir.strings, "t2"));
    frame.locals.push_back(floating(ir.strings, "t3"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0x3ff0000000000000"), n("t1")),
            ir::assignConstant(n("0x4000000000000000"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t1 + t2"));
}

TEST(IrPasses, foldConstants_skipsEscapedLocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t0")),
            ir::assign(n("t0"), n("a")),
            ir::addressOf(n("a"), n("p")),
            ir::assignConstant(n("2"), n("t1")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::assignConstant(n("1"), n("t2")),
            ir::add(n("a"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t0", "a", "p", "t1", "t2", "t3" }, 8)));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := a + t2"));
}

TEST(IrPasses, applyCfgPasses_doesNotFold) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    ir = applyCfgPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t1 + t2"));
}

TEST(IrPasses, runIrPasses_atO0DoesNotFold) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    ir = runIrPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t1 + t2"));
}

TEST(IrPasses, runIrPasses_atO1Folds) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, ints(ir.strings, { "t1", "t2", "t3" })));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := 3"));
    EXPECT_THAT(toString(ir), Not(HasSubstr("t1 + t2")));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedAssignConstants) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::ret(n("t2")),
    }, exprTemps(ir.strings, { "t1", "t2" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt2 := 2\n"
            "\tRETURN t2\n"
            "ENDPROC f\n"));
    EXPECT_EQ(ir.procedures.front().frame.locals.size(), 1u);
}

TEST(IrPasses, eliminateDeadTemps_keepsAVolatileLoadWhoseResultIsUnused) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "p", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::dereference(n("p"), n("t1"), true),
            ir::dereference(n("p"), n("t2")),
            ir::voidReturn(),
    }, std::move(frame)));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := *p (volatile)\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_dropsDeadAssignAndUnary) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assign(n("t1"), n("t2")),
            ir::unaryMinus(n("t2"), n("t3")),
            ir::voidReturn(),
    }, exprTemps(ir.strings, { "t1", "t2", "t3" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
    EXPECT_TRUE(ir.procedures.front().frame.locals.empty());
}

TEST(IrPasses, eliminateDeadTemps_keepsJoinAssignsWithLaterUse) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::zeroCompare(n("x")),
            ir::jump(n("els"), JumpCondition::IF_EQUAL),
            ir::assignConstant(n("0"), n("t")),
            ir::jump(n("done")),
            ir::label(n("els")),
            ir::assignConstant(n("1"), n("t")),
            ir::label(n("done")),
            ir::ret(n("t")),
    }, exprTemps(ir.strings, { "x", "t" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t := 0"));
    EXPECT_THAT(toString(ir), HasSubstr("t := 1"));
}

TEST(IrPasses, eliminateDeadTemps_dropsDeadNamedLocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame;
    frame.locals.push_back(integral(ir.strings, "t0"));
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(integral(ir.strings, "a"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t0")),
            ir::assign(n("t0"), n("a")),
            ir::voidReturn(),
    }, std::move(frame)));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
    EXPECT_TRUE(ir.procedures.front().frame.locals.empty());
}

TEST(IrPasses, eliminateDeadTemps_keepsVolatileNamedLocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame;
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.back().markVolatile();
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("a")),
            ir::voidReturn(),
    }, std::move(frame)));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("a := 1"));
}

TEST(IrPasses, eliminateDeadTemps_keepsDivIntoNamedLocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame;
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::div(n("x"), n("y"), n("a")),
            ir::voidReturn(),
    }, std::move(frame)));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("a := x / y"));
}

TEST(IrPasses, eliminateDeadTemps_keepsAddressTaken) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t0", "p", "t1" }, 8);
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t0")),
            ir::addressOf(n("t0"), n("p")),
            ir::assignConstant(n("2"), n("t0")),
            ir::dereference(n("p"), n("t1")),
            ir::ret(n("t1")),
    }, std::move(frame)));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t0 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t0 := 1"));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedAdd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::add(n("x"), n("t1"), n("t2")),
            ir::ret(n("x")),
    }, exprTemps(ir.strings, { "t1", "t2", "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedPointerOffset) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("i")),
            ir::pointerOffset(n("p"), n("i"), 4, n("q"), false),
            ir::ret(n("p")),
    }, exprTemps(ir.strings, { "i", "p", "q" }, 8)));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN p\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_keepsInc) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::inc(n("x")),
            ir::voidReturn(),
    }, exprTemps(ir.strings, { "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("INC x"));
}

TEST(IrPasses, eliminateDeadTemps_keepsStore) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t")),
            ir::lvalueAssign(n("t"), n("p")),
            ir::voidReturn(),
    }, exprTemps(ir.strings, { "t", "p" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t := 1"));
    EXPECT_THAT(toString(ir), HasSubstr("*p := t"));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedDereference) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::dereference(n("p"), n("t")),
            ir::ret(n("x")),
    }, exprTemps(ir.strings, { "p", "t", "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedAddressOf) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("a"), n("p")),
            ir::ret(n("x")),
    }, exprTemps(ir.strings, { "a", "p", "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedIndexAddress) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::indexAddress(n("a"), n("i"), 4, n("q")),
            ir::ret(n("x")),
    }, exprTemps(ir.strings, { "a", "i", "q", "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_dropsUnusedFieldAddress) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::fieldAddress(n("p"), 4, n("q")),
            ir::ret(n("x")),
    }, exprTemps(ir.strings, { "p", "q", "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_keepsUsedDereference) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::dereference(n("p"), n("t")),
            ir::ret(n("t")),
    }, exprTemps(ir.strings, { "p", "t" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t := *p"));
}

TEST(IrPasses, eliminateDeadTemps_dropsOuterLoadKeepsStoreAddress) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::dereference(n("pp"), n("t0")),
            ir::dereference(n("t0"), n("t1")),
            ir::assignConstant(n("9"), n("t2")),
            ir::lvalueAssign(n("t2"), n("t0")),
            ir::voidReturn(),
    }, exprTemps(ir.strings, { "pp", "t0", "t1", "t2" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := *pp\n"
            "\tt2 := 9\n"
            "\t*t0 := t2\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, eliminateDeadTemps_keepsTempLiveOnlyOnBackEdge) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t")),
            ir::label(n("L")),
            ir::assign(n("t"), n("r")),
            ir::assignConstant(n("1"), n("t")),
            ir::zeroCompare(n("x")),
            ir::jump(n("L"), JumpCondition::IF_NOT_EQUAL),
            ir::ret(n("r")),
    }, exprTemps(ir.strings, { "t", "r", "x" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t := 0"));
    EXPECT_THAT(toString(ir), HasSubstr("t := 1"));
    EXPECT_THAT(toString(ir), HasSubstr("r := t"));
}

TEST(IrPasses, eliminateDeadTemps_dropsDeadTempInLoop) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("i")),
            ir::label(n("L")),
            ir::assignConstant(n("1"), n("t")),
            ir::inc(n("i")),
            ir::jump(n("L")),
    }, exprTemps(ir.strings, { "t", "i" })));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), Not(HasSubstr("t := 1")));
    EXPECT_THAT(toString(ir), HasSubstr("INC i"));
}

TEST(IrPasses, eliminateDeadTemps_keepsCall) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::call(n("g")),
            ir::voidReturn(),
    }));

    eliminateDeadTemps(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("CALL g"));
}

TEST(IrPasses, applyCfgPasses_doesNotDropDeadTemps) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::ret(n("t2")),
    }, exprTemps(ir.strings, { "t1", "t2" })));

    ir = applyCfgPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t1 := 1"));
}

TEST(IrPasses, runIrPasses_atO0DoesNotDropDeadTemps) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::ret(n("t2")),
    }, exprTemps(ir.strings, { "t1", "t2" })));

    ir = runIrPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), HasSubstr("t1 := 1"));
}

TEST(IrPasses, runIrPasses_atO1FoldsThenDropsDeadTemps) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::add(n("t1"), n("t2"), n("t3")),
            ir::ret(n("t3")),
    }, exprTemps(ir.strings, { "t1", "t2", "t3" })));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt3 := 3\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
    EXPECT_EQ(ir.procedures.front().frame.locals.size(), 1u);
}

GlobalVariable globalInt(std::string name) {
    GlobalVariable global;
    global.name = std::move(name);
    global.sizeInBytes = 4;
    global.classification = type::sysv::integerScalar(4);
    return global;
}

TEST(IrPasses, coalesceCopies_computesIntoTheCopyDestination) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::mul(n("a"), n("a"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::ret(n("x")),
    }, std::move(frame)));

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tx := a * a\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, coalesceCopies_updatesAGlobalInPlace) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("g"), n("t1")),
            ir::inc(n("t1")),
            ir::assign(n("t1"), n("g")),
            ir::voidReturn(),
    }, exprTemps(ir.strings, { "t1" })));
    ir.globals.push_back(globalInt("g"));

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tINC g\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, coalesceCopies_mergesACopiedLoadedValue) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t0", "t1" });
    frame.locals.push_back(integral(ir.strings, "p", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::dereference(n("p"), n("t0")),
            ir::assign(n("t0"), n("t1")),
            ir::inc(n("t1")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::voidReturn(),
    }, std::move(frame)));

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := *p\n"
            "\tINC t1\n"
            "\t*p := t1\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, coalesceCopies_keepsATempUsedAfterItsCopyIntoAGlobal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("5"), n("t1")),
            ir::assign(n("t1"), n("g")),
            ir::call(n("h")),
            ir::add(n("t1"), n("g"), n("t2")),
            ir::ret(n("t2")),
    }, exprTemps(ir.strings, { "t1", "t2" })));
    ir.globals.push_back(globalInt("g"));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_renamesATempUsedAfterItsCopyIntoALocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "i"));
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("i"), n("t1")),
            ir::inc(n("t1")),
            ir::assign(n("t1"), n("i")),
            ir::add(n("t1"), n("n"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tINC i\n"
            "\tt2 := i + n\n"
            "\tRETURN t2\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, coalesceCopies_renamesThroughATempDestination) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    for (const char* name : { "a", "b", "x", "y" }) {
        frame.locals.push_back(integral(ir.strings, name));
    }
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("a"), n("t1")),
            ir::assign(n("t1"), n("t2")),
            ir::assign(n("t2"), n("x")),
            ir::add(n("t1"), n("b"), n("y")),
            ir::ret(n("y")),
    }, std::move(frame)));

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tx := a + a\n"
            "\ty := x + b\n"
            "\tRETURN y\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, coalesceCopies_keepsASelfCopy) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1" });
    frame.locals.push_back(integral(ir.strings, "a"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("a"), n("t1")),
            ir::assign(n("t1"), n("t1")),
            ir::ret(n("t1")),
    }, std::move(frame)));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsALiveTempWhenItsLocalIsWrittenBeforeTheLastUse) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1" });
    frame.locals.push_back(integral(ir.strings, "i"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("i"), n("t1")),
            ir::inc(n("t1")),
            ir::assign(n("t1"), n("i")),
            ir::assignConstant(n("5"), n("i")),
            ir::ret(n("t1")),
    }, std::move(frame)));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsALiveTempThatIsRedefinedAfterItsCopy) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1" });
    frame.locals.push_back(integral(ir.strings, "i"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("i"), n("t1")),
            ir::inc(n("t1")),
            ir::assign(n("t1"), n("i")),
            ir::inc(n("t1")),
            ir::ret(n("t1")),
    }, std::move(frame)));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsALiveTempAcrossALabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1" });
    frame.locals.push_back(integral(ir.strings, "i"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("i"), n("t1")),
            ir::inc(n("t1")),
            ir::assign(n("t1"), n("i")),
            ir::label(n("L")),
            ir::ret(n("t1")),
    }, std::move(frame)));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsWhenTheDestinationIsReadInBetween) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("a"), n("t1")),
            ir::add(n("x"), n("a"), n("t2")),
            ir::assign(n("t1"), n("x")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsAGlobalAcrossACallOrAStoreThroughAPointer) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("g"), n("t1")),
            ir::inc(n("t1")),
            ir::call(n("h")),
            ir::assign(n("t1"), n("g")),
            ir::voidReturn(),
    }, exprTemps(ir.strings, { "t1" })));
    ProcedureFrame frame = exprTemps(ir.strings, { "t2" });
    frame.locals.push_back(integral(ir.strings, "q", 8));
    frame.locals.push_back(integral(ir.strings, "a"));
    ir.procedures.push_back(makeProc(ir.strings, "k", {
            ir::assign(n("g"), n("t2")),
            ir::inc(n("t2")),
            ir::lvalueAssign(n("a"), n("q")),
            ir::assign(n("t2"), n("g")),
            ir::voidReturn(),
    }, std::move(frame)));
    ir.globals.push_back(globalInt("g"));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsAGlobalAcrossALoad) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "q", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("g"), n("t1")),
            ir::inc(n("t1")),
            ir::dereference(n("q"), n("t2")),
            ir::assign(n("t1"), n("g")),
            ir::ret(n("t2")),
    }, std::move(frame)));
    ir.globals.push_back(globalInt("g"));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsConversionsAndVolatileDestinations) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "c", 1));
    frame.locals.push_back(integral(ir.strings, "v"));
    frame.locals.back().markVolatile();
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("a"), n("t1")),
            ir::assign(n("t1"), n("c")),
            ir::add(n("a"), n("a"), n("t2")),
            ir::assign(n("t2"), n("v")),
            ir::voidReturn(),
    }, std::move(frame)));
    const std::string before = toString(ir);

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(before));
}

TEST(IrPasses, coalesceCopies_keepsACallResultBoundForAGlobal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::call(n("h")),
            ir::retrieve(n("t1")),
            ir::assign(n("t1"), n("g")),
            ir::call(n("h")),
            ir::retrieve(n("t2")),
            ir::assign(n("t2"), n("x")),
            ir::ret(n("x")),
    }, std::move(frame)));
    ir.globals.push_back(globalInt("g"));

    coalesceCopies(ir);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tCALL h\n"
            "\tRETRIEVE t1\n"
            "\tg := t1\n"
            "\tCALL h\n"
            "\tRETRIEVE x\n"
            "\tRETURN x\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, copyPropagate_rewritesTempCopyIntoAdd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt2 := t1\n"
            "\tt3 := t1 + x\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, copyPropagate_keepsCopyIntoNamedLocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t3", "t4", "t5", "t6" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("a")),
            ir::add(n("a"), n("x"), n("t3")),
            ir::assign(n("t4"), n("t5")),
            ir::add(n("t5"), n("x"), n("t6")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t3 := a + x"));
    EXPECT_THAT(toString(ir), HasSubstr("t6 := t4 + x"));
}

TEST(IrPasses, copyPropagate_rewritesCopyOfANamedLocalUntilItChanges) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("a"), n("t1")),
            ir::add(n("t1"), n("x"), n("t2")),
            ir::add(n("a"), n("x"), n("a")),
            ir::add(n("t1"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := a + x"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := t1 + x"));
}

TEST(IrPasses, copyPropagate_keepsCopyOfAVolatileLocal) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.back().markVolatile();
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("a"), n("t1")),
            ir::add(n("t1"), n("x"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := t1 + x"));
}

TEST(IrPasses, copyPropagate_skipsSignednessChangingAssign) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    type::sysv::Classification signExt;
    signExt.gprExtend = type::sysv::GprExtend::Sign;
    type::sysv::Classification zeroExt;
    zeroExt.gprExtend = type::sysv::GprExtend::Zero;
    ProcedureFrame frame;
    frame.locals.push_back(codegen::Value { n("t1"), 0, codegen::Type::INTEGRAL, 1, signExt });
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(codegen::Value { n("t2"), 0, codegen::Type::INTEGRAL, 1, zeroExt });
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(integral(ir.strings, "t3"));
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(codegen::Value { n("u1"), 0, codegen::Type::INTEGRAL, 1, signExt });
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(codegen::Value { n("u2"), 0, codegen::Type::INTEGRAL, 1, signExt });
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(integral(ir.strings, "u3"));
    frame.locals.back().markExpressionTemp();
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::assign(n("u1"), n("u2")),
            ir::add(n("u2"), n("x"), n("u3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t2 + x"));
    EXPECT_THAT(toString(ir), HasSubstr("u3 := u1 + x"));
}

TEST(IrPasses, copyPropagate_skipsAddressTakenSrc) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5", "t6", "p" }, 8);
    frame.locals.push_back(integral(ir.strings, "x", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("t1"), n("p")),
            ir::assign(n("t1"), n("t2")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::assign(n("t4"), n("t5")),
            ir::add(n("t5"), n("x"), n("t6")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t2 + x"));
    EXPECT_THAT(toString(ir), HasSubstr("t6 := t4 + x"));
}

TEST(IrPasses, copyPropagate_doesNotRewriteAddressOf) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5", "p" }, 8);
    frame.locals.push_back(integral(ir.strings, "x", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::addressOf(n("t2"), n("p")),
            ir::assign(n("t4"), n("t5")),
            ir::add(n("t5"), n("x"), n("t3")),
            ir::ret(n("p")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("p := &t2"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := t4 + x"));
}

TEST(IrPasses, copyPropagate_clearsAtCall) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::argument(n("t2")),
            ir::call(n("g")),
            ir::retrieve(n("t3")),
            ir::add(n("t2"), n("x"), n("t4")),
            ir::ret(n("t4")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("PARAM t1"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := t2 + x"));
}

TEST(IrPasses, copyPropagate_keepsAcrossSinglePredFallthroughLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::label(n("L")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t1 + x"));
}

TEST(IrPasses, copyPropagate_clearsAtJoinLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::argument(n("t2")),
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::assign(n("t4"), n("t2")),
            ir::label(n("L")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("PARAM t1"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := t2 + x"));
}

TEST(IrPasses, copyPropagate_clearsAtJumpOnlySinglePredLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::argument(n("t2")),
            ir::jump(n("L")),
            ir::label(n("L")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    copyPropagate(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("PARAM t1"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := t2 + x"));
}

TEST(IrPasses, forwardLocalLoads_reusesStoreThroughPointer) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "p", "t1", "t2" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("x"), n("p")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::dereference(n("p"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    forwardLocalLoads(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := t1"));
}

TEST(IrPasses, forwardLocalLoads_dropsStoreWhenStoredValueIsRedefined) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "p", "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("x"), n("p")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::assign(n("t3"), n("t1")),
            ir::dereference(n("p"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    forwardLocalLoads(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := *p"));
}

TEST(IrPasses, forwardLocalLoads_replacesStoreWhenObjectIsAssigned) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "p", "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("x"), n("p")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::assign(n("t3"), n("x")),
            ir::dereference(n("p"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    forwardLocalLoads(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := t3"));
}

TEST(IrPasses, forwardLocalLoads_stopsAtAStoreThroughAnUnknownPointer) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "p", "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "q", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("x"), n("p")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::lvalueAssign(n("t3"), n("q")),
            ir::dereference(n("p"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    forwardLocalLoads(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := *p"));
}

TEST(IrPasses, forwardLocalLoads_stopsAtACallOnlyForEscapedObjects) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "p", "q", "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("x"), n("p")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::addressOf(n("y"), n("q")),
            ir::lvalueAssign(n("t3"), n("q")),
            ir::argument(n("q")),
            ir::call(n("h")),
            ir::dereference(n("p"), n("t2")),
            ir::dereference(n("q"), n("t4")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    forwardLocalLoads(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := t1"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := *q"));
}

TEST(IrPasses, forwardLocalLoads_stopsAtVaArg) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "p", "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "ap", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::addressOf(n("x"), n("p")),
            ir::lvalueAssign(n("t1"), n("p")),
            ir::vaArg(n("ap"), n("t3")),
            ir::dereference(n("p"), n("t2")),
            ir::ret(n("t2")),
    }, std::move(frame)));

    forwardLocalLoads(ir.procedures.front());

    EXPECT_THAT(toString(ir), HasSubstr("t2 := *p"));
}

TEST(IrPasses, applyCfgPasses_doesNotCopyPropagate) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = applyCfgPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t2 + x"));
}

TEST(IrPasses, runIrPasses_atO0DoesNotCopyPropagate) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := t2 + x"));
}

TEST(IrPasses, runIrPasses_atO1CopyPropagatesThenDropsDeadCopy) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assign(n("t1"), n("t2")),
            ir::add(n("t2"), n("x"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt3 := t1 + x\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_zeroCompareKnownZeroBecomesGoto) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t0")),
            ir::zeroCompare(n("t0")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t0", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 0\n"
            "\tGOTO end\n"
            "\tINC x\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_zeroCompareKnownNonzeroDropsJump) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t0")),
            ir::zeroCompare(n("t0")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t0", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 1\n"
            "\tINC x\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_valueCompareSignedBelowTaken) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::valueCompare(n("t1"), n("t2"), true),
            ir::jump(n("end"), JumpCondition::IF_BELOW, true),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t1", "t2", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 1\n"
            "\tt2 := 2\n"
            "\tGOTO end\n"
            "\tINC x\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_valueCompareUnsignedDoesNotUseSignedOrder) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0xffffffff"), n("t1")),
            ir::assignConstant(n("0"), n("t2")),
            ir::valueCompare(n("t1"), n("t2"), false),
            ir::jump(n("end"), JumpCondition::IF_BELOW, false),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t1", "t2", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 0xffffffff\n"
            "\tt2 := 0\n"
            "\tINC x\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_skipsUnknownZeroCompare) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::zeroCompare(n("x")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("y")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "x", "y" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tCMP x, 0\n"
            "\tJE end\n"
            "\tINC y\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_skipsCompareWhenNotAdjacentToJump) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t0")),
            ir::zeroCompare(n("t0")),
            ir::inc(n("x")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t0", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 0\n"
            "\tCMP t0, 0\n"
            "\tINC x\n"
            "\tJE end\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_keepsKnownAcrossSinglePredFallthroughLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t0")),
            ir::label(n("L")),
            ir::zeroCompare(n("t0")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t0", "x" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt0 := 0\n"
            "L:\n"
            "\tGOTO end\n"
            "\tINC x\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_clearsKnownAtJoinLabel) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t0")),
            ir::zeroCompare(n("x")),
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::assignConstant(n("1"), n("t0")),
            ir::label(n("L")),
            ir::zeroCompare(n("t0")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("y")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t0", "x", "y" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("L:\n\tCMP t0, 0\n\tJE end\n"));
}

TEST(IrPasses, runIrPasses_atO1FoldsIfZeroDropsDeadArm) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t0" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t0")),
            ir::zeroCompare(n("t0")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "end:\n"
            "\tRETURN\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_atO0KeepsIfZero) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("0"), n("t0")),
            ir::zeroCompare(n("t0")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, ints(ir.strings, { "t0", "x" })));

    ir = runIrPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), HasSubstr("CMP t0, 0"));
    EXPECT_THAT(toString(ir), HasSubstr("JE end"));
    EXPECT_THAT(toString(ir), HasSubstr("INC x"));
}

TEST(IrPasses, runIrPasses_atO1FoldsConstRelIf) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "r" });
    frame.locals.push_back(integral(ir.strings, "x"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("t1")),
            ir::assignConstant(n("2"), n("t2")),
            ir::valueCompare(n("t1"), n("t2"), true),
            ir::jump(n("truthy"), JumpCondition::IF_BELOW, true),
            ir::assignConstant(n("0"), n("r")),
            ir::jump(n("join")),
            ir::label(n("truthy")),
            ir::assignConstant(n("1"), n("r")),
            ir::label(n("join")),
            ir::zeroCompare(n("r")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::inc(n("x")),
            ir::label(n("end")),
            ir::voidReturn(),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("INC x"));
    EXPECT_THAT(toString(ir), Not(HasSubstr("CMP")));
    EXPECT_THAT(toString(ir), Not(HasSubstr("JE")));
    EXPECT_THAT(toString(ir), Not(HasSubstr("JB")));
}

IntermediateRepresentation repeatedMul(const char* left, const char* right) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n(left), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::assignConstant(n(right), n("t3")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::ret(n("t5")),
    }, std::move(frame)));
    return ir;
}

TEST(IrPasses, runIrPasses_atO0DoesNotReuseAssignConstant) {
    IntermediateRepresentation ir = repeatedMul("2", "2");

    ir = runIrPasses(std::move(ir), 0);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := n * t3"));
}

TEST(IrPasses, runIrPasses_reusesAssignConstantBeforeValueNumber) {
    IntermediateRepresentation ir = repeatedMul("2", "2");

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 2\n"
            "\tt2 := n * t1\n"
            "\tt5 := t2 + t2\n"
            "\tRETURN t5\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_reusesHexAndDecimalConstant) {
    IntermediateRepresentation ir = repeatedMul("2", "0x2");

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 2\n"
            "\tt2 := n * t1\n"
            "\tt5 := t2 + t2\n"
            "\tRETURN t5\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsDistinctAssignConstants) {
    IntermediateRepresentation ir = repeatedMul("2", "3");

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 2\n"
            "\tt2 := n * t1\n"
            "\tt3 := 3\n"
            "\tt4 := n * t3\n"
            "\tt5 := t2 + t4\n"
            "\tRETURN t5\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_reusesConstantAcrossCallButNotTheMul) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::call(n("g")),
            ir::assignConstant(n("2"), n("t3")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::ret(n("t5")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := 2\n"
            "\tt2 := n * t1\n"
            "\tCALL g\n"
            "\tt4 := n * t1\n"
            "\tt5 := t2 + t4\n"
            "\tRETURN t5\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_doesNotReuseReassignedConstant) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5", "t6", "t7" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::assignConstant(n("3"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t6")),
            ir::assignConstant(n("2"), n("t3")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::add(n("t5"), n("t6"), n("t7")),
            ir::ret(n("t7")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t1 := 3"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := n * t3"));
}

TEST(IrPasses, runIrPasses_doesNotReuseConstantAtJoin) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5", "k" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::assignConstant(n("3"), n("k")),
            ir::label(n("L")),
            ir::assignConstant(n("2"), n("t3")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::ret(n("t5")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := n * t3"));
}

TEST(IrPasses, runIrPasses_doesNotReuseAddressTakenConstant) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4", "t5", "p" }, 8);
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::assignConstant(n("2"), n("t3")),
            ir::addressOf(n("t3"), n("p")),
            ir::argument(n("p")),
            ir::call(n("g")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::ret(n("t5")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t3 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := n * t3"));
}

TEST(IrPasses, runIrPasses_doesNotReuseDifferentExtension) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    type::sysv::Classification sign = type::sysv::integerScalar(4);
    sign.gprExtend = type::sysv::GprExtend::Sign;
    const type::sysv::Classification zero = type::sysv::integerScalar(4);
    auto temp = [&](const char* name, type::sysv::Classification cls) {
        codegen::Value value { n(name), 0, Type::INTEGRAL, 4, cls };
        value.markExpressionTemp();
        return value;
    };
    ProcedureFrame frame;
    frame.locals.push_back(temp("t1", sign));
    frame.locals.push_back(temp("t2", sign));
    frame.locals.push_back(temp("t3", zero));
    frame.locals.push_back(temp("t4", zero));
    frame.locals.push_back(temp("t5", sign));
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::assignConstant(n("2"), n("t3")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::ret(n("t5")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t1 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := n * t3"));
}

TEST(IrPasses, runIrPasses_doesNotReuseDifferentWidth) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame;
    auto temp = [&](const char* name, int bytes) {
        codegen::Value value { n(name), 0, Type::INTEGRAL, bytes };
        value.markExpressionTemp();
        return value;
    };
    frame.locals.push_back(temp("t1", 1));
    frame.locals.push_back(temp("t2", 1));
    frame.locals.push_back(temp("t3", 4));
    frame.locals.push_back(temp("t4", 4));
    frame.locals.push_back(temp("t5", 4));
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("t1")),
            ir::mul(n("n"), n("t1"), n("t2")),
            ir::assignConstant(n("2"), n("t3")),
            ir::mul(n("n"), n("t3"), n("t4")),
            ir::add(n("t2"), n("t4"), n("t5")),
            ir::ret(n("t5")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("t1 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t2 := n * t1"));
    EXPECT_THAT(toString(ir), HasSubstr("t3 := 2"));
    EXPECT_THAT(toString(ir), HasSubstr("t4 := n * t3"));
}

TEST(IrPasses, runIrPasses_stillCombinesRepeatedConstantAdd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::add(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("4"), n("c2")),
            ir::add(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 8\n"
            "\tb := n + c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesOppositeAddSub) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::add(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::sub(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 1\n"
            "\tb := n + c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesOppositeSubAdd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::sub(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::add(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 1\n"
            "\tb := n - c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, foldConstants_combinesAGlobalChain) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::add(n("g"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::sub(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, exprTemps(ir.strings, { "c1", "a", "c2", "b" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("b := g + c2"));
}

TEST(IrPasses, foldConstants_keepsAGlobalChainAcrossACall) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::add(n("g"), n("c1"), n("a")),
            ir::call(n("h")),
            ir::assignConstant(n("3"), n("c2")),
            ir::sub(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, exprTemps(ir.strings, { "c1", "a", "c2", "b" })));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("b := a - c2"));
}

TEST(IrPasses, foldConstants_keepsAGlobalChainAcrossAStoreThroughAPointer) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b", "t" });
    frame.locals.push_back(integral(ir.strings, "q", 8));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::add(n("g"), n("c1"), n("a")),
            ir::lvalueAssign(n("t"), n("q")),
            ir::assignConstant(n("3"), n("c2")),
            ir::sub(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    foldConstants(ir.procedures.front(), ir.strings);

    EXPECT_THAT(toString(ir), HasSubstr("b := a - c2"));
}

TEST(IrPasses, runIrPasses_combinesOuterAddOfInnerSub) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::sub(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::add(n("c2"), n("a"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 1\n"
            "\tb := n - c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_cancelsOppositeAddSub) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::add(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("4"), n("c2")),
            ir::sub(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN n\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_cancelsSharedOppositeConstant) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c", "a", "b", "d" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c")),
            ir::add(n("n"), n("c"), n("a")),
            ir::sub(n("a"), n("c"), n("b")),
            ir::add(n("b"), n("c"), n("d")),
            ir::ret(n("d")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc := 4\n"
            "\td := n + c\n"
            "\tRETURN d\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesConstantAnds) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("6"), n("c1")),
            ir::andOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::andOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 2\n"
            "\tb := n AND c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesLeftConstantAnd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("3"), n("c1")),
            ir::andOp(n("c1"), n("n"), n("a")),
            ir::assignConstant(n("6"), n("c2")),
            ir::andOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 2\n"
            "\tb := n AND c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesChainedAnds) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b", "c3", "d" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("7"), n("c1")),
            ir::andOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::andOp(n("a"), n("c2"), n("b")),
            ir::assignConstant(n("1"), n("c3")),
            ir::andOp(n("b"), n("c3"), n("d")),
            ir::ret(n("d")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc3 := 1\n"
            "\td := n AND c3\n"
            "\tRETURN d\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesConstantOrs) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("c1")),
            ir::orOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("2"), n("c2")),
            ir::orOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 3\n"
            "\tb := n OR c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_orFillsAllBits) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("c1")),
            ir::orOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("-2"), n("c2")),
            ir::orOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tb := 0xffffffff\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesConstantXors) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("c1")),
            ir::xorOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("2"), n("c2")),
            ir::xorOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 3\n"
            "\tb := n XOR c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_cancelsXor) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::xorOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("4"), n("c2")),
            ir::xorOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN n\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_cancelsSharedXor) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c", "a", "b", "d" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c")),
            ir::xorOp(n("n"), n("c"), n("a")),
            ir::xorOp(n("a"), n("c"), n("b")),
            ir::xorOp(n("b"), n("c"), n("d")),
            ir::ret(n("d")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc := 4\n"
            "\td := n XOR c\n"
            "\tRETURN d\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_andMaskZeroKeepsOtherConstant) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c", "m", "a", "b", "d" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("1"), n("c")),
            ir::assignConstant(n("2"), n("m")),
            ir::andOp(n("n"), n("c"), n("a")),
            ir::andOp(n("a"), n("m"), n("b")),
            ir::add(n("b"), n("m"), n("d")),
            ir::ret(n("d")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\td := 2\n"
            "\tRETURN d\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_andAllOnesFoldsToOperand) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("-1"), n("c1")),
            ir::andOp(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("-1"), n("c2")),
            ir::andOp(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tRETURN n\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesConstantShifts) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::shl(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("3"), n("c2")),
            ir::shl(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 7\n"
            "\tb := n << c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_combinesArithmeticRightShifts) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::shr(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("1"), n("c2")),
            ir::shr(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc2 := 5\n"
            "\tb := n >> c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsShiftPastWidth) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("20"), n("c1")),
            ir::shl(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("20"), n("c2")),
            ir::shl(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc1 := 20\n"
            "\ta := n << c1\n"
            "\tb := a << c1\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsNegativeShiftDistance) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::shl(n("n"), n("c1"), n("a")),
            ir::assignConstant(n("-1"), n("c2")),
            ir::shl(n("a"), n("c2"), n("b")),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc1 := 4\n"
            "\ta := n << c1\n"
            "\tc2 := -1\n"
            "\tb := a << c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsMixedRightShift) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "a", "c2", "b" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("4"), n("c1")),
            ir::shr(n("n"), n("c1"), n("a"), true),
            ir::assignConstant(n("1"), n("c2")),
            ir::shr(n("a"), n("c2"), n("b"), false),
            ir::ret(n("b")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc1 := 4\n"
            "\ta := n >> c1\n"
            "\tc2 := 1\n"
            "\tb := a >> c2\n"
            "\tRETURN b\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsShiftOfSelf) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "c1", "c2" });
    frame.locals.push_back(integral(ir.strings, "n"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::assignConstant(n("2"), n("c1")),
            ir::shl(n("n"), n("c1"), n("n")),
            ir::assignConstant(n("2"), n("c2")),
            ir::shl(n("n"), n("c2"), n("n")),
            ir::ret(n("n")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tc1 := 2\n"
            "\tn := n << c1\n"
            "\tn := n << c1\n"
            "\tRETURN n\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_reusesPureAddAcrossTwoPredJoin) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::label(n("L")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("x"), n("y"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tt1 := a + b\n"
            "\tx := t1\n"
            "\tJE L\n"
            "L:\n"
            "\ty := t1\n"
            "\tt3 := x + y\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsAddWhenJoinEdgeDefsOperand) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "k"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::assign(n("k"), n("a")),
            ir::label(n("L")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("x"), n("y"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("\ta := k\n"));
    EXPECT_THAT(toString(ir), HasSubstr("\ty := a + b\n"));
}

TEST(IrPasses, runIrPasses_keepsAddWhenJoinEdgeMissesAdd) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "k"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::assignConstant(n("1"), n("k")),
            ir::jump(n("join")),
            ir::label(n("L")),
            ir::assignConstant(n("2"), n("k")),
            ir::label(n("join")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("y"), n("k"), n("t3")),
            ir::add(n("x"), n("t3"), n("t4")),
            ir::ret(n("t4")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("\tx := a + b\n"));
    EXPECT_THAT(toString(ir), HasSubstr("\ty := a + b\n"));
}

TEST(IrPasses, runIrPasses_keepsAddWhenJoinEdgeCalls) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::call(n("g")),
            ir::label(n("L")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("x"), n("y"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("\tCALL g\n"));
    EXPECT_THAT(toString(ir), HasSubstr("\ty := a + b\n"));
}

TEST(IrPasses, runIrPasses_keepsAddWhenJoinEdgesDisagree) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("L"), JumpCondition::IF_EQUAL),
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("join")),
            ir::label(n("L")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("x")),
            ir::label(n("join")),
            ir::add(n("a"), n("b"), n("t3")),
            ir::assign(n("t3"), n("y")),
            ir::add(n("x"), n("y"), n("t4")),
            ir::ret(n("t4")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("\tJE L\n\tx := a + b\n"));
    EXPECT_THAT(toString(ir), HasSubstr("L:\n\tx := a + b\n"));
    EXPECT_THAT(toString(ir), HasSubstr("join:\n\ty := a + b\n"));
}

TEST(IrPasses, runIrPasses_keepsAddAtThreePredJoin) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "k"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("A"), JumpCondition::IF_EQUAL),
            ir::jump(n("B"), JumpCondition::IF_EQUAL),
            ir::assignConstant(n("1"), n("k")),
            ir::jump(n("join")),
            ir::label(n("A")),
            ir::assignConstant(n("2"), n("k")),
            ir::jump(n("join")),
            ir::label(n("B")),
            ir::assignConstant(n("3"), n("k")),
            ir::label(n("join")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("y"), n("k"), n("t3")),
            ir::add(n("x"), n("t3"), n("t4")),
            ir::ret(n("t4")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("\ty := a + b\n"));
}

TEST(IrPasses, runIrPasses_keepsAddAcrossBackedge) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::label(n("L")),
            ir::jump(n("end"), JumpCondition::IF_EQUAL),
            ir::jump(n("L")),
            ir::label(n("end")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("x"), n("y"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), HasSubstr("\ty := a + b\n"));
}

TEST(IrPasses, runIrPasses_reusesAddAcrossJumpOnlyJoin) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("other"), JumpCondition::IF_EQUAL),
            ir::jump(n("right"), JumpCondition::IF_EQUAL),
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("join")),
            ir::label(n("right")),
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("join")),
            ir::label(n("other")),
            ir::ret(n("a")),
            ir::label(n("join")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("y")),
            ir::add(n("x"), n("y"), n("t3")),
            ir::ret(n("t3")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tJE other\n"
            "\tJE right\n"
            "\tt1 := a + b\n"
            "\tx := t1\n"
            "\tGOTO join\n"
            "right:\n"
            "\tt1 := a + b\n"
            "\tx := t1\n"
            "\tGOTO join\n"
            "other:\n"
            "\tRETURN a\n"
            "join:\n"
            "\ty := t1\n"
            "\tt3 := x + y\n"
            "\tRETURN t3\n"
            "ENDPROC f\n"));
}

TEST(IrPasses, runIrPasses_keepsAddWhenJumpOnlyEdgesDisagree) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = exprTemps(ir.strings, { "t1", "t2", "t3", "t4" });
    frame.locals.push_back(integral(ir.strings, "a"));
    frame.locals.push_back(integral(ir.strings, "b"));
    frame.locals.push_back(integral(ir.strings, "x"));
    frame.locals.push_back(integral(ir.strings, "y"));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::jump(n("other"), JumpCondition::IF_EQUAL),
            ir::jump(n("right"), JumpCondition::IF_EQUAL),
            ir::add(n("a"), n("b"), n("t1")),
            ir::assign(n("t1"), n("x")),
            ir::jump(n("join")),
            ir::label(n("right")),
            ir::add(n("a"), n("b"), n("t2")),
            ir::assign(n("t2"), n("x")),
            ir::jump(n("join")),
            ir::label(n("other")),
            ir::ret(n("a")),
            ir::label(n("join")),
            ir::add(n("a"), n("b"), n("t3")),
            ir::assign(n("t3"), n("y")),
            ir::add(n("x"), n("y"), n("t4")),
            ir::ret(n("t4")),
    }, std::move(frame)));

    ir = runIrPasses(std::move(ir), 1);

    EXPECT_THAT(toString(ir), StrEq(
            "PROC f\n"
            "\tJE other\n"
            "\tJE right\n"
            "\tx := a + b\n"
            "\tGOTO join\n"
            "right:\n"
            "\tx := a + b\n"
            "\tGOTO join\n"
            "other:\n"
            "\tRETURN a\n"
            "join:\n"
            "\ty := a + b\n"
            "\tt4 := x + y\n"
            "\tRETURN t4\n"
            "ENDPROC f\n"));
}

TEST(IrOperands, binaryOperandsOfDifferentSizesAreInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::add(n("a"), n("w"), n("r")) }, ProcedureFrame {
            { integral(ir.strings, "a", 8), integral(ir.strings, "w", 16), integral(ir.strings, "r", 16) }, {} }));

    EXPECT_THAT([&] { runIrPasses(std::move(ir), 0); },
            ThrowsMessage<std::logic_error>(HasSubstr("after generation")));
}

TEST(IrOperands, compareOfDifferentSizesIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::valueCompare(n("w"), n("i")) }, ProcedureFrame {
            { integral(ir.strings, "w", 16), integral(ir.strings, "i") }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, integerAssignMustNotWidenPastAWord) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::assign(n("p"), n("w")) }, ProcedureFrame {
            { integral(ir.strings, "p", 8), integral(ir.strings, "w", 16) }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, addressResultMustBeEightBytes) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::addressOf(n("arr"), n("w")) }, ProcedureFrame {
            { integral(ir.strings, "arr"), integral(ir.strings, "w", 16) }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, unaryNotOfComplexIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::unaryNot(n("z"), n("r")) }, ProcedureFrame {
            { codegen::Value { n("z"), 0, Type::COMPLEX, 16 }, codegen::Value { n("r"), 0, Type::COMPLEX, 16 } },
            {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, assignFromAggregateToNarrowerValueIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::assign(n("arr"), n("b")) }, ProcedureFrame {
            { integral(ir.strings, "arr", 64), integral(ir.strings, "b", 1) }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, int128MultiplyIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::mul(n("a"), n("b"), n("r")) },
            ints(ir.strings, { "a", "b", "r" }, 16)));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, int128IncrementIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::inc(n("w")) }, ints(ir.strings, { "w" }, 16)));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, zeroCompareWiderThanTwoWordsIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::zeroCompare(n("arr")) },
            ints(ir.strings, { "arr" }, 32)));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, widenGrowsAWordToAtMostTwoWords) {
    const auto widen = [](int from, int to) {
        IntermediateRepresentation ir;
        IrN n { ir.strings };
        ir.procedures.push_back(makeProc(ir.strings, "f", { ir::widen(n("a"), n("r"), true) }, ProcedureFrame {
                { integral(ir.strings, "a", from), integral(ir.strings, "r", to) }, {} }));
        runIrPasses(std::move(ir), 0);
    };

    EXPECT_THROW(widen(16, 16), std::logic_error);
    EXPECT_THROW(widen(8, 32), std::logic_error);
    EXPECT_THROW(widen(8, 4), std::logic_error);
    EXPECT_NO_THROW(widen(4, 16));
}

TEST(IrOperands, ctzOfInt128IsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::ctz(n("w"), n("r"), 16) }, ProcedureFrame {
            { integral(ir.strings, "w", 16), integral(ir.strings, "r") }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, bswapOfInt128IsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::bswap(n("w"), n("r"), 16) },
            ints(ir.strings, { "w", "r" }, 16)));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, copyPartOutsideItsSourceIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::copyPart(n("z"), n("im"), 12) }, ProcedureFrame {
            { codegen::Value { n("z"), 0, Type::COMPLEX, 16 }, floating(ir.strings, "im") }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, loadThroughNarrowPointerIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::dereference(n("p"), n("v")) }, ProcedureFrame {
            { integral(ir.strings, "p"), integral(ir.strings, "v", 8) }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, storeThroughNarrowPointerIsInvalid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::lvalueAssign(n("v"), n("p")) }, ProcedureFrame {
            { integral(ir.strings, "p"), integral(ir.strings, "v", 8) }, {} }));

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, globalOperandsAreChecked) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ir.procedures.push_back(makeProc(ir.strings, "f", { ir::assign(n("p"), n("w")) }, ints(ir.strings, { "p" }, 8)));
    GlobalVariable w;
    w.name = "w";
    w.sizeInBytes = 16;
    ir.globals.push_back(w);

    EXPECT_THROW(runIrPasses(std::move(ir), 0), std::logic_error);
}

TEST(IrOperands, wellFormedOperandsAreValid) {
    IntermediateRepresentation ir;
    IrN n { ir.strings };
    ProcedureFrame frame = ints(ir.strings, { "a", "b", "c", "p" }, 8);
    frame.locals.push_back(integral(ir.strings, "i"));
    frame.locals.push_back(integral(ir.strings, "w", 16));
    frame.locals.push_back(integral(ir.strings, "w2", 16));
    frame.locals.push_back(integral(ir.strings, "arr", 64));
    frame.locals.push_back(integral(ir.strings, "arr2", 64));
    frame.locals.push_back(floating(ir.strings, "d"));
    frame.locals.push_back(floating(ir.strings, "ld", 16));
    ir.procedures.push_back(makeProc(ir.strings, "f", {
            ir::add(n("a"), n("b"), n("c")),
            ir::assign(n("w"), n("c")),
            ir::assign(n("i"), n("d")),
            ir::assign(n("d"), n("ld")),
            ir::assign(n("ld"), n("i")),
            ir::add(n("ld"), n("ld"), n("ld")),
            ir::shl(n("w"), n("i"), n("w2")),
            ir::widen(n("c"), n("w"), true),
            ir::indexAddress(n("arr"), n("w"), 4, n("p"), symbols::AddressBaseMode::LeaObject),
            ir::assign(n("arr"), n("arr2")),
            ir::valueCompare(n("w"), n("w2")),
            ir::unaryNot(n("c"), n("a")),
            ir::addressOf(n("arr"), n("p")),
            ir::assign(n("global"), n("c")),
            ir::shr(n("i"), n("c"), n("a")),
            ir::valueCompare(n("p"), n("i")),
            ir::assign(n("i"), n("c")),
            ir::mul(n("a"), n("b"), n("c")),
            ir::div(n("ld"), n("ld"), n("ld")),
            ir::inc(n("c")),
            ir::zeroCompare(n("w")),
            ir::zeroCompare(n("ld")),
            ir::ctz(n("c"), n("i"), 8),
            ir::bswap(n("i"), n("i"), 4),
            ir::copyPart(n("w"), n("c"), 8),
            ir::dereference(n("p"), n("w")),
            ir::lvalueAssign(n("w"), n("p")),
    }, std::move(frame)));
    GlobalVariable global;
    global.name = "global";
    global.sizeInBytes = 8;
    ir.globals.push_back(global);

    EXPECT_NO_THROW(runIrPasses(std::move(ir), 0));
}

} // namespace
