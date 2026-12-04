#ifndef AST_STATEMENTEXPRESSION_H_
#define AST_STATEMENTEXPRESSION_H_

#include <memory>

#include "Block.h"
#include "Expression.h"

namespace ast {

// GNU statement-expression: ({ ... }). Value is the last expression-statement.
class StatementExpression: public Expression {
public:
    StatementExpression(translation_unit::Context context, std::unique_ptr<Block> body);

    void accept(AbstractSyntaxTreeVisitor& visitor) override;
    ExprKind exprKind() const override { return ExprKind::StatementExpression; }
    std::optional<type::Type> typeAtParseTime(const ParseEnvironment& environment) const override;
    std::optional<type::Type> valueTypeAtParseTime(const ParseEnvironment& environment) const override;

    translation_unit::Context getContext() const override;

    Block& body() { return *body_; }

    // GNU: the value is the last block item, when that item is an expression.
    Expression* valueExpression();
    const Expression* valueExpression() const;

private:
    std::optional<type::Type> resultAtParseTime(const ParseEnvironment& environment, ParseTimeQuery last) const;

    translation_unit::Context context_;
    std::unique_ptr<Block> body_;
};

} // namespace ast

#endif
