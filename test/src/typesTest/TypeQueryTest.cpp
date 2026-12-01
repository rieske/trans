#include "gtest/gtest.h"

#include "types/Type.h"
#include "types/TypeQuery.h"

#include <optional>

namespace {

TEST(TypeQuery, bareAndPointerToFunction) {
    type::Type fn = type::function(type::signedInteger(), {});
    type::Type pfn = type::pointer(fn);
    type::Type ppfn = type::pointer(pfn);

    EXPECT_TRUE(fn.isFunction());
    EXPECT_FALSE(pfn.isFunction());
    EXPECT_TRUE(type::isPointerToFunction(pfn));
    // pointer-to-pointer-to-function is not pointer-to-function (old bag model lied here).
    EXPECT_FALSE(type::isPointerToFunction(ppfn));
    EXPECT_TRUE(type::isPointerToFunction(ppfn.dereference()));
}

TEST(TypeQuery, incompleteObjectType) {
    EXPECT_TRUE(type::isIncompleteObjectType(type::voidType()));
    EXPECT_TRUE(type::isIncompleteObjectType(type::function(type::signedInteger(), {})));
    EXPECT_TRUE(type::isIncompleteObjectType(type::incompleteRecord()));
    EXPECT_TRUE(type::isIncompleteObjectType(type::incompleteArray(type::signedInteger())));
    EXPECT_FALSE(type::isIncompleteObjectType(type::array(type::signedInteger(), 0)));
    EXPECT_FALSE(type::isIncompleteObjectType(type::variableArray(type::signedInteger())));
    EXPECT_FALSE(type::isIncompleteObjectType(type::signedInteger()));
    EXPECT_FALSE(type::isIncompleteObjectType(type::pointer(type::voidType())));
}

TEST(TypeQuery, variableArrayHasRuntimeSizePointerDoesNot) {
    type::Type va = type::variableArray(type::signedInteger());
    type::Type nested = type::array(va, 2);
    type::Type pva = type::pointer(va);
    EXPECT_TRUE(type::hasRuntimeSize(va));
    EXPECT_TRUE(type::hasRuntimeSize(nested));
    EXPECT_FALSE(type::hasRuntimeSize(pva));
    EXPECT_FALSE(type::hasRuntimeSize(type::array(type::signedInteger(), 3)));
    EXPECT_EQ(type::sizeofObject(va, false), std::nullopt);
    EXPECT_EQ(type::sizeofObject(nested, false), std::nullopt);
    EXPECT_EQ(type::sizeofObject(pva, false), 8);
}

TEST(TypeQuery, recordWithVlaMemberStaysTentative) {
    type::Type rec = type::incompleteRecord();
    type::completeStructure(rec, { type::MemberSpec { "a", type::variableArray(type::signedInteger()) } });
    EXPECT_TRUE(type::isTentativeRecord(rec));
    EXPECT_TRUE(rec.isIncompleteRecord());
    EXPECT_FALSE(type::isTentativeRecord(type::incompleteRecord()));
    EXPECT_EQ(type::sizeofObject(rec, false), std::nullopt);
}

TEST(TypeQuery, recordWithFixedArrayMemberIsComplete) {
    type::Type rec = type::incompleteRecord();
    type::completeStructure(rec, {
            type::MemberSpec { "a", type::array(type::pointer(type::voidType()), 6) } });
    EXPECT_FALSE(type::isTentativeRecord(rec));
    EXPECT_TRUE(rec.isCompleteRecord());
    EXPECT_EQ(type::sizeofObject(rec, false), 48);
}

TEST(TypeQuery, unspecifiedVlaHasNoComputableRuntimeSize) {
    type::Type unspecified = type::variableArray(type::signedInteger());
    type::Type nested = type::array(unspecified, 2);
    type::Type pointerTo = type::pointer(unspecified);
    EXPECT_TRUE(type::hasUnspecifiedVlaSize(unspecified));
    EXPECT_TRUE(type::hasUnspecifiedVlaSize(nested));
    EXPECT_FALSE(type::hasUnspecifiedVlaSize(pointerTo));
    EXPECT_FALSE(type::hasComputableRuntimeSize(unspecified));
    EXPECT_FALSE(type::hasComputableRuntimeSize(type::array(type::signedInteger(), 3)));
    EXPECT_FALSE(type::hasUnspecifiedVlaSize(type::array(type::signedInteger(), 3)));
}

TEST(TypeQuery, sizeofObjectGnuFunctionAndVoidAreOne) {
    type::Type fn = type::function(type::signedInteger(), {});
    EXPECT_EQ(type::sizeofObject(fn, true), 1);
    EXPECT_EQ(type::sizeofObject(fn, false), std::nullopt);
    EXPECT_EQ(type::sizeofObject(type::signedInteger(), true), 4);
    EXPECT_EQ(type::sizeofObject(type::signedInteger(), false), 4);
    EXPECT_EQ(type::sizeofObject(type::voidType(), true), 1);
    EXPECT_EQ(type::sizeofObject(type::voidType(), false), std::nullopt);
    EXPECT_EQ(type::sizeofObject(type::pointer(fn), true), 8);
}

TEST(TypeQuery, productAssignScalarsAndPointers) {
    type::Type i = type::signedInteger();
    type::Type pi = type::pointer(i);
    EXPECT_TRUE(type::productAssignFrom(i, i));
    EXPECT_TRUE(type::productAssignFrom(pi, pi));
    EXPECT_TRUE(type::productAssignFrom(pi, i)); // null constant int → pointer
    EXPECT_TRUE(type::productAssignFrom(i, pi)); // product-loose scalar
}

TEST(TypeQuery, productAssignFunctionPointer) {
    type::Type fn = type::function(type::signedInteger(), {});
    type::Type pfn = type::pointer(fn);
    type::Type i = type::signedInteger();
    EXPECT_TRUE(type::productAssignFrom(pfn, fn));
    EXPECT_TRUE(type::productAssignFrom(pfn, pfn));
    EXPECT_TRUE(type::productAssignFrom(pfn, i)); // null
    EXPECT_FALSE(type::productAssignFrom(i, fn));
    EXPECT_FALSE(type::productAssignFrom(i, pfn));
    // Type-only gate: void* is not a null pointer constant (SA needs the expression).
    EXPECT_FALSE(type::productAssignFrom(pfn, type::pointer(type::voidType())));
    std::string msg = type::productAssignFailureMessage(i, fn);
    EXPECT_NE(msg.find("function"), std::string::npos);
}

TEST(TypeQuery, adjustedParameterTypeArrayAndFunction) {
    type::Type arr = type::array(type::signedInteger(), 4);
    type::Type adjustedArr = type::adjustedParameterType(arr);
    EXPECT_TRUE(adjustedArr.isPointer());
    EXPECT_TRUE(adjustedArr.dereference().equivalentTo(type::signedInteger()));

    type::Type fn = type::function(type::signedInteger(), { type::signedInteger() });
    type::Type adjustedFn = type::adjustedParameterType(fn);
    EXPECT_TRUE(type::isPointerToFunction(adjustedFn));
    EXPECT_TRUE(adjustedFn.dereference().equivalentTo(fn));

    type::Type i = type::signedInteger();
    EXPECT_TRUE(type::adjustedParameterType(i).equivalentTo(i));
}

TEST(TypeQuery, productAssignStructures) {
    auto s = type::structure({ { "x", type::signedInteger() } });
    auto t = type::structure({ { "y", type::signedInteger() } });
    EXPECT_TRUE(type::productAssignFrom(s, s));
    EXPECT_TRUE(type::productAssignFrom(s, t)); // product-loose structure-to-structure
    EXPECT_FALSE(type::productAssignFrom(s, type::signedInteger()));
    EXPECT_FALSE(type::productAssignFrom(type::signedInteger(), s));
}

TEST(TypeQuery, productRejectsArrayAndVoidAndIncomplete) {
    type::Type arr = type::array(type::signedInteger(), 3);
    type::Type i = type::signedInteger();
    type::Type pi = type::pointer(i);
    EXPECT_FALSE(type::productAssignFrom(arr, i));
    EXPECT_TRUE(type::productAssignFrom(pi, arr));
    EXPECT_TRUE(type::productAssignFrom(i, arr));
    EXPECT_FALSE(type::productAssignFrom(type::voidType(), i));
    EXPECT_TRUE(type::productAssignFrom(type::voidType(), type::voidType()));
    EXPECT_FALSE(type::productAssignFrom(type::incompleteRecord(), i));
}

TEST(TypeQuery, arraySubscriptInfoArrayAndPointer) {
    type::Type arr = type::array(type::signedInteger(), 4);
    auto info = type::arraySubscriptInfo(arr);
    EXPECT_TRUE(info.valid());
    EXPECT_TRUE(info.baseIsArray);
    EXPECT_TRUE(info.elementType.isPrimitive());
    // Array-base index steps by sizeof(element), not sizeof(the whole array).
    EXPECT_EQ(info.elementStride, 4);

    type::Type ptr = type::pointer(type::signedInteger());
    auto pinfo = type::arraySubscriptInfo(ptr);
    EXPECT_TRUE(pinfo.valid());
    EXPECT_FALSE(pinfo.baseIsArray);
    EXPECT_EQ(pinfo.elementStride, 4);
}

TEST(TypeQuery, arraySubscriptInfoDualTypeRow) {
    type::Type row = type::array(type::signedInteger(), 3);
    type::Type decayed = type::pointer(type::signedInteger());
    auto info = type::arraySubscriptInfo(row, decayed);
    EXPECT_TRUE(info.valid());
    EXPECT_FALSE(info.baseIsArray);
    EXPECT_TRUE(info.elementType.isPrimitive());
    EXPECT_EQ(info.elementStride, 4);
}

TEST(TypeQuery, arraySubscriptInfoInvalidBase) {
    auto info = type::arraySubscriptInfo(type::signedInteger());
    EXPECT_FALSE(info.valid());
    EXPECT_EQ(info.elementStride, 0);
}

TEST(TypeQuery, arraySubscriptInfoEmptyCompleteElementIsValid) {
    // Empty complete records have size 0; subscript base must still be valid.
    type::Type empty = type::structure({});
    type::Type arr = type::array(empty, 3);
    auto info = type::arraySubscriptInfo(arr);
    EXPECT_TRUE(info.valid());
    EXPECT_TRUE(info.baseIsArray);
    EXPECT_EQ(info.elementStride, 0);

    type::Type ptr = type::pointer(empty);
    auto pinfo = type::arraySubscriptInfo(ptr);
    EXPECT_TRUE(pinfo.valid());
    EXPECT_FALSE(pinfo.baseIsArray);
    EXPECT_EQ(pinfo.elementStride, 0);
}

TEST(TypeQuery, classifyPointerArithmeticForms) {
    type::Type i = type::signedInteger();
    type::Type pi = type::pointer(i);

    auto none = type::classifyPointerArithmetic(i, i, type::ArithmeticOp::Add);
    EXPECT_EQ(none.form, type::PointerArithmeticForm::None);

    auto ppi = type::classifyPointerArithmetic(pi, i, type::ArithmeticOp::Add);
    EXPECT_EQ(ppi.form, type::PointerArithmeticForm::PtrPlusInt);
    EXPECT_TRUE(ppi.resultType.isPointer());
    EXPECT_EQ(ppi.strideBytes, 4);

    auto ipp = type::classifyPointerArithmetic(i, pi, type::ArithmeticOp::Add);
    EXPECT_EQ(ipp.form, type::PointerArithmeticForm::IntPlusPtr);

    auto pmi = type::classifyPointerArithmetic(pi, i, type::ArithmeticOp::Sub);
    EXPECT_EQ(pmi.form, type::PointerArithmeticForm::PtrMinusInt);

    auto pmp = type::classifyPointerArithmetic(pi, pi, type::ArithmeticOp::Sub);
    EXPECT_EQ(pmp.form, type::PointerArithmeticForm::PtrMinusPtr);
    EXPECT_TRUE(pmp.resultType.isPrimitive());

    auto inv = type::classifyPointerArithmetic(pi, pi, type::ArithmeticOp::Add);
    EXPECT_EQ(inv.form, type::PointerArithmeticForm::Invalid);
}

TEST(TypeQuery, memberAccessResultDotAndArrow) {
    type::Type rec = type::structure({
            { "x", type::signedInteger() },
            { "items", type::pointer(type::signedCharacter()) },
    });
    auto dot = type::memberAccessResult(rec, false, "x");
    ASSERT_TRUE(dot.has_value());
    EXPECT_TRUE(dot->equivalentTo(type::signedInteger()));

    auto arrow = type::memberAccessResult(type::pointer(rec), true, "items");
    ASSERT_TRUE(arrow.has_value());
    EXPECT_TRUE(arrow->equivalentTo(type::pointer(type::signedCharacter())));

    auto arrayArrow = type::memberAccessResult(type::array(rec, 2), true, "x");
    ASSERT_TRUE(arrayArrow.has_value());
    EXPECT_TRUE(arrayArrow->equivalentTo(type::signedInteger()));

    EXPECT_FALSE(type::memberAccessResult(rec, false, "nope").has_value());
    EXPECT_FALSE(type::memberAccessResult(type::signedInteger(), true, "x").has_value());
    EXPECT_FALSE(type::memberAccessResult(type::array(rec, 2), false, "x").has_value());
}

TEST(TypeQuery, memberAccessResultCarriesTheRecordsQualifiers) {
    using type::Qualifier;
    const type::Type rec = type::structure({
            { "x", type::signedInteger() },
            { "cx", type::signedInteger({ Qualifier::CONST }) },
            { "items", type::array(type::signedInteger(), 2) },
            { "", type::structure({ { "a", type::signedInteger() } }).withQualifiers({ Qualifier::VOLATILE }) },
    });
    const type::Type volatileRec = rec.withQualifiers({ Qualifier::VOLATILE });
    const auto member = [](const type::Type& base, bool arrow, const std::string& name) {
        return type::memberAccessResult(base, arrow, name).value();
    };

    EXPECT_TRUE(member(volatileRec, false, "x").sameQualifiedType(type::signedInteger({ Qualifier::VOLATILE })));
    EXPECT_TRUE(member(volatileRec, false, "cx").sameQualifiedType(
            type::signedInteger({ Qualifier::CONST, Qualifier::VOLATILE })));
    EXPECT_TRUE(member(volatileRec, false, "items").sameQualifiedType(
            type::array(type::signedInteger({ Qualifier::VOLATILE }), 2)));
    EXPECT_TRUE(member(type::pointer(rec.withQualifiers({ Qualifier::CONST })), true, "x").sameQualifiedType(
            type::signedInteger({ Qualifier::CONST })));
    EXPECT_TRUE(member(rec, false, "x").sameQualifiedType(type::signedInteger()));
    EXPECT_TRUE(member(rec, false, "a").sameQualifiedType(type::signedInteger({ Qualifier::VOLATILE })));
}

TEST(TypeQuery, arithmeticExpressionResultForms) {
    type::Type i = type::signedInteger();
    type::Type c = type::signedCharacter();
    type::Type pi = type::pointer(i);
    type::Type arr = type::array(i, 4);

    auto ptrPlus = type::arithmeticExpressionResult(pi, i, type::ArithmeticOp::Add);
    ASSERT_TRUE(ptrPlus.has_value());
    EXPECT_TRUE(ptrPlus->equivalentTo(pi));

    auto arrPlus = type::arithmeticExpressionResult(arr, i, type::ArithmeticOp::Add);
    ASSERT_TRUE(arrPlus.has_value());
    EXPECT_TRUE(arrPlus->equivalentTo(pi));

    auto ptrDiff = type::arithmeticExpressionResult(pi, pi, type::ArithmeticOp::Sub);
    ASSERT_TRUE(ptrDiff.has_value());
    EXPECT_TRUE(ptrDiff->equivalentTo(type::signedLong()));

    auto uac = type::arithmeticExpressionResult(c, c, type::ArithmeticOp::Add);
    ASSERT_TRUE(uac.has_value());
    EXPECT_TRUE(uac->equivalentTo(i));

    auto mul = type::arithmeticExpressionResult(i, i, type::ArithmeticOp::Mul);
    ASSERT_TRUE(mul.has_value());
    EXPECT_TRUE(mul->equivalentTo(i));

    EXPECT_FALSE(type::arithmeticExpressionResult(pi, pi, type::ArithmeticOp::Add).has_value());
    EXPECT_FALSE(type::arithmeticExpressionResult(pi, i, type::ArithmeticOp::Mul).has_value());
}

TEST(TypeQuery, arraySubscriptInfoDualFallbackToValuePointer) {
    // Non-array/non-pointer expression type, pointer value type.
    type::Type expr = type::signedInteger();
    type::Type val = type::pointer(type::signedInteger());
    auto info = type::arraySubscriptInfo(expr, val);
    EXPECT_TRUE(info.valid());
    EXPECT_FALSE(info.baseIsArray);
    EXPECT_TRUE(info.elementType.isPrimitive());
}

TEST(TypeQuery, arraySubscriptInfoDualFallsThroughToExpr) {
    type::Type expr = type::pointer(type::signedInteger());
    type::Type val = type::signedInteger();
    auto info = type::arraySubscriptInfo(expr, val);
    EXPECT_TRUE(info.valid());
    EXPECT_FALSE(info.baseIsArray);
}

TEST(TypeQuery, isSubscriptBasePointerAndArray) {
    type::Type i = type::signedInteger();
    type::Type pi = type::pointer(i);
    type::Type arr = type::array(i, 3);
    EXPECT_TRUE(type::isSubscriptBase(pi, pi));
    EXPECT_TRUE(type::isSubscriptBase(arr, arr));
    EXPECT_TRUE(type::isSubscriptBase(arr, pi));
    EXPECT_TRUE(type::isSubscriptBase(i, pi));
    EXPECT_FALSE(type::isSubscriptBase(i, i));
}

TEST(TypeQuery, productAssignFailureMessageTypeMismatch) {
    std::string msg = type::productAssignFailureMessage(type::signedInteger(),
            type::structure({ { "x", type::signedInteger() } }));
    EXPECT_NE(msg.find("type mismatch"), std::string::npos);
}


TEST(TypeQuery, afterLvalueConversionDropsTopLevelConstAndDecaysArrayAndFunction) {
    using namespace type;
    auto c = signedInteger({ Qualifier::CONST });
    auto converted = afterLvalueConversion(c);
    EXPECT_FALSE(converted.isConst());
    EXPECT_TRUE(converted.equivalentTo(signedInteger()));

    auto a = array(signedInteger(), 4);
    auto decayed = afterLvalueConversion(a);
    EXPECT_TRUE(decayed.isPointer());
    EXPECT_TRUE(decayed.dereference().equivalentTo(signedInteger()));

    auto f = function(signedInteger());
    auto decayedFn = afterLvalueConversion(f);
    EXPECT_TRUE(decayedFn.isPointer());
    EXPECT_TRUE(decayedFn.dereference().isFunction());
}

TEST(TypeQuery, conditionalResultTypeDecaysArraysAndPointers) {
    using namespace type;
    auto a4 = array(signedInteger(), 4);
    auto a8 = array(signedInteger(), 8);
    auto r = conditionalResultType(a4, a8);
    ASSERT_TRUE(r.has_value());
    EXPECT_TRUE(r->isPointer());
    EXPECT_TRUE(r->dereference().equivalentTo(signedInteger()));

    auto pi = pointer(signedInteger());
    auto pv = pointer(voidType());
    auto rvoid = conditionalResultType(pi, pv);
    ASSERT_TRUE(rvoid.has_value());
    EXPECT_TRUE(rvoid->isPointer());
    EXPECT_TRUE(rvoid->dereference().isVoid());

    auto fn = function(signedInteger());
    auto rfn = conditionalResultType(fn, fn);
    ASSERT_TRUE(rfn.has_value());
    EXPECT_TRUE(isPointerToFunction(*rfn));
}

TEST(TypeQuery, productArithmeticCompatible) {
    EXPECT_TRUE(type::productArithmeticCompatible(type::signedInteger(), type::signedLong()));
    EXPECT_TRUE(type::productArithmeticCompatible(type::floating(), type::doubleFloating()));
    EXPECT_TRUE(type::productArithmeticCompatible(type::complexFloat(), type::floating()));
    EXPECT_TRUE(type::productArithmeticCompatible(type::complexDouble(), type::complexFloat()));
    EXPECT_FALSE(type::productArithmeticCompatible(type::pointer(type::signedInteger()), type::signedInteger()));
    EXPECT_FALSE(type::productArithmeticCompatible(type::signedInteger(), type::voidType()));
}

TEST(TypeQuery, isFloatingAndIntegral) {
    EXPECT_TRUE(type::isIntegral(type::signedInteger()));
    EXPECT_TRUE(type::isFloating(type::floating()));
    EXPECT_FALSE(type::isFloating(type::signedInteger()));
    EXPECT_FALSE(type::isIntegral(type::floating()));
    EXPECT_TRUE(type::isFloat(type::floating()));
    EXPECT_FALSE(type::isFloat(type::doubleFloating()));
    EXPECT_TRUE(type::isDouble(type::doubleFloating()));
    EXPECT_FALSE(type::isDouble(type::longDoubleFloating()));
    EXPECT_TRUE(type::isLongDouble(type::longDoubleFloating()));
    EXPECT_FALSE(type::isLongDouble(type::doubleFloating()));
    EXPECT_TRUE(type::isComplex(type::complexFloat()));
    EXPECT_TRUE(type::isComplexFloat(type::complexFloat()));
    EXPECT_TRUE(type::isComplexDouble(type::complexDouble()));
    EXPECT_TRUE(type::isComplexLongDouble(type::complexLongDouble()));
    EXPECT_FALSE(type::isFloating(type::complexFloat()));
    EXPECT_FALSE(type::isIntegral(type::complexDouble()));
    EXPECT_FALSE(type::isComplex(type::doubleFloating()));
    EXPECT_TRUE(type::isRealType(type::signedInteger()));
    EXPECT_TRUE(type::isRealType(type::floating()));
    EXPECT_TRUE(type::isRealType(type::doubleFloating()));
    EXPECT_TRUE(type::isRealType(type::longDoubleFloating()));
    EXPECT_TRUE(type::isRealType(type::boolean()));
    EXPECT_FALSE(type::isRealType(type::complexFloat()));
    EXPECT_FALSE(type::isRealType(type::complexDouble()));
    EXPECT_FALSE(type::isRealType(type::complexLongDouble()));
    EXPECT_FALSE(type::isRealType(type::pointer(type::signedInteger())));
    EXPECT_FALSE(type::isRealType(type::voidType()));
    EXPECT_TRUE(type::isArithmeticType(type::complexFloat()));
    EXPECT_TRUE(type::isArithmeticType(type::signedInteger()));
    EXPECT_FALSE(type::isArithmeticType(type::pointer(type::signedInteger())));
    EXPECT_TRUE(type::correspondingReal(type::complexFloat()).equivalentTo(type::floating()));
    EXPECT_TRUE(type::correspondingReal(type::complexDouble()).equivalentTo(type::doubleFloating()));
    EXPECT_TRUE(type::correspondingReal(type::complexLongDouble()).equivalentTo(type::longDoubleFloating()));
    EXPECT_TRUE(type::complexOfReal(type::floating()).equivalentTo(type::complexFloat()));
    EXPECT_TRUE(type::complexOfReal(type::doubleFloating()).equivalentTo(type::complexDouble()));
    EXPECT_TRUE(type::complexOfReal(type::longDoubleFloating()).equivalentTo(type::complexLongDouble()));
}

TEST(TypeQuery, needsNumericConvert) {
    EXPECT_TRUE(type::needsNumericConvert(type::floating(), type::signedInteger()));
    EXPECT_TRUE(type::needsNumericConvert(type::floating(), type::doubleFloating()));
    EXPECT_TRUE(type::needsNumericConvert(type::boolean(), type::floating()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedInteger(), type::signedLong()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedLong(), type::signedInt128()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedInt128(), type::signedLong()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedInteger(), type::signedCharacter()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedCharacter(), type::unsignedCharacter()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedInteger(), type::unsignedInteger()));
    EXPECT_FALSE(type::needsNumericConvert(type::signedInteger(), type::signedInteger()));
    EXPECT_FALSE(type::needsNumericConvert(type::floating(), type::floating()));
    EXPECT_FALSE(type::needsNumericConvert(type::signedInteger(), type::boolean()));
    EXPECT_FALSE(type::needsNumericConvert(type::floating(), type::boolean()));
    EXPECT_TRUE(type::needsNumericConvert(type::floating(), type::complexFloat()));
    EXPECT_TRUE(type::needsNumericConvert(type::complexFloat(), type::floating()));
    EXPECT_TRUE(type::needsNumericConvert(type::complexFloat(), type::complexDouble()));
    EXPECT_TRUE(type::needsNumericConvert(type::signedInteger(), type::complexFloat()));
    EXPECT_FALSE(type::needsNumericConvert(type::complexFloat(), type::complexFloat()));
    EXPECT_FALSE(type::needsNumericConvert(type::signedInteger(), type::pointer(type::voidType())));
}

TEST(TypeQuery, characterIsNotBoolean) {
    EXPECT_TRUE(type::isCharacter(type::signedCharacter()));
    EXPECT_TRUE(type::isCharacter(type::unsignedCharacter()));
    EXPECT_FALSE(type::isCharacter(type::boolean()));
    EXPECT_FALSE(type::isCharacter(type::signedInteger()));
    EXPECT_TRUE(type::isBoolean(type::boolean()));
    EXPECT_FALSE(type::isBoolean(type::unsignedCharacter()));
}

TEST(TypeQuery, needsBoolConvert) {
    EXPECT_TRUE(type::needsBoolConvert(type::signedInteger(), type::boolean()));
    EXPECT_TRUE(type::needsBoolConvert(type::unsignedCharacter(), type::boolean()));
    EXPECT_TRUE(type::needsBoolConvert(type::pointer(type::signedInteger()), type::boolean()));
    EXPECT_TRUE(type::needsBoolConvert(type::floating(), type::boolean()));
    EXPECT_FALSE(type::needsBoolConvert(type::boolean(), type::boolean()));
    EXPECT_FALSE(type::needsBoolConvert(type::boolean(), type::signedInteger()));
}

TEST(TypeQuery, compoundAssignConvertTargetPromotesShiftCount) {
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::AddAssign, type::signedInt128(), type::signedInteger())
            .equivalentTo(type::signedInt128()));
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::AndAssign, type::signedLong(), type::signedCharacter())
            .equivalentTo(type::signedLong()));
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::ShlAssign, type::signedInt128(), type::signedCharacter())
            .equivalentTo(type::signedInteger()));
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::ShrAssign, type::signedLong(), type::unsignedCharacter())
            .equivalentTo(type::signedInteger()));
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::ShlAssign, type::signedLong(), type::signedInteger())
            .equivalentTo(type::signedInteger()));
}

