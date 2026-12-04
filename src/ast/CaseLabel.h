#ifndef CASELABEL_H_
#define CASELABEL_H_

#include <memory>

#include "symbols/AnnotationStore.h"
#include "symbols/LabelEntry.h"
#include "ast/Expression.h"
#include "ast/Statement.h"

namespace ast {

class CaseLabel: public Statement {
public:
    CaseLabel(std::unique_ptr<Expression> caseExpression, std::unique_ptr<Statement> statement);

    void accept(AbstractSyntaxTreeVisitor& visitor) override;

    void setLabel(symbols::AnnotationStore& store, symbols::LabelEntry label);
    symbols::LabelEntry* getLabel(symbols::AnnotationStore& store) const;

    void setCaseValue(const type::IntegerConstant& value);
    const type::IntegerConstant& getCaseValue() const;

    std::unique_ptr<Expression> caseExpression;
    std::unique_ptr<Statement> statement;

private:
    type::IntegerConstant caseValue;
};

} // namespace ast

#endif // CASELABEL_H_
