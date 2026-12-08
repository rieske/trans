#include "TagTable.h"

#include <utility>

namespace scanner {

TagTable::TagTable(NameIntern& intern) :
        intern_ { intern } {
}

Tag* TagTable::lookup(std::string_view name) {
    const int id = intern_.find(name);
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        if (auto it = scope->tags.find(id); it != scope->tags.end()) {
            return &it->second;
        }
    }
    return nullptr;
}

Tag* TagTable::lookupInCurrentScope(std::string_view name) {
    auto& tags = scopes_.back().tags;
    auto it = tags.find(intern_.find(name));
    return it == tags.end() ? nullptr : &it->second;
}

Tag& TagTable::declare(std::string_view name, TagKind kind) {
    type::Type incomplete = kind == TagKind::Enum ? type::incompleteEnum() : type::incompleteRecord(kind == TagKind::Union);
    return scopes_.back().tags.insert_or_assign(intern_.intern(name), Tag { kind, std::move(incomplete) }).first->second;
}

void TagTable::enterScope() {
    scopes_.push_back({ std::move(pending_), false });
    pending_.clear();
}

void TagTable::leaveScope() {
    if (scopes_.size() > 1) {
        scopes_.pop_back();
    }
}

void TagTable::enterPrototype() {
    scopes_.push_back({ {}, true });
}

void TagTable::leavePrototype(bool forBody) {
    auto tags = std::move(scopes_.back().tags);
    scopes_.pop_back();
    if (forBody && !scopes_.back().prototype) {
        pending_ = std::move(tags);
    }
}

void TagTable::clearPending() {
    pending_.clear();
}

} // namespace scanner
