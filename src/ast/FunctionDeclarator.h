#ifndef FUNCTIONDECLARATION_H_
#define FUNCTIONDECLARATION_H_

#include <memory>
#include <utility>
#include <vector>

#include "DirectDeclarator.h"
#include "FormalArgument.h"
#include "scanner/PrototypeScope.h"

namespace ast {

using FormalArguments = std::vector<FormalArgument>;

class FunctionDeclarator: public DirectDeclarator {
public:
    FunctionDeclarator(std::unique_ptr<DirectDeclarator> declarator);
    FunctionDeclarator(std::unique_ptr<DirectDeclarator> declarator, FormalArguments formalArguments,
            bool variadic = false);

    void accept(AbstractSyntaxTreeVisitor& visitor) override;
    void visitFormalArguments(AbstractSyntaxTreeVisitor& visitor);
    void visitNestedDeclarator(AbstractSyntaxTreeVisitor& visitor);

    std::vector<std::string> parameterNames() const;
    const FormalArguments& getFormalArguments() const { return formalArguments; }
    const FunctionDeclarator* innermostFunctionDeclarator() const override;

    type::Type getFundamentalType(std::vector<Pointer> indirection, const type::Type& baseType) const override;

    void forEachArrayDeclarator(const std::function<void(ArrayDeclarator&)>& fn) override;
    bool hasArrayDeclarator() const override {
        return nested && nested->hasArrayDeclarator();
    }
    void forEachFormalArgument(const std::function<void(const FormalArgument&)>& fn) const override;

    void keepParameterScope(scanner::PrototypeScope scope) { parameterScope = std::move(scope); }
    scanner::PrototypeScope takeParameterScope() { return std::exchange(parameterScope, {}); }

private:
    // Nested direct declarator (e.g. Identifier or ParenthesizedDeclarator with pointers).
    // Required so forms like `int (*f)()` type as pointer-to-function rather than bare function.
    std::unique_ptr<DirectDeclarator> nested;
    FormalArguments formalArguments;
    bool variadic { false };
    scanner::PrototypeScope parameterScope;
};

} // namespace ast

#endif // FUNCTIONDECLARATION_H_