TEST(TypeQuery, compoundAssignConvertTargetPointerPlusEqualKeepsInteger) {
    type::Type pi = type::pointer(type::signedInteger());
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::AddAssign, pi, type::signedInteger())
            .equivalentTo(type::signedInteger()));
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::SubAssign, pi, type::signedCharacter())
            .equivalentTo(type::signedInteger()));
}

TEST(TypeQuery, compoundAssignConvertTargetIsCommonTypeForArithmeticOps) {
    EXPECT_TRUE(type::compoundAssignConvertTarget(type::AssignOp::DivAssign, type::signedInteger(), type::unsignedInteger())
            .equivalentTo(type::unsignedInteger()));
}

TEST(TypeQuery, compoundAssignOperationType) {
    type::Type pi = type::pointer(type::signedInteger());
    EXPECT_TRUE(type::compoundAssignOperationType(type::AssignOp::MulAssign, type::signedInteger(), type::doubleFloating())
            .equivalentTo(type::doubleFloating()));
    EXPECT_TRUE(type::compoundAssignOperationType(type::AssignOp::DivAssign, type::unsignedCharacter(), type::signedInteger())
            .equivalentTo(type::signedInteger()));
    EXPECT_TRUE(type::compoundAssignOperationType(type::AssignOp::AddAssign, type::unsignedCharacter(), type::signedLong())
            .equivalentTo(type::unsignedCharacter()));
    EXPECT_TRUE(type::compoundAssignOperationType(type::AssignOp::ShrAssign, type::unsignedCharacter(), type::signedInteger())
            .equivalentTo(type::unsignedCharacter()));
    EXPECT_TRUE(type::compoundAssignOperationType(type::AssignOp::AndAssign, type::boolean(), type::signedInteger())
            .equivalentTo(type::signedInteger()));
    EXPECT_TRUE(type::compoundAssignOperationType(type::AssignOp::AddAssign, pi, type::signedInteger())
            .equivalentTo(pi));
}

