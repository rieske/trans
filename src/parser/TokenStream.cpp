#include "TokenStream.h"

#include "parser/Grammar.h"
#include "scanner/LexicalSession.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace parser {

namespace {

// Closed transition membership: after consuming this token id, next name is
// AsType / AsIdentifier, or keep current role (nullopt). Extend via these
// tables only - do not add one-off previous-token specials in nextToken.

// Keywords, unaries (except '*'), assigns/relops, primaries that put the next
// name in expression position. Extend this table only - keep roleAfter closed.
constexpr std::string_view kExpressionCues[] = {
        "return", "else", "goto", "sizeof", "case",
        "++", "--", "+", "-", "&", "!", "~",
        "=", "+=", "-=", "*=", "/=", "%=",
        "<<=", ">>=", "&=", "^=", "|=",
        "==", "!=", "<", ">", "<=", ">=",
        "<<", ">>", "/", "%", "^", "|",
        "&&", "||", "?", "[",
        "id", "int_const", "char_const", "float_const", "string", "enumeration_const",
};

constexpr std::string_view kIdentifierRoles[] = {
        "struct", "union", "enum", ".", "->", "*", "typedef_name",
        "int", "char", "void", "short", "long", "signed", "unsigned",
        "float", "double",
};

// Restart type position. Intentionally omits ':' (label/case vs ternary).
// ',' prefers type-list / multi-declarator type reuse (`void f(int a, size_t b)`)
// over multi-declarator object lists that reuse a typedef spelling as a name
// without a shadow (`int a, T` in an inner scope). Shadows cover the common
// object case; a full type-vs-expression lattice is out of product scope.
constexpr std::string_view kTypeRestarts[] = {
        ";", "{", "}", ")", "]", "(", ",",
};

} // namespace

TokenStream::SpecifierLookahead::Op TokenStream::SpecifierLookahead::consume(const scanner::Token& token,
        bool inInitializer, bool initializerExpected) {
    const bool afterAssign = afterAssign_;
    const bool afterBraceOrComma = afterBraceOrComma_;
    afterAssign_ = token.lexeme == "=";
    afterBraceOrComma_ = token.lexeme == "{" || token.lexeme == ",";
    if (token.cls == scanner::TokenClass::Lexeme && token.lexeme == "enum") {
        state_ = State::AfterEnum;
        return Op::None;
    }
    if (token.cls == scanner::TokenClass::Lexeme
            && (token.lexeme == "struct" || token.lexeme == "union")) {
        state_ = State::AfterRecord;
        return Op::None;
    }
    if (token.lexeme == "{") {
        Op op = initializerExpected || afterAssign || (inInitializer && afterBraceOrComma) ? Op::OpenInitializer : Op::OpenBlock;
        if (state_ == State::AfterEnum || state_ == State::AfterEnumTag) {
            op = Op::OpenEnumBody;
        } else if (state_ == State::AfterRecord || state_ == State::AfterRecordTag) {
            op = Op::OpenRecord;
        }
        state_ = State::None;
        return op;
    }
    if (token.lexeme == "}") {
        return Op::Close;
    }
    if (token.lexeme == ";") {
        state_ = State::None;
        return Op::EndDeclarators;
    }
    if (state_ == State::AfterEnum && token.cls == scanner::TokenClass::Id) {
        state_ = State::AfterEnumTag;
        return Op::None;
    }
    if (state_ == State::AfterRecord && token.cls == scanner::TokenClass::Id) {
        state_ = State::AfterRecordTag;
        return Op::None;
    }
    state_ = State::None;
    return Op::None;
}

TokenStream::TokenStream(std::function<scanner::Token()> scan, scanner::LexicalSession& session,
        const Grammar& grammar) :
    scan { std::move(scan) },
    session_ { session },
    grammar_ { grammar },
    current_ { scanner::Token::END, scanner::Token::END, translation_unit::Context { "", 0 } }
{
    indexRoles();
    current_ = this->scan();
    classifyAndStamp(current_);
    classifiedRevision_ = session.names.revision();
}

void TokenStream::indexRoles() {
    const int endId = grammar_.getEndSymbol();
    const std::size_t size = endId < 0 ? 0 : static_cast<std::size_t>(endId) + 1;
    roleAfterId_.assign(size, std::nullopt);
    auto setRole = [&](std::string_view name, LexIdContext role) {
        if (const auto id = grammar_.trySymbolId(name)) {
            if (*id >= 0 && static_cast<std::size_t>(*id) < roleAfterId_.size()) {
                roleAfterId_[static_cast<std::size_t>(*id)] = role;
            }
        }
    };
    for (std::string_view cue : kExpressionCues) {
        setRole(cue, LexIdContext::AsIdentifier);
    }
    for (std::string_view name : kIdentifierRoles) {
        setRole(name, LexIdContext::AsIdentifier);
    }
    for (std::string_view name : kTypeRestarts) {
        setRole(name, LexIdContext::AsType);
    }
    idId_ = grammar_.trySymbolId("id").value_or(-1);
    typedefNameId_ = grammar_.trySymbolId("typedef_name").value_or(-1);
    stringId_ = grammar_.trySymbolId("string").value_or(-1);
    intConstId_ = grammar_.trySymbolId("int_const").value_or(-1);
    floatConstId_ = grammar_.trySymbolId("float_const").value_or(-1);
    charConstId_ = grammar_.trySymbolId("char_const").value_or(-1);
    endId_ = grammar_.getEndSymbol();
}

