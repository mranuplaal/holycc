#include "holycc/lexer.hpp"
#include "test_framework.hpp"

int run_lexer_tests() {
    {
        holycc::Diagnostics diagnostics;
        holycc::Lexer lexer("I64 x = 42;", diagnostics);
        const std::vector<holycc::Token> tokens = lexer.tokenize();

        CHECK(!diagnostics.has_errors());
        CHECK(tokens.size() == 6);
        CHECK(tokens[0].kind == holycc::TokenKind::KwI64);
        CHECK(tokens[1].kind == holycc::TokenKind::Identifier);
        CHECK(tokens[1].text == "x");
        CHECK(tokens[2].kind == holycc::TokenKind::Assign);
        CHECK(tokens[3].kind == holycc::TokenKind::IntLiteral);
        CHECK(tokens[3].int_value == 42);
        CHECK(tokens[4].kind == holycc::TokenKind::Semicolon);
        CHECK(tokens[5].kind == holycc::TokenKind::End);
    }

    {
        holycc::Diagnostics diagnostics;
        holycc::Lexer lexer("a <<= 2; b >= 3; c != 4; d++;", diagnostics);
        const std::vector<holycc::Token> tokens = lexer.tokenize();

        CHECK(!diagnostics.has_errors());
        CHECK(tokens[1].kind == holycc::TokenKind::ShlAssign);
        CHECK(tokens[5].kind == holycc::TokenKind::Ge);
        CHECK(tokens[9].kind == holycc::TokenKind::NotEq);
        CHECK(tokens[13].kind == holycc::TokenKind::PlusPlus);
    }

    {
        holycc::Diagnostics diagnostics;
        holycc::Lexer lexer("\"a\\nb\" 'x'", diagnostics);
        const std::vector<holycc::Token> tokens = lexer.tokenize();

        CHECK(!diagnostics.has_errors());
        CHECK(tokens[0].kind == holycc::TokenKind::StringLiteral);
        CHECK(tokens[0].text.size() == 3);
        CHECK(tokens[0].text[0] == 'a');
        CHECK(tokens[0].text[1] == '\n');
        CHECK(tokens[1].kind == holycc::TokenKind::CharLiteral);
        CHECK(tokens[1].int_value == static_cast<std::uint64_t>('x'));
    }

    {
        holycc::Diagnostics diagnostics;
        holycc::Lexer lexer("// comment\nI64 value = 0x10;", diagnostics);
        const std::vector<holycc::Token> tokens = lexer.tokenize();

        CHECK(!diagnostics.has_errors());
        CHECK(tokens[0].kind == holycc::TokenKind::KwI64);
        CHECK(tokens[3].int_value == 16);
    }

    {
        holycc::Diagnostics diagnostics;
        holycc::Lexer lexer("I64 a = ;", diagnostics);
        const std::vector<holycc::Token> tokens = lexer.tokenize();
        CHECK(!tokens.empty());
        CHECK(!diagnostics.has_errors());
    }

    return 0;
}