TEST(TypeQuery, needsIntegerWiden) {
    EXPECT_TRUE(type::needsIntegerWiden(type::signedInteger(), type::signedLong()));
    EXPECT_TRUE(type::needsIntegerWiden(type::unsignedInteger(), type::signedLong()));
    EXPECT_TRUE(type::needsIntegerWiden(type::signedLong(), type::signedInt128()));
    EXPECT_TRUE(type::needsIntegerWiden(type::unsignedLong(), type::unsignedInt128()));
    EXPECT_TRUE(type::needsIntegerWiden(type::signedInteger(), type::unsignedInt128()));
    EXPECT_FALSE(type::needsIntegerWiden(type::signedInt128(), type::signedLong()));
    EXPECT_FALSE(type::needsIntegerWiden(type::signedLong(), type::signedLong()));
    EXPECT_FALSE(type::needsIntegerWiden(type::signedInt128(), type::unsignedInt128()));
    EXPECT_FALSE(type::needsIntegerWiden(type::floating(), type::doubleFloating()));
    EXPECT_FALSE(type::needsIntegerWiden(type::signedInteger(), type::boolean()));
    EXPECT_FALSE(type::needsIntegerWiden(type::signedInteger(), type::pointer(type::voidType())));
}

TEST(TypeQuery, needsIntegerNarrow) {
    EXPECT_TRUE(type::needsIntegerNarrow(type::signedInteger(), type::signedCharacter()));
    EXPECT_TRUE(type::needsIntegerNarrow(type::signedInt128(), type::signedLong()));
    EXPECT_FALSE(type::needsIntegerNarrow(type::signedInteger(), type::signedLong()));
    EXPECT_FALSE(type::needsIntegerNarrow(type::signedLong(), type::signedLong()));
    EXPECT_FALSE(type::needsIntegerNarrow(type::signedInteger(), type::boolean()));
}

