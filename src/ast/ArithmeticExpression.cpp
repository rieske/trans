#include "ArithmeticExpression.h"

#include "AbstractSyntaxTreeVisitor.h"
#include "ParseEnvironment.h"
#include "types/TypeQuery.h"

namespace ast {

ArithmeticExpression::ArithmeticExpression(std::unique_ptr<Expression> leftHandSide, type::ArithmeticOp op,
        std::unique_ptr<Expression> rightHandSide) :
        BinaryOpExpression(std::move(leftHandSide), op, std::move(rightHandSide)) {
}

void ArithmeticExpression::accept(AbstractSyntaxTreeVisitor& visitor) {
    visitor.visit(*this);
}

std::optional<type::Type> ArithmeticExpression::typeAtParseTime(const ParseEnvironment& environment) const {
    auto left = leftOperand->valueTypeAtParseTime(environment);
    auto right = rightOperand->valueTypeAtParseTime(environment);
    if (!left || !right) {
        return std::nullopt;
    }
    return type::arithmeticExpressionResult(*left, *right, op());
}

} // namespace ast
