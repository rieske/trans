#include "ParseTypeTable.h"

#include <utility>

namespace scanner {

ParseTypeTable::ParseTypeTable(NameIntern& intern) :
        intern_ { intern } {
}

void ParseTypeTable::add(const std::string& name, const type::Type& type) {
    const int id = intern_.intern(name);
    if (id == kNoName) {
        return;
    }
    scopes_.back().insert_or_assign(id, type);
}

std::optional<type::Type> ParseTypeTable::lookup(std::string_view name) const {
    const int id = intern_.find(name);
    if (id == kNoName) {
        return std::nullopt;
    }
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto found = it->find(id);
        if (found != it->end()) {
            return found->second;
        }
    }
    return std::nullopt;
}

std::optional<int> ParseTypeTable::bindingDepth(std::string_view name) const {
    const int id = intern_.find(name);
    if (id == kNoName) {
        return std::nullopt;
    }
    for (int i = static_cast<int>(scopes_.size()) - 1; i >= 0; --i) {
        if (scopes_[static_cast<std::size_t>(i)].contains(id)) {
            return i;
        }
    }
    return std::nullopt;
}

bool ParseTypeTable::containsInCurrentScope(std::string_view name) const {
    const int id = intern_.find(name);
    if (id == kNoName) {
        return false;
    }
    return scopes_.back().contains(id);
}

void ParseTypeTable::enterScope(Scope scope) {
    scopes_.push_back(std::move(scope));
}

void ParseTypeTable::leaveScope() {
    if (scopes_.size() > 1) {
        scopes_.pop_back();
    }
}

ParseTypeTable::Scope ParseTypeTable::takeScope() {
    Scope scope = std::move(scopes_.back());
    scopes_.pop_back();
    return scope;
}

} // namespace scanner