TEST(TypeQuery, needsIntegerToPointerExtend) {
    EXPECT_TRUE(type::needsIntegerToPointerExtend(type::signedInteger(), type::pointer(type::voidType())));
    EXPECT_TRUE(type::needsIntegerToPointerExtend(type::unsignedInteger(), type::pointer(type::voidType())));
    EXPECT_FALSE(type::needsIntegerToPointerExtend(type::signedLong(), type::pointer(type::voidType())));
    EXPECT_FALSE(type::needsIntegerToPointerExtend(type::signedInteger(), type::signedLong()));
}

TEST(TypeQuery, needsConversionAndConstantBool) {
    EXPECT_TRUE(type::needsConversion(type::signedInteger(), type::boolean()));
    EXPECT_TRUE(type::needsConversion(type::floating(), type::signedInteger()));
    EXPECT_FALSE(type::needsConversion(type::boolean(), type::boolean()));
    EXPECT_TRUE(type::needsConversion(type::signedInteger(), type::signedLong()));
    EXPECT_TRUE(type::needsConversion(type::unsignedInteger(), type::signedLong()));
    EXPECT_TRUE(type::needsConversion(type::signedLong(), type::signedInt128()));
    EXPECT_TRUE(type::needsConversion(type::unsignedLong(), type::signedInt128()));
    EXPECT_TRUE(type::needsConversion(type::signedInteger(), type::unsignedInt128()));
    EXPECT_TRUE(type::needsConversion(type::signedInt128(), type::signedLong()));
    EXPECT_TRUE(type::needsConversion(type::signedInteger(), type::signedCharacter()));
    EXPECT_FALSE(type::needsConversion(type::signedLong(), type::signedLong()));
    EXPECT_FALSE(type::needsConversion(type::signedInt128(), type::unsignedInt128()));
    EXPECT_TRUE(type::needsConversion(type::signedInteger(), type::pointer(type::voidType())));
}

