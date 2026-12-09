#ifndef TAGTABLE_H_
#define TAGTABLE_H_

#include <string_view>
#include <unordered_map>
#include <vector>

#include "scanner/NameIntern.h"
#include "types/Type.h"

namespace scanner {

enum class TagKind { Struct, Union, Enum };

struct Tag {
    TagKind kind;
    type::Type type;
    bool defined { false };
};

class TagTable {
public:
    using Scope = std::unordered_map<int, Tag>;

    explicit TagTable(NameIntern& intern);

    Tag* lookup(std::string_view name);
    Tag* lookupInCurrentScope(std::string_view name);
    Tag& declare(std::string_view name, TagKind kind);

    void enterScope(Scope scope = {});
    void leaveScope();
    Scope takeScope();

private:
    NameIntern& intern_;
    std::vector<Scope> scopes_ { Scope {} };
};

} // namespace scanner

#endif
