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
    explicit TagTable(NameIntern& intern);

    Tag* lookup(std::string_view name);
    Tag* lookupInCurrentScope(std::string_view name);
    Tag& declare(std::string_view name, TagKind kind);

    void enterScope();
    void leaveScope();
    void enterPrototype();
    void leavePrototype(bool forBody);
    void clearPending();

private:
    struct Scope {
        std::unordered_map<int, Tag> tags;
        bool prototype { false };
    };

    NameIntern& intern_;
    std::vector<Scope> scopes_ { Scope {} };
    std::unordered_map<int, Tag> pending_;
};

} // namespace scanner

#endif