TEST(TypeQuery, usualArithmeticResult) {
    auto r = type::usualArithmeticResult(type::signedCharacter(), type::signedInteger());
    EXPECT_TRUE(r.isPrimitive());
    EXPECT_EQ(r.getSize(), 4);
    auto rf = type::usualArithmeticResult(type::floating(), type::signedInteger());
    EXPECT_TRUE(type::isFloating(rf));
    EXPECT_EQ(rf.getSize(), 4);
    auto rd = type::usualArithmeticResult(type::floating(), type::doubleFloating());
    EXPECT_TRUE(type::isDouble(rd));
    auto rld = type::usualArithmeticResult(type::longDoubleFloating(), type::doubleFloating());
    EXPECT_TRUE(type::isLongDouble(rld));
    auto rldi = type::usualArithmeticResult(type::signedInteger(), type::longDoubleFloating());
    EXPECT_TRUE(type::isLongDouble(rldi));
    auto rcf = type::usualArithmeticResult(type::complexFloat(), type::signedInteger());
    EXPECT_TRUE(type::isComplexFloat(rcf));
    auto rcd = type::usualArithmeticResult(type::complexFloat(), type::doubleFloating());
    EXPECT_TRUE(type::isComplexDouble(rcd));
    auto rcld = type::usualArithmeticResult(type::complexDouble(), type::longDoubleFloating());
    EXPECT_TRUE(type::isComplexLongDouble(rcld));
    auto rcc = type::usualArithmeticResult(type::complexFloat(), type::complexDouble());
    EXPECT_TRUE(type::isComplexDouble(rcc));
    auto rb = type::usualArithmeticResult(type::boolean(), type::signedInteger());
    EXPECT_TRUE(rb.isPrimitive());
    EXPECT_EQ(rb.getSize(), 4);
    EXPECT_FALSE(type::isBoolean(rb));
}

