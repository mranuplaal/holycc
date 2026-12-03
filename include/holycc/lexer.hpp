#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "holycc/diag.hpp"

namespace holycc {

enum class TokenKind {
    End,
    Identifier,
    IntLiteral,
    FloatLiteral,
    StringLiteral,
    CharLiteral,

    KwU0,
    KwAuto,
    KwClass,
    KwUnion,
    KwStruct,
    KwExtern,
    KwStatic,
    KwPublic,
    KwPrivate,
    KwAsm,
    KwI8,
    KwI16,
    KwI32,
    KwI64,
    KwU8,
    KwU16,
    KwU32,
    KwU64,
    KwBool,
    KwF64,

    KwIf,
    KwElse,
    KwWhile,
    KwFor,
    KwDo,
    KwSwitch,
    KwCase,
    KwDefault,
    KwGoto,
    KwBreak,
    KwContinue,
    KwReturn,
    KwSizeof,

    LParen,
    RParen,
    LBrace,
    RBrace,
    LBracket,
    RBracket,
    Semicolon,
    Comma,
    Colon,
    Dot,
    Arrow,
    Ellipsis,

    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Amp,
    Pipe,
    Caret,
    Tilde,
    Bang,
    AmpAmp,
    PipePipe,
    Lt,
    Gt,
    Le,
    Ge,
    EqEq,
    NotEq,
    Shl,
    Shr,

    Assign,
    Question,
    PlusAssign,
    MinusAssign,
    StarAssign,
    SlashAssign,
    PercentAssign,
    AmpAssign,
    PipeAssign,
    CaretAssign,
    ShlAssign,
    ShrAssign,

    PlusPlus,
    MinusMinus,
};

struct Token {
    TokenKind kind = TokenKind::End;
    std::string text;
    std::uint64_t int_value = 0;
    double float_value = 0.0;
    SourceLoc loc;
};

[[nodiscard]] const char* token_kind_name(TokenKind kind);

class Lexer {
public:
    Lexer(std::string_view source, Diagnostics& diagnostics);

    [[nodiscard]] std::vector<Token> tokenize();

private:
    [[nodiscard]] char peek(std::size_t ahead = 0) const;
    char advance();
    void skip_trivia();

    [[nodiscard]] Token make_token(TokenKind kind, std::size_t start, SourceLoc loc) const;
    [[nodiscard]] Token lex_identifier(std::size_t start, SourceLoc loc);
    [[nodiscard]] Token lex_number(std::size_t start, SourceLoc loc);
    [[nodiscard]] Token lex_string(std::size_t start, SourceLoc loc);
    [[nodiscard]] Token lex_char(std::size_t start, SourceLoc loc);
    [[nodiscard]] int lex_escape(SourceLoc loc);

    std::string_view source_;
    Diagnostics& diagnostics_;
    std::size_t pos_ = 0;
    std::uint32_t line_ = 1;
    std::uint32_t column_ = 1;
};

} // namespace holycc
