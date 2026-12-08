#include "TypeSpecifier.h"

#include "AbstractSyntaxTreeVisitor.h"
#include "Declarator.h"
#include "Expression.h"
#include "ParseEnvironment.h"
#include "VlaExpressionTable.h"
#include "types/TypeIce.h"

#include <limits>
#include <stdexcept>
#include <vector>

namespace ast {

TypeSpecifier::TypeSpecifier(type::Type type, std::string name, translation_unit::Context context,
        bool definesRecord) :
        name { std::move(name) },
        context_ { std::move(context) },
        type { std::move(type) },
        definesRecord_ { definesRecord }
{
}

TypeSpecifier::TypeSpecifier(std::unique_ptr<Expression> typeofOperand,
        translation_unit::Context context) :
        context_ { std::move(context) },
        typeofOperand_ { std::move(typeofOperand) }
{
}

TypeSpecifier::~TypeSpecifier() = default;
TypeSpecifier::TypeSpecifier(TypeSpecifier&&) noexcept = default;

const std::string& TypeSpecifier::getName() const {
    return name;
}

const translation_unit::Context& TypeSpecifier::getContext() const {
    return context_;
}

bool TypeSpecifier::hasType() const {
    return type.has_value();
}

const type::Type& TypeSpecifier::getType() const {
    if (!type) {
        throw std::runtime_error { "type specifier type is not set" };
    }
    return *type;
}

void TypeSpecifier::dropSpelling() {
    name.clear();
}

void TypeSpecifier::applyDeclarator() {
    if (!deferredDeclarator_ || !type) {
        return;
    }
    type = deferredDeclarator_->getFundamentalType(*type);
    deferredDeclarator_.reset();
}

void TypeSpecifier::deferAbstractDeclarator(std::unique_ptr<Declarator> declarator) {
    deferredDeclarator_ = std::move(declarator);
    if (!typeofOperand_ && type) {
        name.clear();
        applyDeclarator();
    }
}

void TypeSpecifier::resolveTypeof(AbstractSyntaxTreeVisitor& visitor) {
    if (parseTypedOperand_) {
        parseTypedOperand_->accept(visitor);
        if (parseTypedOperand_->hasExpressionType()
                && !parseTypedOperand_->expressionType().sameQualifiedType(*operandTypeAtParseTime_)) {
            type::ice(("typeof operand has type " + operandTypeAtParseTime_->to_string()
                    + " at parse time but " + parseTypedOperand_->expressionType().to_string()
                    + " in semantic analysis").c_str());
        }
        parseTypedOperand_.reset();
    }
    if (typeofOperand_) {
        typeofOperand_->accept(visitor);
        if (typeofOperand_->hasExpressionType()) {
            type = typeofOperand_->expressionType();
        }
        typeofOperand_.reset();
    }
    applyDeclarator();
}

bool TypeSpecifier::needsSemanticResolve() const {
    return typeofOperand_ != nullptr || !type;
}

void TypeSpecifier::dropTypedOperand() {
    parseTypedOperand_.reset();
}

void TypeSpecifier::takeTypedOperand(TypeSpecifier& other) {
    parseTypedOperand_ = std::move(other.parseTypedOperand_);
    operandTypeAtParseTime_ = std::move(other.operandTypeAtParseTime_);
}

bool TypeSpecifier::resolveTypeofAtParseTime(const ParseEnvironment& environment) {
    auto parsed = typeAtParseTime(environment);
    if (!parsed) {
        return false;
    }
    type = std::move(*parsed);
    if (typeofOperand_) {
        operandTypeAtParseTime_ = environment.typeOf(*typeofOperand_);
        parseTypedOperand_ = std::move(typeofOperand_);
    }
    deferredDeclarator_.reset();
    return true;
}

std::optional<type::Type> TypeSpecifier::typeAtParseTime(const ParseEnvironment& environment) const {
    if (type) {
        return *type;
    }
    if (!typeofOperand_) {
        return std::nullopt;
    }
    auto parsed = environment.typeOf(*typeofOperand_);
    if (!parsed) {
        return std::nullopt;
    }
    if (deferredDeclarator_) {
        return deferredDeclarator_->getFundamentalType(*parsed);
    }
    return *parsed;
}

type::Type foldConstantArrayBounds(const type::Type& t, const VlaExpressionTable& exprs) {
    if (!t.isArray()) {
        return t;
    }
    const type::Type elem = foldConstantArrayBounds(t.getElementType(), exprs);
    const type::Type result = [&] {
        if (t.isVariableArray()) {
            auto bound = exprs.lookup(t.vlaBound().get());
            long n = 0;
            if (bound && bound->foldToHostLong(n) && n >= 0
                    && n <= static_cast<long>(std::numeric_limits<int>::max())) {
                return type::array(elem, static_cast<int>(n));
            }
            return type::variableArray(elem, t.vlaBound());
        }
        if (t.isIncompleteArray()) {
            return type::incompleteArray(elem);
        }
        return type::array(elem, t.getArraySize());
    }();
    return result.withQualifiers(t.topLevelQualifiers());
}

void TypeSpecifier::setEnumerators(std::vector<Enumerator> enumerators) {
    enumerators_ = std::move(enumerators);
}

const std::vector<Enumerator>& TypeSpecifier::enumerators() const {
    return enumerators_;
}

bool TypeSpecifier::definesRecord() const {
    return definesRecord_;
}

void TypeSpecifier::markTagReference() {
    tagReference_ = true;
}

bool TypeSpecifier::isTagReference() const {
    return tagReference_;
}

void TypeSpecifier::refoldConstantArrayBounds(const VlaExpressionTable& exprs) {
    if (type) {
        type = foldConstantArrayBounds(*type, exprs);
    }
}

} // namespace ast