TEST(TypeQuery, arraySubscriptPointerToArrayStride) {
    // p is int (*)[3]: p[i] steps by sizeof(int[3])
    type::Type row = type::array(type::signedInteger(), 3);
    type::Type p = type::pointer(row);
    auto info = type::arraySubscriptInfo(p);
    EXPECT_TRUE(info.valid());
    EXPECT_FALSE(info.baseIsArray);
    EXPECT_TRUE(info.elementType.isArray());
    EXPECT_EQ(info.elementStride, 12);
}

TEST(TypeQuery, productAssignRecordsIncludeUnions) {
    auto s = type::structure({ { "x", type::signedInteger() } });
    auto u = type::unionType({ { "y", type::signedInteger() } });
    // Product-loose record-to-record (same policy as structure-to-structure).
    EXPECT_TRUE(type::productAssignFrom(s, s));
    EXPECT_TRUE(type::productAssignFrom(u, u));
    EXPECT_TRUE(type::productAssignFrom(s, u));
    EXPECT_TRUE(type::productAssignFrom(u, s));
    EXPECT_FALSE(type::productAssignFrom(s, type::signedInteger()));
}

TEST(TypeQuery, productArithmeticIsScalarOnly) {
    EXPECT_TRUE(type::productArithmeticCompatible(type::signedInteger(), type::signedLong()));
    EXPECT_FALSE(type::productArithmeticCompatible(type::signedInteger(), type::array(type::signedInteger(), 2)));
}

