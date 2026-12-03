#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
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
    [[nodiscard]] bool is_type_start(TokenKind kind) const;
    [[nodiscard]] bool is_type_at(std::size_t ahead) const;
    void parse_top_level(Program& program);
    void parse_class(Program& program);
    void parse_field_group(std::vector<Field>& fields, std::uint64_t& size,
                           std::uint64_t& alignment, bool is_union);
    void parse_extern(Program& program);
    void parse_asm_extern(Program& program);
    [[nodiscard]] Declarator parse_declarator_tail(Type type, const Token& name);
    [[nodiscard]] std::unique_ptr<FunctionDecl> parse_function(Type return_type,
                                                               const Token& name);
    [[nodiscard]] std::unique_ptr<Stmt> parse_block();
    [[nodiscard]] std::unique_ptr<Stmt> parse_statement();
    [[nodiscard]] std::unique_ptr<Stmt> parse_local_declaration();
    [[nodiscard]] std::unique_ptr<Stmt> parse_if();
    [[nodiscard]] std::unique_ptr<Stmt> parse_while();
    [[nodiscard]] std::unique_ptr<Stmt> parse_for();
    [[nodiscard]] std::unique_ptr<Stmt> parse_do_while();
    [[nodiscard]] std::unique_ptr<Stmt> parse_switch();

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
    std::unordered_map<std::string, std::uint64_t> class_sizes_;
    std::unordered_map<std::string, std::vector<Field>> class_fields_;
};

} // namespace holycc
