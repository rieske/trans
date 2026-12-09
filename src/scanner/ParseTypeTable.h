#ifndef PARSETYPETABLE_H_
#define PARSETYPETABLE_H_

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "scanner/NameIntern.h"
#include "types/Type.h"

namespace scanner {

class ParseTypeTable {
public:
    using Scope = std::unordered_map<int, type::Type>;

    explicit ParseTypeTable(NameIntern& intern);

    void add(const std::string& name, const type::Type& type);
    std::optional<type::Type> lookup(std::string_view name) const;
    std::optional<int> bindingDepth(std::string_view name) const;
    bool containsInCurrentScope(std::string_view name) const;

    void enterScope(Scope scope = {});
    void leaveScope();
    Scope takeScope();

private:
    NameIntern& intern_;
    std::vector<Scope> scopes_ { {} };
};

} // namespace scanner

#endif