TEST(TypeQuery, signednessHelpersAreNotDualsOutsideIntegrals) {
    type::Type p = type::pointer(type::signedInteger());
    EXPECT_TRUE(type::valueIsSigned(p));
    auto uar = type::usualArithmeticResult(type::signedInteger(), type::unsignedInteger());
    EXPECT_EQ(uar.getSize(), 4);
    EXPECT_FALSE(type::valueIsSigned(uar));
    auto prom = type::integerPromote(type::unsignedShort());
    EXPECT_EQ(prom.getSize(), 4);
    EXPECT_TRUE(prom.getPrimitive().isSigned());
}

TEST(TypeQuery, defaultArgPromote) {
    auto expectInt = [](const type::Type& t) {
        const type::Type p = type::defaultArgPromote(t);
        EXPECT_EQ(p.getSize(), 4);
        EXPECT_TRUE(p.getPrimitive().isSigned());
    };
    expectInt(type::signedCharacter());
    expectInt(type::unsignedCharacter());
    expectInt(type::signedShort());
    expectInt(type::unsignedShort());
    expectInt(type::boolean());

    EXPECT_TRUE(type::defaultArgPromote(type::signedInteger()).equivalentTo(type::signedInteger()));
    EXPECT_TRUE(type::defaultArgPromote(type::unsignedInteger()).equivalentTo(type::unsignedInteger()));
    EXPECT_TRUE(type::defaultArgPromote(type::signedLong()).equivalentTo(type::signedLong()));
    EXPECT_TRUE(type::defaultArgPromote(type::pointer(type::signedInteger())).equivalentTo(
            type::pointer(type::signedInteger())));

    EXPECT_TRUE(type::defaultArgPromote(type::floating()).equivalentTo(type::doubleFloating()));
    EXPECT_TRUE(type::defaultArgPromote(type::doubleFloating()).equivalentTo(type::doubleFloating()));
    EXPECT_TRUE(type::defaultArgPromote(type::longDoubleFloating()).equivalentTo(type::longDoubleFloating()));
    EXPECT_TRUE(type::defaultArgPromote(type::complexFloat()).equivalentTo(type::complexFloat()));
    EXPECT_TRUE(type::defaultArgPromote(type::complexDouble()).equivalentTo(type::complexDouble()));
}

