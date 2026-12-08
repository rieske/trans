#ifndef TAGTABLE_H_
#define TAGTABLE_H_

#include <map>
#include <string>
#include <vector>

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
    Tag* lookup(const std::string& name);
    Tag* lookupInCurrentScope(const std::string& name);
    Tag& declare(const std::string& name, Tag tag);

    void enterScope();
    void leaveScope();
    void enterPrototype();
    void leavePrototype(bool forBody);
    void clearPending();

private:
    struct Scope {
        std::map<std::string, Tag> tags;
        bool prototype { false };
    };

    std::vector<Scope> scopes_ { Scope {} };
    std::map<std::string, Tag> pending_;
};

} // namespace scanner

#endif
