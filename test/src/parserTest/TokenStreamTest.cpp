#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include "TokenMatcher.h"

#include "parser/GrammarBuilder.h"
#include "parser/TokenStream.h"
#include "scanner/LexicalSession.h"
#include "scanner/Token.h"
#include "types/Type.h"

#include <stdexcept>
#include <string>

using namespace testing;
using namespace parser;
using namespace scanner;

namespace {

Grammar streamGrammar() {
    GrammarBuilder builder;
    builder.defineRule("<S>", {
            "id", "typedef_name", "+", "(", "{", "}", ";",
            "return", "struct", "enum", ".", "*", "const", "int", ":", ",", ")", "=",
    });
    return builder.build();
}

} // namespace

TEST(Token, defaultSymbolIdIsUnset) {
    const Token token { "id", "x", { "f", 1 } };
    ASSERT_EQ(token.symbolId, -1);
    ASSERT_EQ(tokenKindName(token), "id");
}

TEST(Token, emptyIdBecomesEndMarker) {
    const Token token { "", "", { "f", 1 } };
    ASSERT_EQ(tokenKindName(token), Token::END);
    ASSERT_TRUE(token.lexeme.empty());
    ASSERT_EQ(token.symbolId, -1);
}

TEST(Token, isAValueType) {
    const Token token { "id", "x", { "f", 1 }, 7 };
    const Token copy { token };
    ASSERT_EQ(copy.symbolId, 7);
    ASSERT_EQ(tokenKindName(copy), "id");

    Token assigned { "int", "int", { "f", 2 } };
    assigned = token;
    ASSERT_EQ(assigned.symbolId, 7);
    ASSERT_EQ(tokenKindName(assigned), "id");
    ASSERT_EQ(assigned.lexeme, "x");
}

TEST(Token, copyKeepsIdAndLexemeAfterTemporaryDies) {
    const Token copy { Token { "id", "hello", { "f", 1 }, 3 } };
    ASSERT_EQ(tokenKindName(copy), "id");
    ASSERT_EQ(copy.lexeme, "hello");
    ASSERT_EQ(copy.symbolId, 3);
}

TEST(Token, lexemeIsIndependentOfSourceString) {
    std::string lex = "abc";
    const Token token { "id", lex, { "f", 1 } };
    lex = "xyz";
    ASSERT_EQ(token.lexeme, "abc");
    ASSERT_EQ(tokenKindName(token), "id");
}

TEST(Token, classifyRemapDoesNotNeedAViewCtor) {
    const Grammar grammar = streamGrammar();
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
            { "id", "T", { "f", 1 } },
            { scanner::Token::END, scanner::Token::END, { "f", 1 } },
    };
    int i = 0;
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    const Token classified = ts.getCurrentToken();
    EXPECT_EQ(tokenKindName(classified), "typedef_name");
    EXPECT_EQ(classified.symbolId, *grammar.trySymbolId("typedef_name"));
    EXPECT_EQ(classified.lexeme, "T");
    const Token copy { classified };
    EXPECT_EQ(tokenKindName(copy), "typedef_name");
    EXPECT_EQ(copy.lexeme, "T");
}

TEST(TokenStream, usesScannerToRetrieveNextToken) {
    std::vector<scanner::Token> tokens { {"id", "variable", {"fileName", 10}}, {"+", "+", {"fileName", 50}} };
    int currentToken { 0 };
    scanner::LexicalSession session;
    const Grammar grammar = streamGrammar();
    TokenStream tokenStream { [&]() { return tokens[currentToken++]; }, session, grammar };

    ASSERT_THAT(tokenStream.getCurrentToken(), tokenMatches(Token { "id", "variable", { "fileName", 10 } }));

    ASSERT_THAT(tokenStream.nextToken(), tokenMatches(Token { "+", "+", { "fileName", 50 } }));
    ASSERT_THAT(tokenStream.getCurrentToken(), tokenMatches(Token { "+", "+", { "fileName", 50 } }));
}

