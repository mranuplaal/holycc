#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "holycc/ast.hpp"
#include "holycc/diag.hpp"
#include "holycc/lexer.hpp"

namespace holycc {

class Parser {
public:
    Parser(std::vector<Token> tokens, Diagnostics& diagnostics);

    [[nodiscard]] Program parse_program();

private:
    [[nodiscard]] const Token& peek(std::size_t ahead = 0) const;
    const Token& advance_token();
    [[nodiscard]] bool check(TokenKind kind) const;
    [[nodiscard]] bool match(TokenKind kind);
    const Token& consume(TokenKind kind, const char* what);
    [[noreturn]] void fail(const Token& token, std::string message) const;

    [[nodiscard]] Type parse_type();
    void parse_top_level(Program& program);
    [[nodiscard]] std::unique_ptr<FunctionDecl> parse_function(Type return_type,
                                                               const Token& name);
    [[nodiscard]] std::unique_ptr<Stmt> parse_block();
    [[nodiscard]] std::unique_ptr<Stmt> parse_statement();
    [[nodiscard]] std::unique_ptr<Stmt> parse_local_declaration();
    [[nodiscard]] std::unique_ptr<Stmt> parse_if();
    [[nodiscard]] std::unique_ptr<Stmt> parse_while();
    [[nodiscard]] std::unique_ptr<Stmt> parse_for();
    [[nodiscard]] std::unique_ptr<Stmt> parse_do_while();

    [[nodiscard]] std::unique_ptr<Expr> parse_expression();
    [[nodiscard]] std::unique_ptr<Expr> parse_assignment();
    [[nodiscard]] std::unique_ptr<Expr> parse_binary(int min_precedence);
    [[nodiscard]] std::unique_ptr<Expr> parse_unary();
    [[nodiscard]] std::unique_ptr<Expr> parse_postfix();
    [[nodiscard]] std::unique_ptr<Expr> parse_primary();

    [[nodiscard]] std::unique_ptr<Expr> make_binary(BinaryOp op, SourceLoc loc,
                                                    std::unique_ptr<Expr> lhs,
                                                    std::unique_ptr<Expr> rhs);

    std::vector<Token> tokens_;
    Diagnostics& diagnostics_;
    std::size_t index_ = 0;
};

} // namespace holycc
