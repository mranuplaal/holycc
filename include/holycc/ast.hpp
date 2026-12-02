#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "holycc/diag.hpp"

namespace holycc {

enum class BaseType { Void, Bool, I8, I16, I32, I64, U8, U16, U32, U64 };

struct Type {
    BaseType base = BaseType::I64;
    int pointer = 0;
    std::uint64_t array_length = 0;

    [[nodiscard]] bool is_array() const { return array_length > 0; }
    [[nodiscard]] bool is_pointer() const { return pointer > 0 || is_array(); }
};

[[nodiscard]] inline std::uint64_t base_size(BaseType base) {
    switch (base) {
    case BaseType::Void: return 0;
    case BaseType::Bool: return 1;
    case BaseType::I8:
    case BaseType::U8: return 1;
    case BaseType::I16:
    case BaseType::U16: return 2;
    case BaseType::I32:
    case BaseType::U32: return 4;
    case BaseType::I64:
    case BaseType::U64: return 8;
    }
    return 8;
}

[[nodiscard]] inline bool is_signed_base(BaseType base) {
    return base == BaseType::I8 || base == BaseType::I16 || base == BaseType::I32 ||
           base == BaseType::I64;
}

[[nodiscard]] inline std::uint64_t type_size(const Type& type) {
    if (type.is_array()) {
        return base_size(type.base) * type.array_length;
    }
    if (type.pointer > 0) {
        return 8;
    }
    return base_size(type.base);
}

enum class UnaryOp { Neg, Not, BitNot, Deref, AddrOf, PreInc, PreDec, PostInc, PostDec };

enum class BinaryOp {
    Add, Sub, Mul, Div, Mod, Shl, Shr, BitAnd, BitOr, BitXor,
    Lt, Gt, Le, Ge, Eq, Ne, LogAnd, LogOr
};

enum class AssignOp { Assign, Add, Sub, Mul, Div, Mod, Shl, Shr, BitAnd, BitOr, BitXor };

enum class ExprKind { Int, Str, Char, Var, Unary, Binary, Assign, Call, Index, Cast, Sizeof };

struct Expr {
    ExprKind kind = ExprKind::Int;
    SourceLoc loc;

    std::uint64_t int_value = 0;
    std::string text;
    std::string name;

    UnaryOp unary_op = UnaryOp::Neg;
    BinaryOp binary_op = BinaryOp::Add;
    AssignOp assign_op = AssignOp::Assign;

    Type cast_type;

    std::unique_ptr<Expr> lhs;
    std::unique_ptr<Expr> rhs;
    std::vector<std::unique_ptr<Expr>> args;
};

enum class StmtKind {
    Block, Expr, Decl, Print, If, While, For, DoWhile, Break, Continue, Return, Empty
};

struct Stmt {
    StmtKind kind = StmtKind::Empty;
    SourceLoc loc;

    std::vector<std::unique_ptr<Stmt>> stmts;

    std::unique_ptr<Expr> expr;
    std::unique_ptr<Expr> cond;
    std::unique_ptr<Expr> step;
    std::unique_ptr<Expr> init_expr;

    // Arguments of a HolyC implicit print: `"fmt", a, b;`
    std::vector<std::unique_ptr<Expr>> args;

    std::unique_ptr<Stmt> init;
    std::unique_ptr<Stmt> then_branch;
    std::unique_ptr<Stmt> else_branch;
    std::unique_ptr<Stmt> body;

    Type decl_type;
    std::string decl_name;
    std::int64_t offset = 0;
};

struct FunctionDecl {
    Type return_type;
    std::string name;
    std::vector<std::pair<Type, std::string>> params;
    std::unique_ptr<Stmt> body;
    SourceLoc loc;
};

struct GlobalDecl {
    Type type;
    std::string name;
    std::unique_ptr<Expr> init;
    SourceLoc loc;
};

struct Program {
    std::vector<std::unique_ptr<FunctionDecl>> functions;
    std::vector<std::unique_ptr<GlobalDecl>> globals;
    std::vector<std::unique_ptr<Stmt>> top_level;
};

} // namespace holycc
