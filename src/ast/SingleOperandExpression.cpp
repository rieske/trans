#include "SingleOperandExpression.h"

#include "ParseEnvironment.h"
#include "types/TypeQuery.h"

namespace ast {

SingleOperandExpression::SingleOperandExpression(std::unique_ptr<Expression> _operand) :
        _operand { std::move(_operand) }
{
}

std::optional<type::Type> SingleOperandExpression::typeAtParseTime(const ParseEnvironment& environment) const {
    return resultAtParseTime(environment, &Expression::typeAtParseTime);
}

std::optional<type::Type> SingleOperandExpression::resultAtParseTime(const ParseEnvironment& environment,
        ParseTimeQuery operandQuery) const {
    const auto type = (_operand.get()->*operandQuery)(environment);
    return type ? type::afterLvalueConversion(*type) : type;
}

void SingleOperandExpression::visitOperand(AbstractSyntaxTreeVisitor& visitor) {
    _operand->accept(visitor);
}

type::Type SingleOperandExpression::operandType() const {
    return _operand->expressionType();
}

bool SingleOperandExpression::hasOperandSymbol(const symbols::AnnotationStore& store) const {
    return _operand->hasResultSymbol(store);
}

symbols::ValueEntry* SingleOperandExpression::operandSymbol(symbols::AnnotationStore& store) const {
    return _operand->getResultSymbol(store);
}

symbols::ValueEntry* SingleOperandExpression::operandLvalueSymbol(symbols::AnnotationStore& store) const {
    return _operand->getLvalueSymbol(store);
}

Expression* SingleOperandExpression::getOperandExpression() const {
    return _operand.get();
}

translation_unit::Context SingleOperandExpression::getContext() const {
    return _operand->getContext();
}

} // namespace ast

