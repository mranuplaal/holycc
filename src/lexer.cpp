#include "holycc/lexer.hpp"

#include <cstdlib>
#include <utility>

namespace holycc {
namespace {

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_hex_digit(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_ident_char(char c) {
    return is_ident_start(c) || is_digit(c);
}

TokenKind keyword_kind(const std::string& text) {
    if (text == "U0") return TokenKind::KwU0;
    if (text == "auto") return TokenKind::KwAuto;
    if (text == "class") return TokenKind::KwClass;
    if (text == "union") return TokenKind::KwUnion;
    if (text == "struct") return TokenKind::KwStruct;
    if (text == "extern") return TokenKind::KwExtern;
    if (text == "static") return TokenKind::KwStatic;
    if (text == "public") return TokenKind::KwPublic;
    if (text == "private") return TokenKind::KwPrivate;
    if (text == "asm") return TokenKind::KwAsm;
    if (text == "I8") return TokenKind::KwI8;
    if (text == "I16") return TokenKind::KwI16;
    if (text == "I32") return TokenKind::KwI32;
    if (text == "I64") return TokenKind::KwI64;
    if (text == "U8") return TokenKind::KwU8;
    if (text == "U16") return TokenKind::KwU16;
    if (text == "U32") return TokenKind::KwU32;
    if (text == "U64") return TokenKind::KwU64;
    if (text == "Bool") return TokenKind::KwBool;
    if (text == "F64") return TokenKind::KwF64;
    if (text == "if") return TokenKind::KwIf;
    if (text == "else") return TokenKind::KwElse;
    if (text == "while") return TokenKind::KwWhile;
    if (text == "for") return TokenKind::KwFor;
    if (text == "do") return TokenKind::KwDo;
    if (text == "switch") return TokenKind::KwSwitch;
    if (text == "case") return TokenKind::KwCase;
    if (text == "default") return TokenKind::KwDefault;
    if (text == "goto") return TokenKind::KwGoto;
    if (text == "break") return TokenKind::KwBreak;
    if (text == "continue") return TokenKind::KwContinue;
    if (text == "return") return TokenKind::KwReturn;
    if (text == "sizeof") return TokenKind::KwSizeof;
    return TokenKind::Identifier;
}

} // namespace

const char* token_kind_name(TokenKind kind) {
    switch (kind) {
    case TokenKind::End: return "end of file";
    case TokenKind::Identifier: return "identifier";
    case TokenKind::IntLiteral: return "integer literal";
    case TokenKind::FloatLiteral: return "float literal";
    case TokenKind::StringLiteral: return "string literal";
    case TokenKind::CharLiteral: return "character literal";
    case TokenKind::LParen: return "'('";
    case TokenKind::RParen: return "')'";
    case TokenKind::LBrace: return "'{'";
    case TokenKind::RBrace: return "'}'";
    case TokenKind::LBracket: return "'['";
    case TokenKind::RBracket: return "']'";
    case TokenKind::Semicolon: return "';'";
    case TokenKind::Comma: return "','";
    case TokenKind::Colon: return "':'";
    case TokenKind::Dot: return "'.'";
    case TokenKind::Arrow: return "'->'";
    case TokenKind::Ellipsis: return "'...'";
    case TokenKind::Assign: return "'='";
    case TokenKind::Question: return "'?'";
    case TokenKind::Plus: return "'+'";
    case TokenKind::Minus: return "'-'";
    case TokenKind::Star: return "'*'";
    case TokenKind::Slash: return "'/'";
    case TokenKind::Percent: return "'%'";
    case TokenKind::Amp: return "'&'";
    case TokenKind::Pipe: return "'|'";
    case TokenKind::Caret: return "'^'";
    case TokenKind::Tilde: return "'~'";
    case TokenKind::Bang: return "'!'";
    case TokenKind::Lt: return "'<'";
    case TokenKind::Gt: return "'>'";
    case TokenKind::EqEq: return "'=='";
    case TokenKind::NotEq: return "'!='";
    default: return "token";
    }
}

Lexer::Lexer(std::string_view source, Diagnostics& diagnostics)
    : source_(source), diagnostics_(diagnostics) {}

char Lexer::peek(std::size_t ahead) const {
    if (pos_ + ahead >= source_.size()) {
        return '\0';
    }
    return source_[pos_ + ahead];
}

char Lexer::advance() {
    if (pos_ >= source_.size()) {
        return '\0';
    }
    const char c = source_[pos_];
    ++pos_;
    if (c == '\n') {
        ++line_;
        column_ = 1;
    } else {
        ++column_;
    }
    return c;
}

void Lexer::skip_trivia() {
    while (pos_ < source_.size()) {
        const char c = source_[pos_];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
            continue;
        }
        if (c == '/' && peek(1) == '/') {
            while (pos_ < source_.size() && peek() != '\n') {
                advance();
            }
            continue;
        }
        if (c == '/' && peek(1) == '*') {
            advance();
            advance();
            while (pos_ < source_.size() && !(peek() == '*' && peek(1) == '/')) {
                advance();
            }
            if (pos_ < source_.size()) {
                advance();
                advance();
            }
            continue;
        }
        break;
    }
}

Token Lexer::make_token(TokenKind kind, std::size_t start, SourceLoc loc) const {
    Token token;
    token.kind = kind;
    token.loc = loc;
    token.text = std::string(source_.substr(start, pos_ - start));
    return token;
}

Token Lexer::lex_identifier(std::size_t start, SourceLoc loc) {
    while (is_ident_char(peek())) {
        advance();
    }
    Token token = make_token(TokenKind::Identifier, start, loc);
    if (token.text == "true" || token.text == "TRUE") {
        token.kind = TokenKind::IntLiteral;
        token.int_value = 1;
        return token;
    }
    if (token.text == "false" || token.text == "FALSE") {
        token.kind = TokenKind::IntLiteral;
        token.int_value = 0;
        return token;
    }
    if (token.text == "NULL") {
        token.kind = TokenKind::IntLiteral;
        token.int_value = 0;
        return token;
    }
    if (token.text == "asm") {
        skip_trivia();
        if (peek() == '{') {
            advance();
            std::string body;
            int depth = 1;
            while (pos_ < source_.size() && depth > 0) {
                const char c = advance();
                if (c == '{') {
                    ++depth;
                } else if (c == '}') {
                    --depth;
                    if (depth == 0) {
                        break;
                    }
                }
                body.push_back(c);
            }
            token.kind = TokenKind::KwAsm;
            token.text = std::move(body);
            return token;
        }
        token.kind = TokenKind::KwAsm;
        return token;
    }
    token.kind = keyword_kind(token.text);
    return token;
}

Token Lexer::lex_number(std::size_t start, SourceLoc loc) {
    const bool hex = peek() == '0' && (peek(1) == 'x' || peek(1) == 'X');
    bool is_float = false;
    if (hex) {
        advance();
        advance();
        while (is_hex_digit(peek())) {
            advance();
        }
    } else {
        while (is_digit(peek())) {
            advance();
        }
        if (peek() == '.' && is_digit(peek(1))) {
            is_float = true;
            advance();
            while (is_digit(peek())) {
                advance();
            }
        }
        if ((peek() == 'e' || peek() == 'E') &&
            (is_digit(peek(1)) || ((peek(1) == '+' || peek(1) == '-') && is_digit(peek(2))))) {
            is_float = true;
            advance();
            if (peek() == '+' || peek() == '-') {
                advance();
            }
            while (is_digit(peek())) {
                advance();
            }
        }
    }

    Token token = make_token(is_float ? TokenKind::FloatLiteral : TokenKind::IntLiteral, start, loc);
    const char* text = token.text.c_str();
    if (is_float) {
        token.float_value = std::strtod(text, nullptr);
    } else {
        token.int_value = hex ? std::strtoull(text + 2, nullptr, 16) : std::strtoull(text, nullptr, 10);
    }
    return token;
}

int Lexer::lex_escape(SourceLoc loc) {
    if (pos_ >= source_.size()) {
        diagnostics_.error(loc, "unterminated escape sequence");
        return 0;
    }
    const char c = advance();
    switch (c) {
    case 'n': return 10;
    case 't': return 9;
    case 'r': return 13;
    case '0': return 0;
    case '\\': return '\\';
    case '\'': return '\'';
    case '"': return '"';
    default:
        diagnostics_.error(loc, "unknown escape sequence");
        return static_cast<unsigned char>(c);
    }
}

Token Lexer::lex_string(std::size_t start, SourceLoc loc) {
    (void)start;
    advance();
    std::string value;
    while (pos_ < source_.size() && peek() != '"' && peek() != '\n') {
        if (peek() == '\\') {
            advance();
            value.push_back(static_cast<char>(lex_escape(loc)));
        } else {
            value.push_back(advance());
        }
    }
    if (peek() == '"') {
        advance();
    } else {
        diagnostics_.error(loc, "unterminated string literal");
    }

    Token token;
    token.kind = TokenKind::StringLiteral;
    token.loc = loc;
    token.text = std::move(value);
    return token;
}

Token Lexer::lex_char(std::size_t start, SourceLoc loc) {
    (void)start;
    advance();
    std::uint64_t value = 0;
    bool has_character = false;
    while (pos_ < source_.size() && peek() != '\'' && peek() != '\n') {
        std::uint64_t character;
        if (peek() == '\\') {
            advance();
            character = static_cast<unsigned char>(lex_escape(loc));
        } else {
            character = static_cast<unsigned char>(advance());
        }
        value = (value << 8) | (character & 0xffu);
        has_character = true;
    }
    if (!has_character) {
        diagnostics_.error(loc, "empty character literal");
    }

    if (peek() == '\'') {
        advance();
    } else {
        diagnostics_.error(loc, "unterminated character literal");
    }

    Token token;
    token.kind = TokenKind::CharLiteral;
    token.loc = loc;
    token.int_value = value;
    return token;
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;

    while (true) {
        skip_trivia();
        if (pos_ >= source_.size()) {
            Token end;
            end.kind = TokenKind::End;
            end.loc = SourceLoc{line_, column_};
            tokens.push_back(std::move(end));
            break;
        }

        const std::size_t start = pos_;
        const SourceLoc loc{line_, column_};
        const char c = peek();

        if (is_ident_start(c)) {
            tokens.push_back(lex_identifier(start, loc));
            continue;
        }
        if (is_digit(c)) {
            tokens.push_back(lex_number(start, loc));
            continue;
        }
        if (c == '"') {
            tokens.push_back(lex_string(start, loc));
            continue;
        }
        if (c == '\'') {
            tokens.push_back(lex_char(start, loc));
            continue;
        }

        switch (c) {
        case '(': advance(); tokens.push_back(make_token(TokenKind::LParen, start, loc)); continue;
        case ')': advance(); tokens.push_back(make_token(TokenKind::RParen, start, loc)); continue;
        case '{': advance(); tokens.push_back(make_token(TokenKind::LBrace, start, loc)); continue;
        case '}': advance(); tokens.push_back(make_token(TokenKind::RBrace, start, loc)); continue;
        case '[': advance(); tokens.push_back(make_token(TokenKind::LBracket, start, loc)); continue;
        case ']': advance(); tokens.push_back(make_token(TokenKind::RBracket, start, loc)); continue;
        case ';': advance(); tokens.push_back(make_token(TokenKind::Semicolon, start, loc)); continue;
        case ',': advance(); tokens.push_back(make_token(TokenKind::Comma, start, loc)); continue;
        case ':': advance(); tokens.push_back(make_token(TokenKind::Colon, start, loc)); continue;
        case '.':
            advance();
            if (peek() == '.' && peek(1) == '.') {
                advance();
                advance();
                tokens.push_back(make_token(TokenKind::Ellipsis, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Dot, start, loc));
            }
            continue;
        case '~': advance(); tokens.push_back(make_token(TokenKind::Tilde, start, loc)); continue;
        case '?': advance(); tokens.push_back(make_token(TokenKind::Question, start, loc)); continue;

        case '=':
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::EqEq, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Assign, start, loc));
            }
            continue;

