#include "TagTable.h"

#include <utility>

namespace scanner {

TagTable::TagTable(NameIntern& intern) :
        intern_ { intern } {
}

Tag* TagTable::lookup(std::string_view name) {
    const int id = intern_.find(name);
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        if (auto it = scope->find(id); it != scope->end()) {
            return &it->second;
        }
    }
    return nullptr;
}

Tag* TagTable::lookupInCurrentScope(std::string_view name) {
    auto& tags = scopes_.back();
    auto it = tags.find(intern_.find(name));
    return it == tags.end() ? nullptr : &it->second;
}

Tag& TagTable::declare(std::string_view name, TagKind kind) {
    type::Type incomplete = kind == TagKind::Enum ? type::incompleteEnum() : type::incompleteRecord(kind == TagKind::Union);
    return scopes_.back().insert_or_assign(intern_.intern(name), Tag { kind, std::move(incomplete) }).first->second;
}

void TagTable::enterScope(Scope scope) {
    scopes_.push_back(std::move(scope));
}

void TagTable::leaveScope() {
    if (scopes_.size() > 1) {
        scopes_.pop_back();
    }
}

TagTable::Scope TagTable::takeScope() {
    Scope scope = std::move(scopes_.back());
    scopes_.pop_back();
    return scope;
}

} // namespace scanner
