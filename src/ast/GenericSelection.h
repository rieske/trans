#ifndef GENERICSELECTION_H_
#define GENERICSELECTION_H_

#include <memory>
#include <optional>
#include <vector>

#include "Expression.h"
#include "TypeSpecifier.h"

namespace ast {

struct GenericAssociation {
    std::optional<TypeSpecifier> typeName;
    std::unique_ptr<Expression> expression;

    bool isDefault() const { return !typeName.has_value(); }
};

class GenericSelection: public Expression {
public:
    GenericSelection(translation_unit::Context context,
            std::unique_ptr<Expression> controlling,
            std::vector<GenericAssociation> associations);

    void accept(AbstractSyntaxTreeVisitor& visitor) override;
    ExprKind exprKind() const override { return ExprKind::GenericSelection; }
    std::optional<type::Type> typeAtParseTime(const ParseEnvironment& environment) const override;
    std::optional<type::Type> valueTypeAtParseTime(const ParseEnvironment& environment) const override;

    translation_unit::Context getContext() const override;
    bool evaluateConstant(type::IntegerConstant& value) const override;

    Expression& controllingExpression() { return *controlling_; }
    std::vector<GenericAssociation>& associations() { return associations_; }

    void select(std::size_t index, symbols::AnnotationStore& store);
    bool hasSelected() const { return selectedIndex_.has_value(); }
    Expression& selectedExpression();

private:
    std::optional<type::Type> resultAtParseTime(const ParseEnvironment& environment, ParseTimeQuery selected) const;

    friend class Expression;
    translation_unit::Context context_;
    std::unique_ptr<Expression> controlling_;
    std::vector<GenericAssociation> associations_;
    std::optional<std::size_t> selectedIndex_;
    bool lval_ { false };
};

} // namespace ast

#endif // GENERICSELECTION_H_
