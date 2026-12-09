#include "EnumConstantRegistry.h"

namespace scanner {

EnumConstantRegistry::EnumConstantRegistry(NameIntern& intern) :
        intern_ { intern } {
}

void EnumConstantRegistry::add(const std::string& name, type::IntegerConstant value) {
    const int id = intern_.intern(name);
    if (id == kNoName) {
        return;
    }
    scopes_.back().insert_or_assign(id, std::move(value));
}

bool EnumConstantRegistry::lookup(std::string_view name, type::IntegerConstant& value) const {
    const int id = intern_.find(name);
    if (id == kNoName) {
        return false;
    }
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto found = it->find(id);
        if (found != it->end()) {
            value = found->second;
            return true;
        }
    }
    return false;
}

std::optional<int> EnumConstantRegistry::bindingDepth(std::string_view name) const {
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

bool EnumConstantRegistry::contains(std::string_view name) const {
    type::IntegerConstant unused;
    return lookup(name, unused);
}

bool EnumConstantRegistry::containsInCurrentScope(std::string_view name) const {
    const int id = intern_.find(name);
    if (id == kNoName) {
        return false;
    }
    return scopes_.back().find(id) != scopes_.back().end();
}

void EnumConstantRegistry::enterScope(Scope scope) {
    scopes_.push_back(std::move(scope));
}

void EnumConstantRegistry::leaveScope() {
    if (scopes_.size() > 1) {
        scopes_.pop_back();
    }
}

EnumConstantRegistry::Scope EnumConstantRegistry::takeScope() {
    Scope scope = std::move(scopes_.back());
    scopes_.pop_back();
    return scope;
}

void EnumConstantRegistry::openBody() {
    bodies_.emplace_back();
}

std::optional<type::IntegerConstant> EnumConstantRegistry::nextInCurrentBody() const {
    if (bodies_.empty()) {
        return std::nullopt;
    }
    return bodies_.back().next;
}

void EnumConstantRegistry::recordInCurrentBody(std::string name, type::IntegerConstant value) {
    if (bodies_.empty()) {
        return;
    }
    OpenEnumBody& body = bodies_.back();
    const type::SignedBits v = type::saturatedSignedValue(value);
    if (!body.hasRange) {
        body.hasRange = true;
        body.min = v;
        body.max = v;
    } else {
        if (v < body.min) {
            body.min = v;
        }
        if (v > body.max) {
            body.max = v;
        }
    }
    body.next = type::nextEnumerator(value);
    body.enumerators.emplace_back(std::move(name), std::move(value));
}

ClosedEnumBody EnumConstantRegistry::closeBody() {
    if (bodies_.empty()) {
        return {};
    }
    OpenEnumBody& body = bodies_.back();
    ClosedEnumBody closed;
    if (body.hasRange) {
        closed.underlying = type::enumUnderlyingType(body.min, body.max);
    }
    const type::Type constantType =
            type::fitsInt(body.min) && type::fitsInt(body.max) ? type::signedInteger() : closed.underlying;
    for (auto& [name, value] : body.enumerators) {
        value = type::convert(value, constantType);
        add(name, value);
    }
    closed.enumerators = std::move(body.enumerators);
    bodies_.pop_back();
    return closed;
}

} // namespace scanner
