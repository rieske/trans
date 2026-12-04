#ifndef EXPRESSIONLIST_H_
#define EXPRESSIONLIST_H_

#include <memory>

#include "DoubleOperandExpression.h"

namespace ast {

class ExpressionList: public DoubleOperandExpression {
public:
    ExpressionList(std::unique_ptr<Expression> leftHandSide, std::unique_ptr<Expression> rightHandSide);

    void accept(AbstractSyntaxTreeVisitor& visitor) override;
    ExprKind exprKind() const override { return ExprKind::Comma; }
    std::optional<type::Type> typeAtParseTime(const ParseEnvironment& environment) const override;
    std::optional<type::Type> valueTypeAtParseTime(const ParseEnvironment& environment) const override;

private:
    std::optional<type::Type> resultAtParseTime(const ParseEnvironment& environment, ParseTimeQuery right) const;
};

} // namespace ast

#endif // EXPRESSIONLIST_H_