TEST(TokenStream, peekDoesNotConsume) {
    std::vector<scanner::Token> tokens {
        {"(", "(", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
    };
    int currentToken { 0 };
    scanner::LexicalSession session;
    const Grammar grammar = streamGrammar();
    TokenStream tokenStream { [&]() { return tokens[currentToken++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(tokenStream.getCurrentToken()), "(");
    ASSERT_EQ(tokenKindName(tokenStream.peek()), "{");
    ASSERT_EQ(tokenKindName(tokenStream.getCurrentToken()), "(");
    ASSERT_EQ(tokenKindName(tokenStream.peek()), "{");
    ASSERT_EQ(tokenKindName(tokenStream.nextToken()), "{");
    ASSERT_EQ(tokenKindName(tokenStream.getCurrentToken()), "{");
}

TEST(TokenStream, takeRawDoesNotEnterOrLeaveBlock) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    session.enterBlock();
    session.names.addIdentifierShadow("T");
    std::vector<scanner::Token> tokens {
        {"{", "{", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {"}", "}", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(ts.takeRaw()), "{");
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
    ASSERT_EQ(ts.takeRaw().lexeme, "T");
    ASSERT_EQ(tokenKindName(ts.takeRaw()), "}");
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
}

TEST(TokenStream, takeRawConsumesPeekedLookahead) {
    std::vector<scanner::Token> tokens {
        {"(", "(", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
    };
    int i = 0;
    scanner::LexicalSession session;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "(");
    ASSERT_EQ(tokenKindName(ts.peek()), "{");
    ASSERT_EQ(tokenKindName(ts.takeRaw()), "(");
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "{");
}

TEST(TokenStream, reclassifiesTypedefNameInExpressionContext) {
    // After return, a typedef spelling is an identifier (expression).
    scanner::LexicalSession session;
    session.names.addTypedef("size_t", type::unsignedLong());
    std::vector<scanner::Token> tokens {
        {"return", "return", {"f", 1}},
        {"typedef_name", "size_t", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "return");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "size_t");
}

TEST(TokenStream, keepsTypedefNameInTypePosition) {
    scanner::LexicalSession session;
    session.names.addTypedef("size_t", type::unsignedLong());
    std::vector<scanner::Token> tokens {
        {"typedef_name", "size_t", {"f", 1}},
        {"id", "x", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "typedef_name");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id"); // after typedef_name -> AsIdentifier
}

TEST(TokenStream, forcesIdWhenIdentifierShadow) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    session.enterBlock();
    session.names.addIdentifierShadow("T");
    std::vector<scanner::Token> tokens {
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
}

TEST(TokenStream, tagAfterStructIsIdentifier) {
    scanner::LexicalSession session;
    session.names.addTypedef("S", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"struct", "struct", {"f", 1}},
        {"typedef_name", "S", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "struct");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
}

TEST(TokenStream, memberAfterDotIsIdentifier) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {".", ".", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), ".");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
}

TEST(TokenStream, declaratorAfterStarIsIdentifier) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"typedef_name", "T", {"f", 1}},
        {"*", "*", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "typedef_name");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "*");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
}

TEST(TokenStream, braceScopePopsIdentifierShadow) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"{", "{", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {"}", "}", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "{");
    // nextToken('{') opens a shadow scope; add the shadow on that frame.
    ts.nextToken();
    session.names.addIdentifierShadow("T");
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id"); // shadowed inside brace
    ASSERT_EQ(tokenKindName(ts.nextToken()), "}");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "typedef_name"); // shadow popped
}

TEST(TokenStream, promotesIdToTypedefNameInTypePosition) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"id", "T", {"f", 1}},
        {"id", "x", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "typedef_name");
}

TEST(TokenStream, constKeepsTypedefName) {
    // Qualifiers keep type context: const foo_t x keeps foo_t as typedef_name.
    scanner::LexicalSession session;
    session.names.addTypedef("foo_t", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"const", "const", {"f", 1}},
        {"typedef_name", "foo_t", {"f", 1}},
        {"id", "x", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "const");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "typedef_name");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "foo_t");
}

TEST(TokenStream, afterPrimitiveTypeSpecDeclaratorIsIdentifier) {
    // After int/char/..., the next spelling is a declarator name (`int T`), not a type.
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"int", "int", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "int");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "T");
}

TEST(TokenStream, afterConstThenPrimitiveDeclaratorIsIdentifier) {
    // const int T: qualifier keeps type, then int forces declarator context.
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"const", "const", {"f", 1}},
        {"int", "int", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "const");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "int");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "T");
}