        case '!':
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::NotEq, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Bang, start, loc));
            }
            continue;

        case '+':
            advance();
            if (peek() == '+') {
                advance();
                tokens.push_back(make_token(TokenKind::PlusPlus, start, loc));
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::PlusAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Plus, start, loc));
            }
            continue;

        case '-':
            advance();
            if (peek() == '-') {
                advance();
                tokens.push_back(make_token(TokenKind::MinusMinus, start, loc));
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::MinusAssign, start, loc));
            } else if (peek() == '>') {
                advance();
                tokens.push_back(make_token(TokenKind::Arrow, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Minus, start, loc));
            }
            continue;

        case '&':
            advance();
            if (peek() == '&') {
                advance();
                tokens.push_back(make_token(TokenKind::AmpAmp, start, loc));
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::AmpAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Amp, start, loc));
            }
            continue;

        case '|':
            advance();
            if (peek() == '|') {
                advance();
                tokens.push_back(make_token(TokenKind::PipePipe, start, loc));
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::PipeAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Pipe, start, loc));
            }
            continue;

        case '^':
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::CaretAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Caret, start, loc));
            }
            continue;

        case '*':
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::StarAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Star, start, loc));
            }
            continue;

        case '/':
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::SlashAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Slash, start, loc));
            }
            continue;

        case '%':
            advance();
            if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::PercentAssign, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Percent, start, loc));
            }
            continue;

        case '<':
            advance();
            if (peek() == '<') {
                advance();
                if (peek() == '=') {
                    advance();
                    tokens.push_back(make_token(TokenKind::ShlAssign, start, loc));
                } else {
                    tokens.push_back(make_token(TokenKind::Shl, start, loc));
                }
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::Le, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Lt, start, loc));
            }
            continue;

        case '>':
            advance();
            if (peek() == '>') {
                advance();
                if (peek() == '=') {
                    advance();
                    tokens.push_back(make_token(TokenKind::ShrAssign, start, loc));
                } else {
                    tokens.push_back(make_token(TokenKind::Shr, start, loc));
                }
            } else if (peek() == '=') {
                advance();
                tokens.push_back(make_token(TokenKind::Ge, start, loc));
            } else {
                tokens.push_back(make_token(TokenKind::Gt, start, loc));
            }
            continue;

        default:
            diagnostics_.error(loc, std::string("unexpected character '") + c + "'");
            advance();
            continue;
        }
    }

    return tokens;
}

} // namespace holycc
