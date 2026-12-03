#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "holycc/diag.hpp"

namespace holycc {

enum class BaseType { Auto, Void, Bool, I8, I16, I32, I64, U8, U16, U32, U64, F64 };

struct Type {
    BaseType base = BaseType::I64;
    int pointer = 0;
    bool array = false;
    std::uint64_t array_length = 0;
    std::string class_name;
    std::uint64_t class_size = 0;

    Type() = default;
    Type(BaseType base_type, int pointer_depth, bool is_array = false,
         std::uint64_t length = 0)
        : base(base_type), pointer(pointer_depth), array(is_array), array_length(length) {}

    [[nodiscard]] bool is_array() const { return array; }
    [[nodiscard]] bool is_pointer() const { return pointer > 0 || is_array(); }
    [[nodiscard]] bool is_class() const { return !class_name.empty(); }
};

[[nodiscard]] inline std::uint64_t base_size(BaseType base) {
    switch (base) {
    case BaseType::Auto: return 8;
    case BaseType::Void: return 0;
    case BaseType::Bool: return 1;
    case BaseType::I8:
    case BaseType::U8: return 1;
    case BaseType::I16:
    case BaseType::U16: return 2;
    case BaseType::I32:
    case BaseType::U32: return 4;
    case BaseType::I64:
    case BaseType::U64:
    case BaseType::F64: return 8;
    }
    return 8;
}

[[nodiscard]] inline bool is_signed_base(BaseType base) {
    return base == BaseType::I8 || base == BaseType::I16 || base == BaseType::I32 ||
           base == BaseType::I64;
}

[[nodiscard]] inline std::uint64_t scalar_size(const Type& type) {
    if (type.is_class()) {
        return type.class_size;
    }
    return base_size(type.base);
}

[[nodiscard]] inline std::uint64_t align_up(std::uint64_t value, std::uint64_t alignment) {
    if (alignment == 0) {
        return value;
    }
    return (value + alignment - 1) & ~(alignment - 1);
}

[[nodiscard]] inline std::uint64_t type_alignment(const Type& type) {
    if (type.is_array()) {
        Type element = type;
        element.array = false;
        element.array_length = 0;
        return type_alignment(element);
    }
    if (type.pointer > 0) {
        return 8;
    }
    const std::uint64_t size = scalar_size(type);
    return size > 8 ? 8 : (size == 0 ? 1 : size);
}

[[nodiscard]] inline std::uint64_t type_size(const Type& type) {
    if (type.is_array()) {
        const std::uint64_t element = type.pointer > 0 ? 8 : scalar_size(type);
        return element * type.array_length;
    }
    if (type.pointer > 0) {
        return 8;
    }
    return scalar_size(type);
}

enum class UnaryOp { Neg, Not, BitNot, Deref, AddrOf, PreInc, PreDec, PostInc, PostDec };

enum class BinaryOp {
    Add, Sub, Mul, Div, Mod, Shl, Shr, BitAnd, BitOr, BitXor,
    Lt, Gt, Le, Ge, Eq, Ne, LogAnd, LogOr
};

enum class AssignOp { Assign, Add, Sub, Mul, Div, Mod, Shl, Shr, BitAnd, BitOr, BitXor };

enum class ExprKind {
    Int, Float, Str, Char, Var, Unary, Binary, Assign, Call, Index, Member, Cast,
    Sizeof, Ternary
};

struct Expr {
    ExprKind kind = ExprKind::Int;
    SourceLoc loc;

    std::uint64_t int_value = 0;
    double float_value = 0.0;
    std::string text;
    std::string name;

    UnaryOp unary_op = UnaryOp::Neg;
    BinaryOp binary_op = BinaryOp::Add;
    AssignOp assign_op = AssignOp::Assign;

    Type cast_type;

    // member access: a.b (arrow=false) or a->b (arrow=true)
    bool arrow = false;

    std::unique_ptr<Expr> lhs;
    std::unique_ptr<Expr> rhs;
    // Condition of the conditional operator: `cond ? lhs : rhs`.
    std::unique_ptr<Expr> cond;
    // Third operand of the conditional operator: `cond ? lhs : rhs`.
    std::unique_ptr<Expr> third;
    std::vector<std::unique_ptr<Expr>> args;
};

enum class StmtKind {
    Block, Expr, Decl, Print, If, While, For, ForEach, DoWhile, Switch, Goto, Label,
    Break, Continue, Return, Empty, Asm
};

struct Stmt;

struct SwitchCase {
    std::int64_t low = 0;
    std::int64_t high = 0;
    bool is_default = false;
    std::vector<std::unique_ptr<Stmt>> body;
};

struct Declarator {
    Type type;
    std::string name;
    std::unique_ptr<Expr> init;
    std::vector<std::unique_ptr<Expr>> init_list;
    std::int64_t offset = 0;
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

    // One statement can declare several variables: `I64 i, j = 2, k;`
    std::vector<Declarator> decls;

    // switch cases, in source order
    std::vector<SwitchCase> cases;

    // goto/label target
    std::string label;

    // raw assembly from an `asm { ... }` statement
    std::string asm_text;

    // hidden slots for range-for (pointer and index)
    std::int64_t aux_offset = 0;
    std::int64_t index_offset = 0;

    std::unique_ptr<Stmt> init;
    std::unique_ptr<Stmt> then_branch;
    std::unique_ptr<Stmt> else_branch;
    std::unique_ptr<Stmt> body;

    std::int64_t offset = 0;
};

struct Param {
    Type type;
    std::string name;
    std::unique_ptr<Expr> default_value;
};

struct FunctionDecl {
    Type return_type;
    std::string name;
    std::vector<Param> params;
    std::unique_ptr<Stmt> body;
    SourceLoc loc;
    bool variadic = false;
    // For declarations bound to a raw assembly label: `_extern _ADD I64 Add(...)`.
    std::string asm_name;
};

struct GlobalDecl {
    std::vector<Declarator> decls;
    SourceLoc loc;
};

struct Field {
    Type type;
    std::string name;
    std::uint64_t offset = 0;
};

struct ClassDecl {
    std::string name;
    std::string base_name;
    bool is_union = false;
    std::vector<Field> fields;
    std::uint64_t size = 0;
    SourceLoc loc;
};

struct Program {
    std::vector<std::unique_ptr<FunctionDecl>> functions;
    std::vector<std::unique_ptr<GlobalDecl>> globals;
    std::vector<std::unique_ptr<ClassDecl>> classes;
    std::vector<std::unique_ptr<Stmt>> top_level;
    // Raw NASM text from `asm { ... }` blocks.
    std::vector<std::string> asm_blocks;
};

} // namespace holycc