TEST(TypeQuery, selectGenericAssociationPicksTypedArmThenDefault) {
    type::Type i = type::signedInteger();
    type::Type d = type::doubleFloating();
    std::vector<type::GenericArmView> arms {
            { false, &d },
            { false, &i },
            { true, nullptr },
    };
    auto choice = type::selectGenericAssociation(i, arms);
    EXPECT_EQ(choice.status, type::GenericSelectionStatus::Ok);
    ASSERT_TRUE(choice.index.has_value());
    EXPECT_EQ(*choice.index, 1u);

    type::Type c = type::signedCharacter();
    choice = type::selectGenericAssociation(c, arms);
    EXPECT_EQ(choice.status, type::GenericSelectionStatus::Ok);
    ASSERT_TRUE(choice.index.has_value());
    EXPECT_EQ(*choice.index, 2u);
}

TEST(TypeQuery, selectGenericAssociationRejectsMultipleMatches) {
    type::Type i = type::signedInteger();
    std::vector<type::GenericArmView> arms {
            { false, &i },
            { false, &i },
    };
    auto choice = type::selectGenericAssociation(i, arms);
    EXPECT_EQ(choice.status, type::GenericSelectionStatus::MultipleMatches);
    EXPECT_FALSE(choice.index.has_value());
}

TEST(TypeQuery, selectGenericAssociationNoMatchWithoutDefault) {
    type::Type i = type::signedInteger();
    type::Type d = type::doubleFloating();
    std::vector<type::GenericArmView> arms { { false, &d } };
    auto choice = type::selectGenericAssociation(i, arms);
    EXPECT_EQ(choice.status, type::GenericSelectionStatus::NoMatch);
    EXPECT_FALSE(choice.index.has_value());
}

TEST(TypeQuery, packedStructHasNoPadding) {
    auto s = type::incompleteRecord();
    type::completeStructure(s, {
            type::MemberSpec { "c", type::signedCharacter() },
            type::MemberSpec { "i", type::signedInteger() },
    }, true);
    EXPECT_TRUE(s.isPacked());
    EXPECT_EQ(s.getSize(), 5);
    EXPECT_EQ(s.getAlignment(), 1);
    ASSERT_EQ(s.memberCount(), 2);
    EXPECT_EQ(s.getMembers()[0].offsetBytes, 0);
    EXPECT_EQ(s.getMembers()[1].offsetBytes, 1);
}

TEST(TypeQuery, unpackedStructPadsCharThenInt) {
    auto s = type::structure({
            { "c", type::signedCharacter() },
            { "i", type::signedInteger() },
    });
    EXPECT_FALSE(s.isPacked());
    EXPECT_EQ(s.getSize(), 8);
    EXPECT_EQ(s.getAlignment(), 4);
    ASSERT_EQ(s.memberCount(), 2);
    EXPECT_EQ(s.getMembers()[1].offsetBytes, 4);
}

TEST(TypeQuery, applyPackedRelayoutsCompletedStruct) {
    auto s = type::structure({
            { "c", type::signedCharacter() },
            { "i", type::signedInteger() },
    });
    EXPECT_EQ(s.getSize(), 8);
    s.applyPacked();
    EXPECT_TRUE(s.isPacked());
    EXPECT_EQ(s.getSize(), 5);
    EXPECT_EQ(s.getAlignment(), 1);
    EXPECT_EQ(s.getMembers()[1].offsetBytes, 1);
}

TEST(TypeQuery, packedUnionAlignmentIsOne) {
    auto u = type::incompleteRecord();
    type::completeUnion(u, {
            type::MemberSpec { "c", type::signedCharacter() },
            type::MemberSpec { "i", type::signedInteger() },
    }, true);
    EXPECT_TRUE(u.isPacked());
    EXPECT_TRUE(u.isUnion());
    EXPECT_EQ(u.getSize(), 4);
    EXPECT_EQ(u.getAlignment(), 1);
}

} // namespace