// Transitions use the reclassified token id so shadows and type promotions
// feed roleAfter (not the raw FA id).
void TokenStream::advanceIdContext(const scanner::Token& token) {
    const int id = token.symbolId;
    if (id >= 0 && static_cast<std::size_t>(id) < roleAfterId_.size()) {
        if (const auto next = roleAfterId_[static_cast<std::size_t>(id)]) {
            idContext_ = *next;
        }
    }
}

void TokenStream::setIdContext(LexIdContext context) {
    idContext_ = context;
    refreshCurrent();
}

void TokenStream::classifyAndStamp(scanner::Token& token) const {
    if (token.cls == scanner::TokenClass::Id || token.cls == scanner::TokenClass::TypedefName) {
        if (idContext_ == LexIdContext::AsIdentifier
                || session_.names.isIdentifierShadow(token.lexeme)
                || !session_.isTypedef(token.lexeme)) {
            if (idId_ < 0) {
                throw std::logic_error { "TokenStream: not a grammar terminal: id" };
            }
            token.cls = scanner::TokenClass::Id;
            token.symbolId = idId_;
        } else {
            if (typedefNameId_ < 0) {
                throw std::logic_error { "TokenStream: not a grammar terminal: typedef_name" };
            }
            token.cls = scanner::TokenClass::TypedefName;
            token.symbolId = typedefNameId_;
        }
        return;
    }
    int stamped = -1;
    switch (token.cls) {
    case scanner::TokenClass::String:
        stamped = stringId_;
        break;
    case scanner::TokenClass::IntConst:
        stamped = intConstId_;
        break;
    case scanner::TokenClass::FloatConst:
        stamped = floatConstId_;
        break;
    case scanner::TokenClass::CharConst:
        stamped = charConstId_;
        break;
    case scanner::TokenClass::End:
        stamped = endId_;
        break;
    case scanner::TokenClass::Lexeme: {
        const auto symbolId = grammar_.trySymbolId(token.lexeme);
        if (!symbolId) {
            throw std::logic_error { "TokenStream: not a grammar terminal: " + token.lexeme };
        }
        token.symbolId = *symbolId;
        return;
    }
    default:
        break;
    }
    if (stamped < 0) {
        throw std::logic_error { "TokenStream: not a grammar terminal" };
    }
    token.symbolId = stamped;
}

void TokenStream::refreshCurrent() const {
    classifyAndStamp(current_);
    classifiedRevision_ = session_.names.revision();
}

void TokenStream::installNext() {
    if (lookahead_) {
        current_ = std::move(*lookahead_);
        lookahead_.reset();
    } else {
        current_ = scan();
    }
    classifyAndStamp(current_);
    classifiedRevision_ = session_.names.revision();
}

const scanner::Token& TokenStream::getCurrentToken() const {
    if (classifiedRevision_ != session_.names.revision()) {
        refreshCurrent();
    }
    return current_;
}

const scanner::Token& TokenStream::peek() {
    if (!lookahead_) {
        lookahead_.emplace(scan());
    }
    return *lookahead_;
}

scanner::Token TokenStream::takeCurrent() {
    (void)getCurrentToken();
    return std::move(current_);
}

scanner::Token TokenStream::takeRaw() {
    scanner::Token taken = takeCurrent();
    installNext();
    return taken;
}

scanner::Token TokenStream::consume() {
    scanner::Token taken = takeCurrent();
    advanceIdContext(taken);
    switch (specifier_.consume(taken, session_.inInitializer(), session_.takeExpectedInitializerBrace())) {
    case SpecifierLookahead::Op::OpenBlock:
        session_.openBrace(scanner::BraceFrame::Block);
        break;
    case SpecifierLookahead::Op::OpenInitializer:
        session_.openBrace(scanner::BraceFrame::Initializer);
        break;
    case SpecifierLookahead::Op::OpenRecord:
        session_.openBrace(scanner::BraceFrame::Record);
        break;
    case SpecifierLookahead::Op::OpenEnumBody:
        session_.openBrace(scanner::BraceFrame::EnumBody);
        break;
    case SpecifierLookahead::Op::Close:
        session_.closeBrace();
        break;
    case SpecifierLookahead::Op::EndDeclarators:
        session_.endDeclarators();
        break;
    case SpecifierLookahead::Op::None:
        break;
    }
    installNext();
    return taken;
}

const scanner::Token& TokenStream::nextToken() {
    consume();
    return getCurrentToken();
}

} // namespace parser
