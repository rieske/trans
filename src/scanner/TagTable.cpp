#include "TagTable.h"

#include <utility>

namespace scanner {

Tag* TagTable::lookup(const std::string& name) {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
        if (auto it = scope->tags.find(name); it != scope->tags.end()) {
            return &it->second;
        }
    }
    return nullptr;
}

Tag* TagTable::lookupInCurrentScope(const std::string& name) {
    auto& tags = scopes_.back().tags;
    auto it = tags.find(name);
    return it == tags.end() ? nullptr : &it->second;
}

Tag& TagTable::declare(const std::string& name, Tag tag) {
    return scopes_.back().tags.insert_or_assign(name, std::move(tag)).first->second;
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

void TagTable::leavePrototype(bool function) {
    auto tags = std::move(scopes_.back().tags);
    scopes_.pop_back();
    if (function && !scopes_.back().prototype) {
        pending_ = std::move(tags);
    }
}

void TagTable::clearPending() {
    pending_.clear();
}

} // namespace scanner
