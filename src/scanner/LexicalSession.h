#ifndef LEXICALSESSION_H_
#define LEXICALSESSION_H_

#include "EnumConstantRegistry.h"
#include "IdentifierTable.h"
#include "NameIntern.h"
#include "ParseTypeTable.h"
#include "TagTable.h"

#include <stack>
#include <string_view>
#include <utility>
#include <vector>

namespace scanner {

// Packed is a per-record-frame flag. Attributes are skipped as lookahead, so:
// after a struct/union token -> late_ (begin() inherits it);
// after '}' -> the open frame (spec has not reduced yet);
// after consume() -> a declarator's attribute, ignored as gcc does.
// A prefix attribute is dropped.
struct RecordPacked {
    void noteStructOrUnionToken() { afterStructOrUnion_ = true; }

    void begin() {
        stack_.push(late_);
        late_ = false;
        afterStructOrUnion_ = false;
        justCompleted_ = false;
    }

    void notePacked() {
        if (afterStructOrUnion_) {
            late_ = true;
        } else if (!justCompleted_ && !stack_.empty()) {
            stack_.top() = true;
        }
    }

    bool consume() {
        const bool value = stack_.top();
        stack_.pop();
        justCompleted_ = true;
        return value;
    }

    void abandon() {
        if (!stack_.empty()) {
            stack_.pop();
        }
        justCompleted_ = false;
        afterStructOrUnion_ = false;
    }

private:
    std::stack<bool> stack_;
    bool late_ { false };
    bool afterStructOrUnion_ { false };
    bool justCompleted_ { false };
};

// transparent_union is a typedef leftover, not a record-frame attribute.
struct PendingTransparentUnion {
    void note() { pending_ = true; }

    bool consume() {
        const bool value = pending_;
        pending_ = false;
        return value;
    }

    void discard() { pending_ = false; }

private:
    bool pending_ { false };
};

// Compound `{` hops names, parse types, enumerators, and tags. Record `{` hops
// names and parse types. Enum `{` is not a C block; enumerators stay.
// Initializer `{` hops nothing.
enum class BraceFrame { Block, Record, EnumBody, Initializer };

// Not copyable: FA holds a raw pointer to the session.
struct LexicalSession {
    NameIntern intern;
    IdentifierTable names { intern };
    ParseTypeTable types { intern };
    EnumConstantRegistry enums { intern };
    TagTable tags { intern };
    RecordPacked recordPacked;
    PendingTransparentUnion transparentUnion;

    bool isTypedef(std::string_view name) const { return names.hasTypedef(name); }
    bool isEnumerator(std::string_view name) const { return enums.contains(name); }
    bool lookupEnumerator(std::string_view name, type::IntegerConstant& value) const {
        return enums.lookup(name, value);
    }

    void enterBlock() {
        names.enterScope();
        types.enterScope();
        enums.enterScope();
        tags.enterScope();
    }
    void leaveBlock() {
        names.leaveScope();
        types.leaveScope();
        enums.leaveScope();
        tags.leaveScope();
    }
    void enterRecord() {
        names.enterScope();
        types.enterScope();
    }
    void leaveRecord() {
        names.leaveScope();
        types.leaveScope();
    }
    void enterPrototype() {
        enterBlock();
        ++openPrototypes_;
    }
    void leavePrototype(bool forBody) {
        --openPrototypes_;
        Prototype prototype { names.takeScope(), types.takeScope(), enums.takeScope(), tags.takeScope() };
        if (forBody && openPrototypes_ == 0) {
            bodyPrototype_ = std::move(prototype);
        }
    }
    void beginFunctionBody() { functionBodyNext_ = true; }
    void openBrace(BraceFrame kind) {
        braces_.push_back(kind);
        if (kind == BraceFrame::Block && std::exchange(functionBodyNext_, false)) {
            enterFunctionBody();
        } else if (kind == BraceFrame::Block) {
            enterBlock();
        } else if (kind == BraceFrame::Record) {
            enterRecord();
        } else if (kind == BraceFrame::EnumBody) {
            enums.openBody();
        }
    }
    void closeBrace() {
        if (braces_.empty()) {
            leaveBlock();
            return;
        }
        const BraceFrame kind = braces_.back();
        braces_.pop_back();
        if (kind == BraceFrame::Block) {
            leaveBlock();
        } else if (kind == BraceFrame::Record) {
            leaveRecord();
        }
    }
    bool inInitializer() const { return !braces_.empty() && braces_.back() == BraceFrame::Initializer; }
    void expectInitializerBrace() { initializerBraceNext_ = true; }
    bool takeExpectedInitializerBrace() { return std::exchange(initializerBraceNext_, false); }

    LexicalSession() {
        names.addTypedef("_Float32", type::floating());
        names.addTypedef("_Float64", type::doubleFloating());
        names.addTypedef("_Float128", type::doubleFloating());
        names.addTypedef("_Float32x", type::floating());
        names.addTypedef("_Float64x", type::doubleFloating());
    }
    LexicalSession(const LexicalSession&) = delete;
    LexicalSession& operator=(const LexicalSession&) = delete;
    LexicalSession(LexicalSession&&) = delete;
    LexicalSession& operator=(LexicalSession&&) = delete;

private:
    struct Prototype {
        IdentifierTable::Scope names;
        ParseTypeTable::Scope types;
        EnumConstantRegistry::Scope enums;
        TagTable::Scope tags;
    };

    void enterFunctionBody() {
        Prototype prototype = std::exchange(bodyPrototype_, {});
        names.enterScope(std::move(prototype.names));
        types.enterScope(std::move(prototype.types));
        enums.enterScope(std::move(prototype.enums));
        tags.enterScope(std::move(prototype.tags));
    }

    std::vector<BraceFrame> braces_;
    bool initializerBraceNext_ { false };
    Prototype bodyPrototype_;
    int openPrototypes_ { 0 };
    bool functionBodyNext_ { false };
};

} // namespace scanner

#endif // LEXICALSESSION_H_
