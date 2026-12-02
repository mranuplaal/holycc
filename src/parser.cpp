#include "holycc/parser.hpp"

#include <utility>

namespace holycc {
namespace {

struct ParseAbort {};

bool is_type_token(TokenKind kind) {
    switch (kind) {
    case TokenKind::KwU0:
    case TokenKind::KwI8:
    case TokenKind::KwI16:
    case TokenKind::KwI32:
    case TokenKind::KwI64:
    case TokenKind::KwU8:
    case TokenKind::KwU16:
    case TokenKind::KwU32:
    case TokenKind::KwU64:
    case TokenKind::KwBool:
    case TokenKind::KwF64:
        return true;
    default:
        return false;
    }
}

int binary_precedence(TokenKind kind) {
    switch (kind) {
    case TokenKind::PipePipe: return 1;
    case TokenKind::AmpAmp: return 2;
    case TokenKind::Pipe: return 3;
    case TokenKind::Caret: return 4;
    case TokenKind::Amp: return 5;
    case TokenKind::EqEq:
    case TokenKind::NotEq: return 6;
    case TokenKind::Lt:
    case TokenKind::Gt:
    case TokenKind::Le:
    case TokenKind::Ge: return 7;
    case TokenKind::Shl:
    case TokenKind::Shr: return 8;
    case TokenKind::Plus:
    case TokenKind::Minus: return 9;
    case TokenKind::Star:
    case TokenKind::Slash:
    case TokenKind::Percent: return 10;
    default: return 0;
    }
}

BinaryOp to_binary_op(TokenKind kind) {
    switch (kind) {
    case TokenKind::Plus: return BinaryOp::Add;
    case TokenKind::Minus: return BinaryOp::Sub;
    case TokenKind::Star: return BinaryOp::Mul;
    case TokenKind::Slash: return BinaryOp::Div;
    case TokenKind::Percent: return BinaryOp::Mod;
    case TokenKind::Shl: return BinaryOp::Shl;
    case TokenKind::Shr: return BinaryOp::Shr;
    case TokenKind::Amp: return BinaryOp::BitAnd;
    case TokenKind::Pipe: return BinaryOp::BitOr;
    case TokenKind::Caret: return BinaryOp::BitXor;
    case TokenKind::Lt: return BinaryOp::Lt;
    case TokenKind::Gt: return BinaryOp::Gt;
    case TokenKind::Le: return BinaryOp::Le;
    case TokenKind::Ge: return BinaryOp::Ge;
    case TokenKind::EqEq: return BinaryOp::Eq;
    case TokenKind::NotEq: return BinaryOp::Ne;
    case TokenKind::AmpAmp: return BinaryOp::LogAnd;
    case TokenKind::PipePipe: return BinaryOp::LogOr;
    default: return BinaryOp::Add;
    }
}

std::unique_ptr<Expr> make_expr(ExprKind kind, SourceLoc loc) {
    auto expr = std::make_unique<Expr>();
    expr->kind = kind;
    expr->loc = loc;
    return expr;
}

std::unique_ptr<Stmt> make_stmt(StmtKind kind, SourceLoc loc) {
    auto stmt = std::make_unique<Stmt>();
    stmt->kind = kind;
    stmt->loc = loc;
    return stmt;
}

} // namespace

Parser::Parser(std::vector<Token> tokens, Diagnostics& diagnostics)
    : tokens_(std::move(tokens)), diagnostics_(diagnostics) {}

const Token& Parser::peek(std::size_t ahead) const {
    std::size_t index = index_ + ahead;
    if (index >= tokens_.size()) {
        index = tokens_.size() - 1;
    }
    return tokens_[index];
}

const Token& Parser::advance_token() {
    const Token& token = tokens_[index_];
    if (index_ + 1 < tokens_.size()) {
        ++index_;
    }
    return token;
}

bool Parser::check(TokenKind kind) const {
    return peek().kind == kind;
}

bool Parser::match(TokenKind kind) {
    if (!check(kind)) {
        return false;
    }
    advance_token();
    return true;
}

const Token& Parser::consume(TokenKind kind, const char* what) {
    if (!check(kind)) {
        fail(peek(), std::string("expected ") + what + ", found " + token_kind_name(peek().kind));
    }
    return advance_token();
}

void Parser::fail(const Token& token, std::string message) const {
    diagnostics_.error(token.loc, std::move(message));
    throw ParseAbort{};
}

Type Parser::parse_type() {
    Type type;
    switch (peek().kind) {
    case TokenKind::KwU0: type.base = BaseType::Void; break;
    case TokenKind::KwBool: type.base = BaseType::Bool; break;
    case TokenKind::KwI8: type.base = BaseType::I8; break;
    case TokenKind::KwI16: type.base = BaseType::I16; break;
    case TokenKind::KwI32: type.base = BaseType::I32; break;
    case TokenKind::KwI64: type.base = BaseType::I64; break;
    case TokenKind::KwU8: type.base = BaseType::U8; break;
    case TokenKind::KwU16: type.base = BaseType::U16; break;
    case TokenKind::KwU32: type.base = BaseType::U32; break;
    case TokenKind::KwU64: type.base = BaseType::U64; break;
    case TokenKind::KwF64: fail(peek(), "F64 is not supported yet");
    default: fail(peek(), "expected a type name");
    }

    advance_token();
    while (match(TokenKind::Star)) {
        ++type.pointer;
    }
    return type;
}

Program Parser::parse_program() {
    Program program;
    while (!check(TokenKind::End)) {
        try {
            parse_top_level(program);
        } catch (const ParseAbort&) {
            while (!check(TokenKind::End) && !check(TokenKind::Semicolon) &&
                   !check(TokenKind::RBrace)) {
                advance_token();
            }
            if (check(TokenKind::Semicolon) || check(TokenKind::RBrace)) {
                advance_token();
            }
        }
    }
    return program;
}

void Parser::parse_top_level(Program& program) {
    // HolyC files are scripts: anything that is not a declaration is a
    // top-level statement, executed in order before the program exits.
    if (!is_type_token(peek().kind)) {
        program.top_level.push_back(parse_statement());
        return;
    }

    Type type = parse_type();
    const Token& name = consume(TokenKind::Identifier, "a name");

    if (check(TokenKind::LParen)) {
        program.functions.push_back(parse_function(type, name));
        return;
    }

    auto global = std::make_unique<GlobalDecl>();
    global->type = type;
    global->name = name.text;
    global->loc = name.loc;

    if (match(TokenKind::LBracket)) {
        const Token& length = consume(TokenKind::IntLiteral, "an array length");
        global->type.array_length = length.int_value;
        consume(TokenKind::RBracket, "']'");
    }
    if (match(TokenKind::Assign)) {
        global->init = parse_expression();
    }
    consume(TokenKind::Semicolon, "';'");
    program.globals.push_back(std::move(global));
}

std::unique_ptr<FunctionDecl> Parser::parse_function(Type return_type, const Token& name) {
    auto function = std::make_unique<FunctionDecl>();
    function->return_type = return_type;
    function->name = name.text;
    function->loc = name.loc;

    consume(TokenKind::LParen, "'('");
    if (!check(TokenKind::RParen)) {
        do {
            Type param_type = parse_type();
            const Token& param_name = consume(TokenKind::Identifier, "a parameter name");
            function->params.emplace_back(param_type, param_name.text);
        } while (match(TokenKind::Comma));
    }
    consume(TokenKind::RParen, "')'");

    if (match(TokenKind::Semicolon)) {
        return function;
    }
    function->body = parse_block();
    return function;
}

std::unique_ptr<Stmt> Parser::parse_block() {
    const Token& open = consume(TokenKind::LBrace, "'{'");
    auto block = make_stmt(StmtKind::Block, open.loc);
    while (!check(TokenKind::RBrace) && !check(TokenKind::End)) {
        block->stmts.push_back(parse_statement());
    }
    consume(TokenKind::RBrace, "'}'");
    return block;
}

std::unique_ptr<Stmt> Parser::parse_statement() {
    if (check(TokenKind::LBrace)) {
        return parse_block();
    }
    if (match(TokenKind::KwIf)) {
        return parse_if();
    }
    if (match(TokenKind::KwWhile)) {
        return parse_while();
    }
    if (match(TokenKind::KwFor)) {
        return parse_for();
    }
    if (match(TokenKind::KwDo)) {
        return parse_do_while();
    }
    if (match(TokenKind::KwBreak)) {
        auto stmt = make_stmt(StmtKind::Break, peek().loc);
        consume(TokenKind::Semicolon, "';'");
        return stmt;
    }
    if (match(TokenKind::KwContinue)) {
        auto stmt = make_stmt(StmtKind::Continue, peek().loc);
        consume(TokenKind::Semicolon, "';'");
        return stmt;
    }
    if (match(TokenKind::KwReturn)) {
        auto stmt = make_stmt(StmtKind::Return, peek().loc);
        if (!check(TokenKind::Semicolon)) {
            stmt->expr = parse_expression();
        }
        consume(TokenKind::Semicolon, "';'");
        return stmt;
    }
    if (check(TokenKind::Semicolon)) {
        auto stmt = make_stmt(StmtKind::Empty, peek().loc);
        advance_token();
        return stmt;
    }
    if (is_type_token(peek().kind)) {
        return parse_local_declaration();
    }
    // HolyC: a string literal in statement position is an implicit Print.
    // `"fmt", a, b;` prints through the format string with the given arguments.
    if (check(TokenKind::StringLiteral)) {
        const Token& token = advance_token();
        auto stmt = make_stmt(StmtKind::Print, token.loc);
        auto fmt = make_expr(ExprKind::Str, token.loc);
        fmt->text = token.text;
        stmt->expr = std::move(fmt);
        while (match(TokenKind::Comma)) {
            stmt->args.push_back(parse_assignment());
        }
        consume(TokenKind::Semicolon, "';'");
        return stmt;
    }

    auto stmt = make_stmt(StmtKind::Expr, peek().loc);
    stmt->expr = parse_expression();
    consume(TokenKind::Semicolon, "';'");
    return stmt;
}

std::unique_ptr<Stmt> Parser::parse_local_declaration() {
    auto stmt = make_stmt(StmtKind::Decl, peek().loc);
    stmt->decl_type = parse_type();
    const Token& name = consume(TokenKind::Identifier, "a variable name");
    stmt->decl_name = name.text;

    if (match(TokenKind::LBracket)) {
        const Token& length = consume(TokenKind::IntLiteral, "an array length");
        stmt->decl_type.array_length = length.int_value;
        consume(TokenKind::RBracket, "']'");
    }
    if (match(TokenKind::Assign)) {
        stmt->init_expr = parse_expression();
    }
    consume(TokenKind::Semicolon, "';'");
    return stmt;
}

std::unique_ptr<Stmt> Parser::parse_if() {
    auto stmt = make_stmt(StmtKind::If, peek().loc);
    consume(TokenKind::LParen, "'('");
    stmt->cond = parse_expression();
    consume(TokenKind::RParen, "')'");
    stmt->then_branch = parse_statement();
    if (match(TokenKind::KwElse)) {
        stmt->else_branch = parse_statement();
    }
    return stmt;
}

std::unique_ptr<Stmt> Parser::parse_while() {
    auto stmt = make_stmt(StmtKind::While, peek().loc);
    consume(TokenKind::LParen, "'('");
    stmt->cond = parse_expression();
    consume(TokenKind::RParen, "')'");
    stmt->body = parse_statement();
    return stmt;
}

std::unique_ptr<Stmt> Parser::parse_for() {
    auto stmt = make_stmt(StmtKind::For, peek().loc);
    consume(TokenKind::LParen, "'('");

    if (check(TokenKind::Semicolon)) {
        advance_token();
    } else if (is_type_token(peek().kind)) {
        stmt->init = parse_local_declaration();
    } else {
        auto init = make_stmt(StmtKind::Expr, peek().loc);
        init->expr = parse_expression();
        consume(TokenKind::Semicolon, "';'");
        stmt->init = std::move(init);
    }

    if (!check(TokenKind::Semicolon)) {
        stmt->cond = parse_expression();
    }
    consume(TokenKind::Semicolon, "';'");
    if (!check(TokenKind::RParen)) {
        stmt->step = parse_expression();
    }
    consume(TokenKind::RParen, "')'");
    stmt->body = parse_statement();
    return stmt;
}

std::unique_ptr<Stmt> Parser::parse_do_while() {
    auto stmt = make_stmt(StmtKind::DoWhile, peek().loc);
    stmt->body = parse_statement();
    consume(TokenKind::KwWhile, "'while'");
    consume(TokenKind::LParen, "'('");
    stmt->cond = parse_expression();
    consume(TokenKind::RParen, "')'");
    consume(TokenKind::Semicolon, "';'");
    return stmt;
}

std::unique_ptr<Expr> Parser::parse_expression() {
    return parse_assignment();
}

std::unique_ptr<Expr> Parser::parse_assignment() {
    auto lhs = parse_binary(0);

    AssignOp op;
    if (match(TokenKind::Assign)) {
        op = AssignOp::Assign;
    } else if (match(TokenKind::PlusAssign)) {
        op = AssignOp::Add;
    } else if (match(TokenKind::MinusAssign)) {
        op = AssignOp::Sub;
    } else if (match(TokenKind::StarAssign)) {
        op = AssignOp::Mul;
    } else if (match(TokenKind::SlashAssign)) {
        op = AssignOp::Div;
    } else if (match(TokenKind::PercentAssign)) {
        op = AssignOp::Mod;
    } else if (match(TokenKind::ShlAssign)) {
        op = AssignOp::Shl;
    } else if (match(TokenKind::ShrAssign)) {
        op = AssignOp::Shr;
    } else if (match(TokenKind::AmpAssign)) {
        op = AssignOp::BitAnd;
    } else if (match(TokenKind::PipeAssign)) {
        op = AssignOp::BitOr;
    } else if (match(TokenKind::CaretAssign)) {
        op = AssignOp::BitXor;
    } else {
        return lhs;
    }

    auto expr = make_expr(ExprKind::Assign, lhs->loc);
    expr->assign_op = op;
    expr->lhs = std::move(lhs);
    expr->rhs = parse_assignment();
    return expr;
}

std::unique_ptr<Expr> Parser::parse_binary(int min_precedence) {
    auto left = parse_unary();

    while (true) {
        const int precedence = binary_precedence(peek().kind);
        if (precedence == 0 || precedence < min_precedence) {
            break;
        }
        const Token& op = advance_token();
        auto right = parse_binary(precedence + 1);
        left = make_binary(to_binary_op(op.kind), op.loc, std::move(left), std::move(right));
    }
    return left;
}

std::unique_ptr<Expr> Parser::make_binary(BinaryOp op, SourceLoc loc, std::unique_ptr<Expr> lhs,
                                          std::unique_ptr<Expr> rhs) {
    auto expr = make_expr(ExprKind::Binary, loc);
    expr->binary_op = op;
    expr->lhs = std::move(lhs);
    expr->rhs = std::move(rhs);
    return expr;
}

std::unique_ptr<Expr> Parser::parse_unary() {
    if (match(TokenKind::Plus)) {
        return parse_unary();
    }

    UnaryOp op;
    bool is_unary = true;
    if (match(TokenKind::Minus)) {
        op = UnaryOp::Neg;
    } else if (match(TokenKind::Bang)) {
        op = UnaryOp::Not;
    } else if (match(TokenKind::Tilde)) {
        op = UnaryOp::BitNot;
    } else if (match(TokenKind::Star)) {
        op = UnaryOp::Deref;
    } else if (match(TokenKind::Amp)) {
        op = UnaryOp::AddrOf;
    } else if (match(TokenKind::PlusPlus)) {
        op = UnaryOp::PreInc;
    } else if (match(TokenKind::MinusMinus)) {
        op = UnaryOp::PreDec;
    } else {
        is_unary = false;
        op = UnaryOp::Neg;
    }

    if (is_unary) {
        const SourceLoc loc = peek().loc;
        auto expr = make_expr(ExprKind::Unary, loc);
        expr->unary_op = op;
        expr->lhs = parse_unary();
        return expr;
    }

    if (check(TokenKind::KwSizeof)) {
        const Token& token = advance_token();
        auto expr = make_expr(ExprKind::Sizeof, token.loc);
        if (check(TokenKind::LParen) && is_type_token(peek(1).kind)) {
            advance_token();
            expr->cast_type = parse_type();
            consume(TokenKind::RParen, "')'");
        } else {
            expr->lhs = parse_unary();
        }
        return expr;
    }

    if (check(TokenKind::LParen) && is_type_token(peek(1).kind)) {
        const Token& open = advance_token();
        Type cast_type = parse_type();
        consume(TokenKind::RParen, "')'");
        auto expr = make_expr(ExprKind::Cast, open.loc);
        expr->cast_type = cast_type;
        expr->lhs = parse_unary();
        return expr;
    }

    return parse_postfix();
}

std::unique_ptr<Expr> Parser::parse_postfix() {
    auto expr = parse_primary();

    while (true) {
        if (check(TokenKind::LParen)) {
            const Token& open = advance_token();
            if (expr->kind != ExprKind::Var) {
                fail(open, "only direct calls to named functions are supported");
            }
            auto call = make_expr(ExprKind::Call, open.loc);
            call->name = expr->name;
            if (!check(TokenKind::RParen)) {
                do {
                    call->args.push_back(parse_expression());
                } while (match(TokenKind::Comma));
            }
            consume(TokenKind::RParen, "')'");
            expr = std::move(call);
            continue;
        }
        if (match(TokenKind::LBracket)) {
            auto index = make_expr(ExprKind::Index, expr->loc);
            index->lhs = std::move(expr);
            index->rhs = parse_expression();
            consume(TokenKind::RBracket, "']'");
            expr = std::move(index);
            continue;
        }
        if (match(TokenKind::PlusPlus)) {
            auto inc = make_expr(ExprKind::Unary, expr->loc);
            inc->unary_op = UnaryOp::PostInc;
            inc->lhs = std::move(expr);
            expr = std::move(inc);
            continue;
        }
        if (match(TokenKind::MinusMinus)) {
            auto dec = make_expr(ExprKind::Unary, expr->loc);
            dec->unary_op = UnaryOp::PostDec;
            dec->lhs = std::move(expr);
            expr = std::move(dec);
            continue;
        }
        break;
    }
    return expr;
}

std::unique_ptr<Expr> Parser::parse_primary() {
    if (check(TokenKind::IntLiteral)) {
        const Token& token = advance_token();
        auto expr = make_expr(ExprKind::Int, token.loc);
        expr->int_value = token.int_value;
        return expr;
    }
    if (check(TokenKind::StringLiteral)) {
        const Token& token = advance_token();
        auto expr = make_expr(ExprKind::Str, token.loc);
        expr->text = token.text;
        return expr;
    }
    if (check(TokenKind::CharLiteral)) {
        const Token& token = advance_token();
        auto expr = make_expr(ExprKind::Char, token.loc);
        expr->int_value = token.int_value;
        return expr;
    }
    if (check(TokenKind::Identifier)) {
        const Token& token = advance_token();
        auto expr = make_expr(ExprKind::Var, token.loc);
        expr->name = token.text;
        return expr;
    }
    if (match(TokenKind::LParen)) {
        auto expr = parse_expression();
        consume(TokenKind::RParen, "')'");
        return expr;
    }
    fail(peek(), std::string("expected an expression, found ") + token_kind_name(peek().kind));
}

} // namespace holycc
