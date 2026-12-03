#ifndef SEMANTICANALYSISVISITOR_INTERNAL_H_
#define SEMANTICANALYSISVISITOR_INTERNAL_H_

#include "SemanticAnalysisVisitor.h"

#include <string>
#include <utility>

#include "ast/AstNodes.h"
#include "translation_unit/Context.h"
#include "types/IntegerConstant.h"
#include "types/Type.h"
#include "types/TypeQuery.h"

namespace semantic_analyzer {

struct IncompleteArrayBound {
    enum class Kind { None, Bound, Error };
    Kind kind { Kind::None };
    int bound { 0 };
    std::string error;

    static IncompleteArrayBound none() {
        return {};
    }
    static IncompleteArrayBound sized(int n) {
        IncompleteArrayBound r;
        r.kind = Kind::Bound;
        r.bound = n;
        return r;
    }
    static IncompleteArrayBound fail(std::string message) {
        IncompleteArrayBound r;
        r.kind = Kind::Error;
        r.error = std::move(message);
        return r;
    }
};

IncompleteArrayBound incompleteArrayBoundFromInitializer(ast::Expression* init);

void visitVariableBounds(const type::Type& t, ast::AbstractSyntaxTreeVisitor& visitor,
        const ast::VlaExpressionTable& vlas);
void finalizeRecordDefinition(type::Type& record, SemanticAnalysisVisitor& visitor,
        const translation_unit::Context& where);
void resolveSpecifierType(ast::TypeSpecifier& spec, SemanticAnalysisVisitor& visitor);
void finalizeSpecifierType(ast::TypeSpecifier& spec, SemanticAnalysisVisitor& visitor);

inline bool staticFollowsNonStatic(bool existingInternal, bool incomingInternal) {
    return !existingInternal && incomingInternal;
}

inline std::string staticFollowsNonStaticMessage(const std::string& name) {
    return "static declaration of `" + name + "` follows non-static declaration";
}

inline std::string nonStaticFollowsStaticMessage(const std::string& name) {
    return "non-static declaration of `" + name + "` follows static declaration";
}

// Skip the object load: Result is the named object, or the lvalue address (same form as array a[i]).
inline void markAddressOnly(ast::Expression& expr, symbols::AnnotationStore& store) {
    if (expr.exprKind() == ast::ExprKind::GenericSelection) {
        auto& selected = static_cast<ast::GenericSelection&>(expr).selectedExpression();
        markAddressOnly(selected, store);
        expr.takeValueFrom(selected, store);
        return;
    }
    if (auto* object = store.object(&expr)) {
        expr.setTypeAndResult(store, *object);
        return;
    }
    auto* lv = expr.getLvalueSymbol(store);
    if (!lv || expr.holdsAggregateAddress()) {
        return;
    }
    expr.setAggregateAddressResult(store, *lv, expr.expressionType());
}

inline void setAnalyzedType(ast::Expression& expr, const type::Type& t,
        SymbolTable& symbolTable, symbols::AnnotationStore& store) {
    if (t.isVoid()) {
        expr.setType(t);
        return;
    }
    expr.setTypeAndResult(store, symbolTable.createTemporarySymbol(t));
}

inline void setLvalueResult(ast::Expression& expr, const type::Type& lvalueType, const type::Type& valueType,
        SymbolTable& symbolTable, symbols::AnnotationStore& store) {
    expr.setTypeAndResult(store, symbolTable.createTemporarySymbol(valueType));
    expr.setType(lvalueType);
}

// Reports whether the value was an array, and so now holds a pointer to its first element.
inline bool decayArrayValue(ast::Expression& expr, SymbolTable& symbolTable,
        symbols::AnnotationStore& store) {
    if (!expr.hasResultSymbol(store)) {
        return false;
    }
    const type::Type actual = expr.getResultSymbol(store)->getType();
    if (!actual.isArray()) {
        return false;
    }
    expr.setLvalueSymbol(store, *expr.getResultSymbol(store));
    expr.setAggregateAddressResult(store, symbolTable.createTemporarySymbol(actual.decayArray()), actual);
    return true;
}

inline void takeAnalyzedFrom(ast::Expression& dest, ast::Expression& src,
        SymbolTable& symbolTable, symbols::AnnotationStore& store) {
    if (src.isVoidValue()) {
        dest.setType(type::voidType());
        return;
    }
    decayArrayValue(src, symbolTable, store);
    dest.setTypeAndResult(store, *src.getResultSymbol(store));
}

// Source type for assignment/init/return into `dest`.
// Dual-type aggregate addresses use the pointer value when dest is a scalar
// (array decay); structure destinations still see the aggregate expression type.
inline type::Type assignSourceType(const ast::Expression& expr, const type::Type& dest,
        symbols::AnnotationStore& store) {
    // Dual-type: C object/function type on the node, address in Result.
    if ((expr.holdsAggregateAddress() && type::isProductScalar(dest))
            || (expr.holdsFunctionDesignator() && dest.isPointer())) {
        return expr.getResultSymbol(store)->getType();
    }
    return expr.expressionType();
}

// True when evaluateConstant yields 0 (0, (void*)0, (int)(1-1), ...).
// Product uses this as a null-pointer-constant proxy for pointer destinations;
// it is not a full ISO ICE validator beyond what evaluateConstant folds.
inline bool foldsToIntegerZero(const ast::Expression& expr) {
    type::IntegerConstant value;
    return expr.evaluateConstant(value) && type::isZero(value);
}

// Full product assign gate (dest, source order matches productAssignFrom).
// Type-only productAssignFrom, plus foldable zero into any pointer destination
// (including pointer-to-function) when sourceExpr is provided.
inline bool productAssignOk(const type::Type& dest, const type::Type& source,
        const ast::Expression* sourceExpr = nullptr) {
    if (sourceExpr && dest.isPointer()) {
        if (const auto* literal = sourceExpr->asStringLiteral()) {
            const type::Type& element = literal->expressionType().getElementType();
            const type::Type& pointee = dest.dereference();
            const bool sameElement = pointee.isVoid() || pointee.equivalentTo(element)
                    || (type::isCharacter(pointee) && type::isCharacter(element));
            if (!sameElement) {
                return false;
            }
        }
    }
    if (type::productAssignFrom(dest, source)) {
        return true;
    }
    return sourceExpr && dest.isPointer() && foldsToIntegerZero(*sourceExpr);
}

// Materialize a convert temp when dest is bool (0/1) or the numeric value changes.
inline void maybeSetConversion(ast::Expression* expr,
        const type::Type& targetType,
        SymbolTable& symbolTable,
        symbols::AnnotationStore& store) {
    if (!expr || !expr->hasResultSymbol(store)) {
        return;
    }
    const type::Type& from = expr->getResultSymbol(store)->getType();
    if (type::needsConversion(from, targetType)) {
        store.setConversion(expr, symbolTable.createTemporarySymbol(targetType));
    }
}

inline type::Type applyUsualArithmeticConversions(ast::Expression& left,
        ast::Expression& right,
        SymbolTable& symbolTable,
        symbols::AnnotationStore& store) {
    const type::Type resultType = type::usualArithmeticResult(
            left.getResultSymbol(store)->getType(),
            right.getResultSymbol(store)->getType());
    maybeSetConversion(&left, resultType, symbolTable, store);
    maybeSetConversion(&right, resultType, symbolTable, store);
    return resultType;
}

// C 6.3.1.1: single-operand integer promotions. Result type of << >> and of
// unary + - ~ is the promoted operand (6.5.7, 6.5.3.3).
inline type::Type applyIntegerPromotion(ast::Expression& expr,
        SymbolTable& symbolTable,
        symbols::AnnotationStore& store) {
    const type::Type promoted = type::integerPromote(expr.getResultSymbol(store)->getType());
    maybeSetConversion(&expr, promoted, symbolTable, store);
    return promoted;
}

} // namespace semantic_analyzer

#endif // SEMANTICANALYSISVISITOR_INTERNAL_H_
