#ifndef _EXPR_NODE_H_
#define _EXPR_NODE_H_

#include <optional>

#include "AbstractSyntaxTreeNode.h"
#include "translation_unit/Context.h"
#include "types/IntegerConstant.h"

namespace symbols {
class AnnotationStore;
class ValueEntry;
}

namespace ast {

class ParseEnvironment;
class ConstantExpression;
class IdentifierExpression;
class InitializerListExpression;
class StringLiteralExpression;

// Dual ownership of C type vs value:
//   expressionType() - C type for sizeof / isArray (on the node)
//   Result - ValueEntry only in AnnotationStore (ValueSlot::Result)
// ValueForm encodes dual-type cases without separate AST fields.
enum class ValueForm {
    Scalar,              // expressionType matches result type
    AggregateAddress,    // expressionType is the object; result holds its address (no load)
    // Function designator: expressionType is the function; Result is the address temp.
    FunctionDesignator,
};

// For local queries; SA/CG walks stay on the visitor.
enum class ExprKind {
    Identifier,
    Constant,
    StringLiteral,
    InitList,
    ArrayAccess,
    MemberAccess,
    FunctionCall,
    Prefix,
    Postfix,
    Unary,
    TypeCast,
    Arithmetic,
    Shift,
    Comparison,
    Bitwise,
    LogicalAnd,
    LogicalOr,
    Conditional,
    Assignment,
    Comma,
    TypeName,
    CompoundLiteral,
    GenericSelection,
    StatementExpression,
};

class Expression: public AbstractSyntaxTreeNode {
public:
    virtual ~Expression() = default;

    virtual translation_unit::Context getContext() const = 0;

    virtual ExprKind exprKind() const = 0;

    IdentifierExpression* asIdentifier();
    const ConstantExpression* asConstant() const;
    const InitializerListExpression* asInitList() const;
    InitializerListExpression* asInitList();
    const StringLiteralExpression* asStringLiteral() const;
    StringLiteralExpression* asStringLiteral();

    // Parse-time typeof. Identifiers consult the environment; other productions
    // use their operands. nullopt means the operand has no type yet.
    virtual std::optional<type::Type> typeAtParseTime(const ParseEnvironment& environment) const = 0;
    // Type of the value an operator reads; differs only for a promoted bit-field.
    virtual std::optional<type::Type> valueTypeAtParseTime(const ParseEnvironment& environment) const {
        return typeAtParseTime(environment);
    }
    using ParseTimeQuery = std::optional<type::Type> (Expression::*)(const ParseEnvironment&) const;

    void setType(const type::Type& type);
    // C type of the expression (sizeof / isArray / isStructure).
    const type::Type& expressionType() const;
    bool hasExpressionType() const { return type.has_value(); }
    // A void expression has a type but no value to read.
    bool isVoidValue() const { return type.has_value() && type->isVoid(); }
    // SA produced a type: a result home, or a void expression with no home.
    bool hasAnalyzedValue(const symbols::AnnotationStore& store) const;

    // Dual-type: array expressions keep the array as expression type.
    bool isArrayObjectType() const { return type.has_value() && type->isArray(); }

    // Type of the Result symbol after SA (prefer for arithmetic / assign source value).
    const type::Type& valueType(const symbols::AnnotationStore& store) const;

    bool isLval() const;
    // Address temp for this expression (ValueSlot::Lvalue on the store).
    void setLvalueSymbol(symbols::AnnotationStore& store, const symbols::ValueEntry& address);
    symbols::ValueEntry* getLvalueSymbol(symbols::AnnotationStore& store) const;
    // Live object location for addressing: pointer Result, else pointer Lvalue, else Result.
    symbols::ValueEntry* addressSymbol(symbols::AnnotationStore& store) const;

    virtual bool evaluateConstant(type::IntegerConstant&) const { return false; }

    bool foldToHostLong(long& value) const {
        type::IntegerConstant c;
        if (!evaluateConstant(c)) {
            return false;
        }
        value = type::toHostLong(c);
        return true;
    }

    // Result lives only on the store (no node cache).
    void setTypeAndResult(symbols::AnnotationStore& store, const symbols::ValueEntry& resultSymbol);
    void setAggregateAddressResult(symbols::AnnotationStore& store,
            const symbols::ValueEntry& addressSymbol, const type::Type& aggregateType);
    void setFunctionDesignatorResult(symbols::AnnotationStore& store,
            const symbols::ValueEntry& addressSymbol, const type::Type& functionType);
    // Become src's value: C type, form, result, lvalue symbol, address plan.
    // Identifier / GenericSelection also copy value category.
    void takeValueFrom(Expression& src, symbols::AnnotationStore& store);

    bool hasResultSymbol(const symbols::AnnotationStore& store) const;
    // Required Result after successful SA - throws if missing (same contract as AnnotationStore::result).
    // Probe with hasResultSymbol before calling when the expression may have failed analysis.
    symbols::ValueEntry* getResultSymbol(symbols::AnnotationStore& store) const;

    bool holdsAggregateAddress() const { return form == ValueForm::AggregateAddress; }
    bool holdsFunctionDesignator() const { return form == ValueForm::FunctionDesignator; }

private:
    std::optional<type::Type> type;
    ValueForm form { ValueForm::Scalar };
};

} // namespace ast

#endif // _EXPR_NODE_H_
