#include "holycc/parser.hpp"

#include <utility>

namespace holycc {
namespace {

struct ParseAbort {};

bool is_type_token(TokenKind kind) {
    switch (kind) {
    case TokenKind::KwU0:
    case TokenKind::KwAuto:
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

bool base_type_from_name(const std::string& name, Type& type) {
    if (name == "U0") { type.base = BaseType::Void; return true; }
    if (name == "Bool") { type.base = BaseType::Bool; return true; }
    if (name == "I8") { type.base = BaseType::I8; return true; }
    if (name == "I16") { type.base = BaseType::I16; return true; }
    if (name == "I32") { type.base = BaseType::I32; return true; }
    if (name == "I64") { type.base = BaseType::I64; return true; }
    if (name == "U8") { type.base = BaseType::U8; return true; }
    if (name == "U16") { type.base = BaseType::U16; return true; }
    if (name == "U32") { type.base = BaseType::U32; return true; }
    if (name == "U64") { type.base = BaseType::U64; return true; }
    if (name == "F64") { type.base = BaseType::F64; return true; }
    return false;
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
    if (check(TokenKind::Identifier)) {
        const auto found = class_sizes_.find(peek().text);
        if (found != class_sizes_.end()) {
            type.class_name = peek().text;
            type.class_size = found->second;
            advance_token();
            while (match(TokenKind::Star)) {
                ++type.pointer;
            }
            return type;
        }
    }
    switch (peek().kind) {
    case TokenKind::KwU0: type.base = BaseType::Void; break;
    case TokenKind::KwAuto: type.base = BaseType::Auto; break;
    case TokenKind::KwBool: type.base = BaseType::Bool; break;
    case TokenKind::KwI8: type.base = BaseType::I8; break;
    case TokenKind::KwI16: type.base = BaseType::I16; break;
    case TokenKind::KwI32: type.base = BaseType::I32; break;
    case TokenKind::KwI64: type.base = BaseType::I64; break;
    case TokenKind::KwU8: type.base = BaseType::U8; break;
    case TokenKind::KwU16: type.base = BaseType::U16; break;
    case TokenKind::KwU32: type.base = BaseType::U32; break;
    case TokenKind::KwU64: type.base = BaseType::U64; break;
    case TokenKind::KwF64: type.base = BaseType::F64; break;
    default: fail(peek(), "expected a type name");
    }

    advance_token();
    while (match(TokenKind::Star)) {
        ++type.pointer;
    }
    return type;
}

bool Parser::is_type_start(TokenKind kind) const {
    if (is_type_token(kind)) {
        return true;
    }
    return kind == TokenKind::Identifier && class_sizes_.count(peek().text) != 0;
}

bool Parser::is_type_at(std::size_t ahead) const {
    const Token& token = peek(ahead);
    if (is_type_token(token.kind)) {
        return true;
    }
    return token.kind == TokenKind::Identifier && class_sizes_.count(token.text) != 0;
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
    // Storage and visibility qualifiers do not change code generation.
    while (check(TokenKind::KwStatic) || check(TokenKind::KwPublic) ||
           check(TokenKind::KwPrivate)) {
        advance_token();
    }

    if (check(TokenKind::KwAsm)) {
        program.asm_blocks.push_back(advance_token().text);
        return;
    }
    if (check(TokenKind::KwExtern)) {
        parse_extern(program);
        return;
    }
    if (check(TokenKind::KwClass) || check(TokenKind::KwUnion) ||
        check(TokenKind::KwStruct)) {
        parse_class(program);
        return;
    }
    if (check(TokenKind::Identifier) && peek().text == "_extern") {
        parse_asm_extern(program);
        return;
    }

    // HolyC files are scripts: anything that is not a declaration is a
    // top-level statement, executed in order before the program exits.
    if (!is_type_start(peek().kind)) {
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
    global->loc = name.loc;
    global->decls.push_back(parse_declarator_tail(type, name));
    while (match(TokenKind::Comma)) {
        const Token& next = consume(TokenKind::Identifier, "a name");
        global->decls.push_back(parse_declarator_tail(type, next));
    }
    consume(TokenKind::Semicolon, "';'");
    program.globals.push_back(std::move(global));
}

void Parser::parse_class(Program& program) {
    auto declaration = std::make_unique<ClassDecl>();
    declaration->is_union = check(TokenKind::KwUnion);
    declaration->loc = peek().loc;
    advance_token();

    const Token& name = consume(TokenKind::Identifier, "a class name");
    declaration->name = name.text;
    declaration->loc = name.loc;
    class_sizes_[declaration->name] = 0; // allow self-referential pointers

    if (match(TokenKind::Colon)) {
        while (check(TokenKind::KwPublic) || check(TokenKind::KwPrivate)) {
            advance_token();
        }
        declaration->base_name = consume(TokenKind::Identifier, "a base class").text;
    }
    consume(TokenKind::LBrace, "'{'");

    std::uint64_t size = 0;
    std::uint64_t alignment = 1;
    if (!declaration->base_name.empty()) {
        const auto base = class_sizes_.find(declaration->base_name);
        if (base == class_sizes_.end()) {
            fail(name, "unknown base class '" + declaration->base_name + "'");
        }
        size = base->second;
        alignment = 8;
        const auto inherited = class_fields_.find(declaration->base_name);
        if (inherited != class_fields_.end()) {
            declaration->fields = inherited->second;
        }
    }

    std::vector<Field> fields;
    std::uint64_t own_size = 0;
    std::uint64_t own_alignment = 1;
    parse_field_group(fields, own_size, own_alignment, declaration->is_union);
    consume(TokenKind::RBrace, "'}'");

    const std::uint64_t start = size;
    for (auto& field : fields) {
        field.offset += start;
        declaration->fields.push_back(field);
    }
    size = start + own_size;
    if (own_alignment > alignment) {
        alignment = own_alignment;
    }
    declaration->size = align_up(size, alignment);
    consume(TokenKind::Semicolon, "';'");

    class_sizes_[declaration->name] = declaration->size;
    class_fields_[declaration->name] = declaration->fields;
    program.classes.push_back(std::move(declaration));
}

void Parser::parse_field_group(std::vector<Field>& fields, std::uint64_t& size,
                               std::uint64_t& alignment, bool is_union) {
    std::uint64_t offset = 0;

    while (!check(TokenKind::RBrace) && !check(TokenKind::End)) {
        while (check(TokenKind::KwStatic) || check(TokenKind::KwPublic) ||
               check(TokenKind::KwPrivate)) {
            advance_token();
        }

        // Anonymous nested class/union: its fields are injected in place.
        if ((check(TokenKind::KwUnion) || check(TokenKind::KwClass) ||
             check(TokenKind::KwStruct)) &&
            peek(1).kind == TokenKind::LBrace) {
            const bool nested_union = check(TokenKind::KwUnion);
            advance_token();
            consume(TokenKind::LBrace, "'{'");

            std::vector<Field> nested;
            std::uint64_t nested_size = 0;
            std::uint64_t nested_alignment = 1;
            parse_field_group(nested, nested_size, nested_alignment, nested_union);
            consume(TokenKind::RBrace, "'}'");
            consume(TokenKind::Semicolon, "';'");

            const std::uint64_t start = is_union ? 0 : align_up(offset, nested_alignment);
            for (auto& field : nested) {
                field.offset += start;
                fields.push_back(field);
            }
            if (!is_union) {
                offset = start + nested_size;
                size = offset;
            } else if (nested_size > size) {
                size = nested_size;
            }
            if (nested_alignment > alignment) {
                alignment = nested_alignment;
            }
            continue;
        }

        Type type = parse_type();
        do {
            const Token& name = consume(TokenKind::Identifier, "a field name");
            Type field_type = type;
            if (match(TokenKind::LBracket)) {
                field_type.array = true;
                if (!check(TokenKind::RBracket)) {
                    field_type.array_length =
                        consume(TokenKind::IntLiteral, "an array length").int_value;
                }
                consume(TokenKind::RBracket, "']'");
            }

            Field field;
            field.type = field_type;
            field.name = name.text;
            if (is_union) {
                field.offset = 0;
                const std::uint64_t field_size = type_size(field_type);
                if (field_size > size) {
                    size = field_size;
                }
                const std::uint64_t field_alignment = type_alignment(field_type);
                if (field_alignment > alignment) {
                    alignment = field_alignment;
                }
            } else {
                const std::uint64_t field_alignment = type_alignment(field_type);
                offset = align_up(offset, field_alignment);
                field.offset = offset;
                offset += type_size(field_type);
                size = offset;
                if (field_alignment > alignment) {
                    alignment = field_alignment;
                }
            }
            fields.push_back(field);
        } while (match(TokenKind::Comma));
        consume(TokenKind::Semicolon, "';'");
    }
}

void Parser::parse_extern(Program& program) {
    advance_token(); // extern
    if (check(TokenKind::StringLiteral)) {
        advance_token(); // "c"
    }
    Type type = parse_type();
    const Token& name = consume(TokenKind::Identifier, "a function name");
    auto function = parse_function(type, name);
    program.functions.push_back(std::move(function));
}

void Parser::parse_asm_extern(Program& program) {
    advance_token(); // _extern
    const Token& label = consume(TokenKind::Identifier, "an assembly label");
    Type type = parse_type();
    const Token& name = consume(TokenKind::Identifier, "a function name");
    auto function = parse_function(type, name);
    function->asm_name = label.text;
    program.functions.push_back(std::move(function));
}

Declarator Parser::parse_declarator_tail(Type type, const Token& name) {
    Declarator declarator;
    declarator.type = type;
    declarator.name = name.text;

    if (match(TokenKind::LBracket)) {
        declarator.type.array = true;
        if (!check(TokenKind::RBracket)) {
            const Token& length = consume(TokenKind::IntLiteral, "an array length");
            declarator.type.array_length = length.int_value;
        }
        consume(TokenKind::RBracket, "']'");
    }

    if (match(TokenKind::Assign)) {
        if (match(TokenKind::LBrace)) {
            while (!check(TokenKind::RBrace) && !check(TokenKind::End)) {
                declarator.init_list.push_back(parse_expression());
                if (!match(TokenKind::Comma)) {
                    break;
                }
            }
            consume(TokenKind::RBrace, "'}'");
        } else {
            declarator.init = parse_expression();
        }
    }
    return declarator;
}

std::unique_ptr<FunctionDecl> Parser::parse_function(Type return_type, const Token& name) {
    auto function = std::make_unique<FunctionDecl>();
    function->return_type = return_type;
    function->name = name.text;
    function->loc = name.loc;

    consume(TokenKind::LParen, "'('");
    if (match(TokenKind::Ellipsis)) {
        function->variadic = true;
    } else if (!check(TokenKind::RParen)) {
        do {
            Param param;
            if (check(TokenKind::Ellipsis)) {
                advance_token();
                function->variadic = true;
                break;
            }
            param.type = parse_type();
            // Tolerate the documentation's `I64, i2` typo.
            if (check(TokenKind::Comma) && peek(1).kind == TokenKind::Identifier) {
                advance_token();
            }

            // Function pointer parameter: I64 (*proc)(I64).
            if (check(TokenKind::LParen) && peek(1).kind == TokenKind::Star) {
                advance_token();
                advance_token();
                const Token& param_name =
                    consume(TokenKind::Identifier, "a parameter name");
                param.name = param_name.text;
                consume(TokenKind::RParen, "')'");
                consume(TokenKind::LParen, "'('");
                while (!check(TokenKind::RParen) && !check(TokenKind::End)) {
                    (void)parse_type();
                    if (check(TokenKind::Identifier)) {
                        advance_token();
                    }
                    if (!match(TokenKind::Comma)) {
                        break;
                    }
                }
                consume(TokenKind::RParen, "')'");
                param.type.pointer = 1;
                function->params.push_back(std::move(param));
                continue;
            }

            const Token& param_name = consume(TokenKind::Identifier, "a parameter name");
            param.name = param_name.text;
            // HolyC default arguments, e.g. U8 *name = "Bob".
            if (match(TokenKind::Assign)) {
                param.default_value = parse_expression();
            }
            function->params.push_back(std::move(param));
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
    while (check(TokenKind::KwStatic) || check(TokenKind::KwPublic) ||
           check(TokenKind::KwPrivate)) {
        advance_token();
    }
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
    if (match(TokenKind::KwSwitch)) {
        return parse_switch();
    }
    if (check(TokenKind::KwAsm)) {
        const Token& token = advance_token();
        auto stmt = make_stmt(StmtKind::Asm, token.loc);
        stmt->asm_text = token.text;
        return stmt;
    }
    if (match(TokenKind::KwGoto)) {
        auto stmt = make_stmt(StmtKind::Goto, peek().loc);
        const Token& target = consume(TokenKind::Identifier, "a label");
        stmt->label = target.text;
        consume(TokenKind::Semicolon, "';'");
        return stmt;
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
    if (is_type_start(peek().kind)) {
        return parse_local_declaration();
    }
    // A label: `done:`
    if (check(TokenKind::Identifier) && peek(1).kind == TokenKind::Colon) {
        const Token& name = advance_token();
        advance_token();
        auto stmt = make_stmt(StmtKind::Label, name.loc);
        stmt->label = name.text;
        return stmt;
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
    Type type = parse_type();

    // Function pointer declarator: `U0 (*fp)() = &Hi;`.
    if (check(TokenKind::LParen) && peek(1).kind == TokenKind::Star) {
        advance_token();
        advance_token();
        const Token& name = consume(TokenKind::Identifier, "a variable name");
        consume(TokenKind::RParen, "')'");
        consume(TokenKind::LParen, "'('");
        while (!check(TokenKind::RParen) && !check(TokenKind::End)) {
            (void)parse_type();
            if (check(TokenKind::Identifier)) {
                advance_token();
            }
            if (!match(TokenKind::Comma)) {
                break;
            }
        }
        consume(TokenKind::RParen, "')'");

        Declarator declarator;
        declarator.type = type;
        declarator.type.pointer = 1;
        declarator.name = name.text;
        if (match(TokenKind::Assign)) {
            declarator.init = parse_expression();
        }
        stmt->decls.push_back(std::move(declarator));
        consume(TokenKind::Semicolon, "';'");
        return stmt;
    }

    do {
        const Token& name = consume(TokenKind::Identifier, "a variable name");
        stmt->decls.push_back(parse_declarator_tail(type, name));
    } while (match(TokenKind::Comma));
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
    } else if (is_type_start(peek().kind)) {
        auto init = make_stmt(StmtKind::Decl, peek().loc);
        Type base = parse_type();
        const Token& name = consume(TokenKind::Identifier, "a variable name");
        init->decls.push_back(parse_declarator_tail(base, name));

        if (match(TokenKind::Colon)) {
            // Range-for: for (auto it : arr)
            stmt->kind = StmtKind::ForEach;
            stmt->init = std::move(init);
            stmt->expr = parse_expression();
            consume(TokenKind::RParen, "')'");
            stmt->body = parse_statement();
            return stmt;
        }

        while (match(TokenKind::Comma)) {
            const Token& next = consume(TokenKind::Identifier, "a variable name");
            init->decls.push_back(parse_declarator_tail(base, next));
        }
        consume(TokenKind::Semicolon, "';'");
        stmt->init = std::move(init);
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

std::unique_ptr<Stmt> Parser::parse_switch() {
    auto stmt = make_stmt(StmtKind::Switch, peek().loc);
    if (match(TokenKind::LBracket)) {
        stmt->cond = parse_expression();
        consume(TokenKind::RBracket, "']'");
    } else {
        consume(TokenKind::LParen, "'('");
        stmt->cond = parse_expression();
        consume(TokenKind::RParen, "')'");
    }
    consume(TokenKind::LBrace, "'{'");

    std::int64_t next_value = 0;
    while (!check(TokenKind::RBrace) && !check(TokenKind::End)) {
        SwitchCase current;
        current.low = next_value;
        current.high = next_value;

        if (match(TokenKind::KwCase)) {
            if (!match(TokenKind::Colon)) {
                const Token& first = consume(TokenKind::IntLiteral, "a case value");
                current.low = static_cast<std::int64_t>(first.int_value);
                current.high = current.low;
                if (match(TokenKind::Ellipsis)) {
                    const Token& last = consume(TokenKind::IntLiteral, "a range end");
                    current.high = static_cast<std::int64_t>(last.int_value);
                }
                consume(TokenKind::Colon, "':'");
            }
            next_value = current.high + 1;
        } else if (match(TokenKind::KwDefault)) {
            consume(TokenKind::Colon, "':'");
            current.is_default = true;
        } else {
            fail(peek(), "expected 'case' or 'default'");
        }

        while (!check(TokenKind::KwCase) && !check(TokenKind::KwDefault) &&
               !check(TokenKind::RBrace) && !check(TokenKind::End)) {
            current.body.push_back(parse_statement());
        }
        stmt->cases.push_back(std::move(current));
    }
    consume(TokenKind::RBrace, "'}'");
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

    if (match(TokenKind::Question)) {
        auto expr = make_expr(ExprKind::Ternary, lhs->loc);
        expr->cond = std::move(lhs);
        expr->lhs = parse_assignment();
        consume(TokenKind::Colon, "':'");
        expr->rhs = parse_assignment();
        return expr;
    }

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
        if (check(TokenKind::LParen) && is_type_at(1)) {
            advance_token();
            expr->cast_type = parse_type();
            consume(TokenKind::RParen, "')'");
        } else {
            expr->lhs = parse_unary();
        }
        return expr;
    }

    if (check(TokenKind::LParen) && is_type_at(1)) {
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

            // Postfix cast: `value(Type)`, e.g. `argv[i](I64)`.
            if (is_type_at(0)) {
                Type cast_type = parse_type();
                consume(TokenKind::RParen, "')'");
                auto cast = make_expr(ExprKind::Cast, open.loc);
                cast->cast_type = cast_type;
                cast->lhs = std::move(expr);
                expr = std::move(cast);
                continue;
            }

            auto call = make_expr(ExprKind::Call, open.loc);
            if (expr->kind == ExprKind::Var) {
                call->name = expr->name;
            }
            call->lhs = std::move(expr);
            if (!check(TokenKind::RParen)) {
                while (true) {
                    // HolyC lets a call omit an argument in place: Test(,3).
                    if (check(TokenKind::Comma) || check(TokenKind::RParen)) {
                        call->args.push_back(nullptr);
                    } else {
                        call->args.push_back(parse_expression());
                    }
                    if (!match(TokenKind::Comma)) {
                        break;
                    }
                }
            }
            consume(TokenKind::RParen, "')'");
            expr = std::move(call);
            continue;
        }
        if (check(TokenKind::Dot) || check(TokenKind::Arrow)) {
            const bool arrow = check(TokenKind::Arrow);
            // HolyC-style postfix cast: `value.ToU8`.
            if (!arrow && peek(1).kind == TokenKind::Identifier &&
                peek(1).text.rfind("To", 0) == 0) {
                Type cast_type;
                if (base_type_from_name(peek(1).text.substr(2), cast_type)) {
                    advance_token();
                    const Token& cast_token = advance_token();
                    auto cast = make_expr(ExprKind::Cast, cast_token.loc);
                    cast->cast_type = cast_type;
                    cast->lhs = std::move(expr);
                    expr = std::move(cast);
                    continue;
                }
            }
            advance_token();
            const Token& member_name = consume(TokenKind::Identifier, "a member name");
            auto member = make_expr(ExprKind::Member, member_name.loc);
            member->arrow = arrow;
            member->name = member_name.text;
            member->lhs = std::move(expr);
            expr = std::move(member);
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
    if (check(TokenKind::FloatLiteral)) {
        const Token& token = advance_token();
        auto expr = make_expr(ExprKind::Float, token.loc);
        expr->float_value = token.float_value;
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
