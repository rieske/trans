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

// Struct, union and enum tags share one namespace. Record and enum bodies are not scopes.
class TagTable {
public:
    Tag* lookup(const std::string& name);
    Tag* lookupInCurrentScope(const std::string& name);
    Tag& declare(const std::string& name, Tag tag);

    void enterScope();
    void leaveScope();
    // The outermost prototype of a function declarator hands its tags to the next block.
    void enterPrototype();
    void leavePrototype(bool function);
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