TEST(TokenStream, colonDoesNotForceTypeRestart) {
    // ':' is intentionally omitted from AsType restart (label/case vs ternary).
    // After a primary (AsIdentifier), keep context: typedef spelling stays id.
    scanner::LexicalSession session;
    session.names.addTypedef("size_t", type::unsignedLong());
    std::vector<scanner::Token> tokens {
        {"return", "return", {"f", 1}},
        {"typedef_name", "size_t", {"f", 1}},
        {":", ":", {"f", 1}},
        {"typedef_name", "size_t", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "return");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id"); // expression after return
    ASSERT_EQ(tokenKindName(ts.nextToken()), ":");
    // After ':', context kept (AsIdentifier) so next typedef spelling is id.
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
}

TEST(TokenStream, commaRestartsTypePositionForTypedefName) {
    // Product: ',' is AsType restart so multi-param type lists work
    // (`void f(int a, size_t b)` keeps size_t as typedef_name after comma).
    scanner::LexicalSession session;
    session.names.addTypedef("size_t", type::unsignedLong());
    std::vector<scanner::Token> tokens {
        {"int", "int", {"f", 1}},
        {"id", "a", {"f", 1}},
        {",", ",", {"f", 1}},
        {"typedef_name", "size_t", {"f", 1}},
        {"id", "b", {"f", 1}},
        {")", ")", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "int");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "id");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "a");
    ASSERT_EQ(tokenKindName(ts.nextToken()), ",");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "typedef_name");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "size_t");
}

TEST(TokenStream, functionBodyBraceAdoptsTheParameterShadow) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    session.enterPrototype();
    session.names.addIdentifierShadow("T");
    session.leavePrototype(true);
    session.beginFunctionBody();
    std::vector<scanner::Token> tokens {
        {"{", "{", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {"}", "}", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "{");
    ts.nextToken();
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id"); // shadowed
    ASSERT_EQ(tokenKindName(ts.nextToken()), "}");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "typedef_name"); // pop restores type
}

TEST(TokenStream, blockBraceWithoutAFunctionHeadKeepsTheTypedef) {
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    session.enterPrototype();
    session.names.addIdentifierShadow("T");
    session.leavePrototype(true);
    std::vector<scanner::Token> tokens {
        {"{", "{", {"f", 1}},
        {"typedef_name", "T", {"f", 1}},
        {"id", "x", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "{");
    ts.nextToken();
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "typedef_name");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "T");
}

TEST(TokenStream, braceScopePopsParseType) {
    scanner::LexicalSession session;
    session.types.add("x", type::signedInteger());
    std::vector<scanner::Token> tokens {
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "{");
    ts.nextToken();
    session.types.add("x", type::signedCharacter());
    auto inner = session.types.lookup("x");
    ASSERT_TRUE(inner.has_value());
    EXPECT_TRUE(inner->equivalentTo(type::signedCharacter()));
    ts.nextToken();
    auto outer = session.types.lookup("x");
    ASSERT_TRUE(outer.has_value());
    EXPECT_TRUE(outer->equivalentTo(type::signedInteger()));
}

