#include "AssignmentExpression.h"

#include "AbstractSyntaxTreeVisitor.h"
#include "ParseEnvironment.h"
#include "types/TypeQuery.h"

namespace ast {

AssignmentExpression::AssignmentExpression(std::unique_ptr<Expression> leftHandSide,
        type::AssignOp op,
        std::unique_ptr<Expression> rightHandSide) :
        BinaryOpExpression(std::move(leftHandSide), op, std::move(rightHandSide))
{
}

void AssignmentExpression::accept(AbstractSyntaxTreeVisitor& visitor) {
    visitor.visit(*this);
}

std::optional<type::Type> AssignmentExpression::typeAtParseTime(const ParseEnvironment& environment) const {
    return resultAtParseTime(environment, &Expression::typeAtParseTime);
}

std::optional<type::Type> AssignmentExpression::valueTypeAtParseTime(const ParseEnvironment& environment) const {
    return resultAtParseTime(environment, &Expression::valueTypeAtParseTime);
}

std::optional<type::Type> AssignmentExpression::resultAtParseTime(const ParseEnvironment& environment,
        ParseTimeQuery leftQuery) const {
    auto left = (leftOperand.get()->*leftQuery)(environment);
    if (!left || !rightOperand->typeAtParseTime(environment)) {
        return std::nullopt;
    }
    return type::afterLvalueConversion(*left);
}

} // namespace ast