TEST(TokenStream, enumBracesDoNotEnterOrLeaveBlock) {
    scanner::LexicalSession session;
    session.enums.add("A", type::fromHostLong(1));
    std::vector<scanner::Token> tokens {
        {"enum", "enum", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "enum");
    ts.nextToken();
    ts.nextToken();
    session.enums.add("B", type::fromHostLong(2));
    ts.nextToken();
    EXPECT_TRUE(session.isEnumerator("A"));
    EXPECT_TRUE(session.isEnumerator("B"));
}

TEST(TokenStream, taggedEnumBracesDoNotEnterOrLeaveBlock) {
    scanner::LexicalSession session;
    std::vector<scanner::Token> tokens {
        {"enum", "enum", {"f", 1}},
        {"id", "E", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "enum");
    ts.nextToken();
    ts.nextToken();
    ts.nextToken();
    session.enums.add("A", type::fromHostLong(1));
    ts.nextToken();
    EXPECT_TRUE(session.isEnumerator("A"));
}

TEST(TokenStream, initializerBracesDoNotScopeTags) {
    scanner::LexicalSession session;
    std::vector<scanner::Token> tokens {
        {"=", "=", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
        {"}", "}", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ts.nextToken();
    ts.nextToken();
    ts.nextToken();
    session.tags.declare("T", TagKind::Struct);
    ts.nextToken();
    ts.nextToken();
    EXPECT_NE(session.tags.lookupInCurrentScope("T"), nullptr);
}

TEST(TokenStream, statementExpressionInAnInitializerScopesTags) {
    scanner::LexicalSession session;
    std::vector<scanner::Token> tokens {
        {"=", "=", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"(", "(", {"f", 1}},
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
        {")", ")", {"f", 1}},
        {"}", "}", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    ts.nextToken();
    ts.nextToken();
    ts.nextToken();
    ts.nextToken();
    session.tags.declare("T", TagKind::Struct);
    ts.nextToken();
    EXPECT_EQ(session.tags.lookup("T"), nullptr);
}

TEST(TokenStream, compoundLiteralBraceDoesNotScopeTags) {
    scanner::LexicalSession session;
    std::vector<scanner::Token> tokens {
        {"{", "{", {"f", 1}},
        {"}", "}", {"f", 1}},
        {";", ";", {"f", 1}},
    };
    int i = 0;
    const Grammar grammar = streamGrammar();
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };
    session.expectInitializerBrace();
    ts.nextToken();
    session.tags.declare("T", TagKind::Struct);
    ts.nextToken();
    EXPECT_NE(session.tags.lookupInCurrentScope("T"), nullptr);
}

TEST(TokenStream, consumeMovesCurrentAndAdvances) {
    const Grammar grammar = streamGrammar();
    std::vector<scanner::Token> tokens {
            { "id", "variable", { "f", 1 } },
            { "+", "+", { "f", 1 } },
    };
    int i = 0;
    scanner::LexicalSession session;
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
    const Token taken = ts.consume();
    EXPECT_EQ(tokenKindName(taken), "id");
    EXPECT_EQ(taken.lexeme, "variable");
    EXPECT_EQ(taken.symbolId, *grammar.trySymbolId("id"));
    EXPECT_EQ(tokenKindName(ts.getCurrentToken()), "+");
    EXPECT_EQ(ts.getCurrentToken().lexeme, "+");
}

TEST(TokenStream, stampsCurrentTokenFromGrammar) {
    const Grammar grammar = streamGrammar();
    std::vector<scanner::Token> tokens { { "id", "variable", { "f", 1 } } };
    int i = 0;
    scanner::LexicalSession session;
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
    ASSERT_EQ(ts.getCurrentToken().symbolId, *grammar.trySymbolId("id"));
}

TEST(TokenStream, peekDoesNotClassifyLookahead) {
    const Grammar grammar = streamGrammar();
    scanner::LexicalSession session;
    session.names.addTypedef("num", type::signedInteger());
    std::vector<scanner::Token> tokens {
        { "id", "add", { "f", 1 } },
        { "(", "(", { "f", 1 } },
        { "typedef_name", "num", { "f", 1 } },
        { "id", "a", { "f", 1 } },
        { ")", ")", { "f", 1 } },
    };
    int i = 0;
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
    ASSERT_EQ(tokenKindName(ts.nextToken()), "(");
    ASSERT_EQ(tokenKindName(ts.peek()), "typedef_name");
    ASSERT_EQ(ts.peek().symbolId, -1);
    ASSERT_EQ(tokenKindName(ts.nextToken()), "typedef_name");
    ASSERT_EQ(ts.getCurrentToken().lexeme, "num");
    ASSERT_EQ(ts.getCurrentToken().symbolId, *grammar.trySymbolId("typedef_name"));
}

TEST(TokenStream, peekLeavesLookaheadUnstamped) {
    const Grammar grammar = streamGrammar();
    std::vector<scanner::Token> tokens {
        { "(", "(", { "f", 1 } },
        { "{", "{", { "f", 1 } },
    };
    int i = 0;
    scanner::LexicalSession session;
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(ts.getCurrentToken().symbolId, *grammar.trySymbolId("("));
    ASSERT_EQ(tokenKindName(ts.peek()), "{");
    ASSERT_EQ(ts.peek().symbolId, -1);
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "(");
    ASSERT_EQ(ts.nextToken().symbolId, *grammar.trySymbolId("{"));
}

TEST(TokenStream, rejectsUnknownTerminal) {
    const Grammar grammar = streamGrammar();
    std::vector<scanner::Token> tokens { { "unknown_tok", "x", { "f", 1 } } };
    int i = 0;
    scanner::LexicalSession session;
    EXPECT_THROW(
            (TokenStream { [&]() { return tokens[i++]; }, session, grammar }),
            std::logic_error);
}

TEST(TokenStream, revisionBumpReclassifiesCurrentWithoutAdvance) {
    const Grammar grammar = streamGrammar();
    scanner::LexicalSession session;
    session.names.addTypedef("T", type::signedInteger());
    std::vector<scanner::Token> tokens { { "typedef_name", "T", { "f", 1 } } };
    int i = 0;
    TokenStream ts { [&]() { return tokens[i++]; }, session, grammar };

    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "typedef_name");
    ASSERT_EQ(ts.getCurrentToken().symbolId, *grammar.trySymbolId("typedef_name"));
    session.names.addIdentifierShadow("T");
    ASSERT_EQ(tokenKindName(ts.getCurrentToken()), "id");
    ASSERT_EQ(ts.getCurrentToken().symbolId, *grammar.trySymbolId("id"));
}

