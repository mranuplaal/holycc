#include "holycc/codegen.hpp"

#include <cstring>
#include <functional>
#include <unordered_set>
#include <utility>

namespace holycc {
namespace {

Type decay(const Type& type) {
    Type result = type;
    if (result.is_array()) {
        result.array = false;
        result.array_length = 0;
        ++result.pointer;
    }
    return result;
}

Type element_type(const Type& type) {
    Type result = decay(type);
    if (result.pointer > 0) {
        --result.pointer;
    }
    return result;
}

Type pointer_to(const Type& type) {
    Type result = decay(type);
    ++result.pointer;
    return result;
}

bool is_float_type(const Type& type) {
    return !type.is_class() && type.pointer == 0 && !type.is_array() &&
           type.base == BaseType::F64;
}

std::uint64_t double_bits(double value) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint64_t mask_for_size(std::uint64_t size) {
    if (size >= 8) {
        return ~static_cast<std::uint64_t>(0);
    }
    return (static_cast<std::uint64_t>(1) << (size * 8)) - 1;
}

// Folds integer constant expressions such as `-1` or `1 << 10`.
bool const_int(const Expr* expr, std::uint64_t& value) {    if (expr == nullptr) {
        return false;
    }
    switch (expr->kind) {
    case ExprKind::Int:
    case ExprKind::Char:
        value = expr->int_value;
        return true;
    case ExprKind::Cast:
        return const_int(expr->lhs.get(), value);
    case ExprKind::Unary: {
        std::uint64_t inner = 0;
        if (!const_int(expr->lhs.get(), inner)) {
            return false;
        }
        switch (expr->unary_op) {
        case UnaryOp::Neg:
            value = static_cast<std::uint64_t>(-static_cast<std::int64_t>(inner));
            return true;
        case UnaryOp::Not:
            value = inner == 0 ? 1 : 0;
            return true;
        case UnaryOp::BitNot:
            value = ~inner;
            return true;
        default:
            return false;
        }
    }
    case ExprKind::Binary: {
        std::uint64_t lhs = 0;
        std::uint64_t rhs = 0;
        if (!const_int(expr->lhs.get(), lhs) || !const_int(expr->rhs.get(), rhs)) {
            return false;
        }
        const std::int64_t slhs = static_cast<std::int64_t>(lhs);
        const std::int64_t srhs = static_cast<std::int64_t>(rhs);
        switch (expr->binary_op) {
        case BinaryOp::Add: value = lhs + rhs; return true;
        case BinaryOp::Sub: value = lhs - rhs; return true;
        case BinaryOp::Mul: value = lhs * rhs; return true;
        case BinaryOp::Div:
            if (srhs == 0) return false;
            value = static_cast<std::uint64_t>(slhs / srhs);
            return true;
        case BinaryOp::Mod:
            if (srhs == 0) return false;
            value = static_cast<std::uint64_t>(slhs % srhs);
            return true;
        case BinaryOp::Shl: value = lhs << (rhs & 63); return true;
        case BinaryOp::Shr: value = lhs >> (rhs & 63); return true;
        case BinaryOp::BitAnd: value = lhs & rhs; return true;
        case BinaryOp::BitOr: value = lhs | rhs; return true;
        case BinaryOp::BitXor: value = lhs ^ rhs; return true;
        case BinaryOp::Lt: value = slhs < srhs; return true;
        case BinaryOp::Gt: value = slhs > srhs; return true;
        case BinaryOp::Le: value = slhs <= srhs; return true;
        case BinaryOp::Ge: value = slhs >= srhs; return true;
        case BinaryOp::Eq: value = lhs == rhs; return true;
        case BinaryOp::Ne: value = lhs != rhs; return true;
        case BinaryOp::LogAnd: value = (lhs != 0 && rhs != 0); return true;
        case BinaryOp::LogOr: value = (lhs != 0 || rhs != 0); return true;
        }
        return false;
    }
    case ExprKind::Ternary: {
        std::uint64_t condition = 0;
        if (!const_int(expr->cond.get(), condition)) {
            return false;
        }
        return const_int(condition != 0 ? expr->lhs.get() : expr->rhs.get(), value);
    }
    default:
        return false;
    }
}

} // namespace

CodeGenerator::CodeGenerator(Program& program, Diagnostics& diagnostics)
    : program_(program), diagnostics_(diagnostics) {}

void CodeGenerator::error(SourceLoc loc, const std::string& message) {
    diagnostics_.error(loc, message);
}

void CodeGenerator::collect() {
    for (const auto& declaration : program_.classes) {
        classes_[declaration->name] = declaration.get();
    }

    // Print is the TempleOS name; our runtime maps it to printf.
    functions_["Print"] = FunctionInfo{Type{BaseType::I64, 0, 0}, {}, true, true, {}};
    functions_["Printf"] = FunctionInfo{Type{BaseType::I64, 0, 0}, {}, true, true, {}};
    functions_["PutS"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                      {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["PutI64"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                        {Type{BaseType::I64, 0, 0}}, false, true, {}};
    functions_["PutChar"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                         {Type{BaseType::U8, 0, 0}}, false, true, {}};
    functions_["Malloc"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U64, 0, 0}}, false, true, {}};
    functions_["MAlloc"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U64, 0, 0}}, false, true, {}};
    functions_["ReAlloc"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                         {Type{BaseType::U8, 1, 0}, Type{BaseType::U64, 0, 0}},
                                         false, true, {}};
    functions_["Free"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                      {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["PutChars"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                          {Type{BaseType::U8, 0, 0}}, false, true, {}};
    functions_["Exit"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                      {Type{BaseType::I64, 0, 0}}, false, true, {}};

    // Core libholy: the userspace part of the HolyC standard library.
    functions_["StrLen"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                        {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["StrCpy"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}},
                                        false, true, {}};
    functions_["StrNCpy"] = FunctionInfo{
        Type{BaseType::U8, 1, 0},
        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}},
        false, true, {}};
    functions_["StrCmp"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}},
                                        false, true, {}};
    functions_["StrNCmp"] = FunctionInfo{
        Type{BaseType::I64, 0, 0},
        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}},
        false, true, {}};
    functions_["StrCat"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}},
                                        false, true, {}};
    functions_["StrChr"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}},
                                        false, true, {}};
    functions_["StrStr"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}},
                                        false, true, {}};
    functions_["StrDup"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["StrUpper"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                          {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["StrLower"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                          {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["MemCpy"] = FunctionInfo{
        Type{BaseType::U8, 1, 0},
        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}},
        false, true, {}};
    functions_["MemSet"] = FunctionInfo{
        Type{BaseType::U8, 1, 0},
        {Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}, Type{BaseType::I64, 0, 0}},
        false, true, {}};
    functions_["MemCmp"] = FunctionInfo{
        Type{BaseType::I64, 0, 0},
        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}},
        false, true, {}};
    functions_["CAlloc"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U64, 0, 0}}, false, true, {}};
    functions_["MemMove"] = FunctionInfo{
        Type{BaseType::U8, 1, 0},
        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}, Type{BaseType::I64, 0, 0}},
        false, true, {}};
    functions_["AtoI"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                      {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["AtoF"] = FunctionInfo{Type{BaseType::F64, 0, 0},
                                      {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["SPrint"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                        {Type{BaseType::U8, 1, 0}, Type{BaseType::U8, 1, 0}},
                                        true, true, {}};
    functions_["MSize"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                       {Type{BaseType::U8, 1, 0}}, false, true, {}};
    functions_["AbsI64"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                        {Type{BaseType::I64, 0, 0}}, false, true, {}};
    // NASM reserves the bare name Abs, so the symbol is AbsI64.
    functions_["Abs"] = FunctionInfo{Type{BaseType::I64, 0, 0},
                                     {Type{BaseType::I64, 0, 0}}, false, true, {}};
    functions_["Abs"].asm_name = "AbsI64";
    functions_["MinI64"] = FunctionInfo{
        Type{BaseType::I64, 0, 0},
        {Type{BaseType::I64, 0, 0}, Type{BaseType::I64, 0, 0}}, false, true, {}};
    functions_["MaxI64"] = FunctionInfo{
        Type{BaseType::I64, 0, 0},
        {Type{BaseType::I64, 0, 0}, Type{BaseType::I64, 0, 0}}, false, true, {}};
    functions_["Sqrt"] = FunctionInfo{Type{BaseType::F64, 0, 0},
                                      {Type{BaseType::F64, 0, 0}}, false, true, {}};
    functions_["Sin"] = FunctionInfo{Type{BaseType::F64, 0, 0},
                                     {Type{BaseType::F64, 0, 0}}, false, true, {}};
    functions_["Cos"] = FunctionInfo{Type{BaseType::F64, 0, 0},
                                     {Type{BaseType::F64, 0, 0}}, false, true, {}};
    functions_["Pow"] = FunctionInfo{
        Type{BaseType::F64, 0, 0},
        {Type{BaseType::F64, 0, 0}, Type{BaseType::F64, 0, 0}}, false, true, {}};
    for (const char* name : {"Tan", "Asin", "Acos", "Atan", "Sinh", "Cosh", "Tanh",
                             "Exp", "Log", "Log10", "Log2", "Fabs", "Floor",
                             "Ceil", "Round", "Trunc", "Cbrt"}) {
        functions_[name] = FunctionInfo{Type{BaseType::F64, 0, 0},
                                        {Type{BaseType::F64, 0, 0}}, false, true, {}};
    }
    for (const char* name : {"Atan2", "Fmod", "Hypot"}) {
        functions_[name] = FunctionInfo{
            Type{BaseType::F64, 0, 0},
            {Type{BaseType::F64, 0, 0}, Type{BaseType::F64, 0, 0}}, false, true, {}};
    }

    for (const auto& function : program_.functions) {
        if (functions_.count(function->name) != 0) {
            error(function->loc, "redefinition of '" + function->name + "'");
            continue;
        }
        FunctionInfo info;
        info.return_type = function->return_type;
        info.defined = function->body != nullptr;
        info.variadic = function->variadic;
        info.holyc_variadic = function->variadic;
        info.asm_name = function->asm_name;
        for (const auto& param : function->params) {
            info.params.push_back(param.type);
            info.defaults.push_back(param.default_value.get());
        }
        functions_[function->name] = info;
    }

    // `auto` return types are inferred from the function's return statements.
    for (auto& function : program_.functions) {
        if (function->return_type.base == BaseType::Auto) {
            infer_auto_return(*function);
            const auto found = functions_.find(function->name);
            if (found != functions_.end()) {
                found->second.return_type = function->return_type;
            }
        }
    }

    for (const auto& global : program_.globals) {
        for (const auto& declarator : global->decls) {
            if (globals_.count(declarator.name) != 0 ||
                functions_.count(declarator.name) != 0) {
                error(global->loc, "redefinition of '" + declarator.name + "'");
                continue;
            }
            globals_[declarator.name] = VarInfo{resolve_type(declarator), 0, true};
        }
    }

    // HolyC has no main(): code outside functions runs at start-up, in order.
    // A file may define Main and call it with `Main;`, but nothing is implicit.
}

const Field* CodeGenerator::find_field(const Type& type, const std::string& name) const {
    Type base = type;
    if (base.is_array()) {
        base = element_type(base);
    }
    if (base.pointer > 0) {
        base = element_type(base);
    }
    if (!base.is_class()) {
        return nullptr;
    }
    const auto found = classes_.find(base.class_name);
    if (found == classes_.end()) {
        return nullptr;
    }
    for (const Field& field : found->second->fields) {
        if (field.name == name) {
            return &field;
        }
    }
    return nullptr;
}

Type CodeGenerator::member_type(const Expr* expr) const {
    Type base = type_of(expr->lhs.get());
    if (expr->arrow || base.pointer > 0) {
        base = element_type(base);
    }
    if (base.is_array()) {
        base = element_type(base);
    }
    const Field* field = find_field(base, expr->name);
    return field != nullptr ? field->type : Type{BaseType::I64, 0, 0};
}

void CodeGenerator::infer_auto_return(FunctionDecl& function) {
    std::unordered_map<std::string, Type> vars;
    for (const auto& param : function.params) {
        vars[param.name] = param.type;
    }

    std::function<Type(const Expr*)> infer = [&](const Expr* expr) -> Type {
        if (expr == nullptr) {
            return Type{BaseType::Void, 0, 0};
        }
        switch (expr->kind) {
        case ExprKind::Int:
        case ExprKind::Char:
            return Type{BaseType::I64, 0, 0};
        case ExprKind::Float:
            return Type{BaseType::F64, 0, 0};
        case ExprKind::Str:
            return Type{BaseType::U8, 1, 0};
        case ExprKind::Var: {
            const auto found = vars.find(expr->name);
            if (found != vars.end()) {
                return found->second;
            }
            const auto global = globals_.find(expr->name);
            if (global != globals_.end()) {
                return global->second.type;
            }
            return Type{BaseType::I64, 0, 0};
        }
        case ExprKind::Unary:
            switch (expr->unary_op) {
            case UnaryOp::Deref:
                return element_type(infer(expr->lhs.get()));
            case UnaryOp::AddrOf:
                return pointer_to(infer(expr->lhs.get()));
            default:
                return infer(expr->lhs.get());
            }
        case ExprKind::Binary: {
            switch (expr->binary_op) {
            case BinaryOp::Lt:
            case BinaryOp::Gt:
            case BinaryOp::Le:
            case BinaryOp::Ge:
            case BinaryOp::Eq:
            case BinaryOp::Ne:
            case BinaryOp::LogAnd:
            case BinaryOp::LogOr:
                return Type{BaseType::Bool, 0, 0};
            default:
                break;
            }
            const Type left = infer(expr->lhs.get());
            if (left.is_pointer()) {
                return decay(left);
            }
            const Type right = infer(expr->rhs.get());
            if (right.is_pointer()) {
                return decay(right);
            }
            if (is_float_type(left) || is_float_type(right)) {
                return Type{BaseType::F64, 0, 0};
            }
            return left;
        }
        case ExprKind::Assign:
            return infer(expr->lhs.get());
        case ExprKind::Call: {
            if (!expr->name.empty()) {
                const auto found = functions_.find(expr->name);
                if (found != functions_.end()) {
                    return found->second.return_type;
                }
            }
            if (expr->lhs != nullptr) {
                const Type callee = infer(expr->lhs.get());
                if (callee.pointer > 0) {
                    return element_type(callee);
                }
            }
            return Type{BaseType::I64, 0, 0};
        }
        case ExprKind::Index:
            return element_type(infer(expr->lhs.get()));
        case ExprKind::Member: {
            Type base = infer(expr->lhs.get());
            if (expr->arrow || base.pointer > 0) {
                base = element_type(base);
            }
            const Field* field = find_field(base, expr->name);
            return field != nullptr ? field->type : Type{BaseType::I64, 0, 0};
        }
        case ExprKind::Cast:
            return expr->cast_type;
        case ExprKind::Sizeof:
            return Type{BaseType::U64, 0, 0};
        case ExprKind::Ternary:
            return infer(expr->lhs.get());
        }
        return Type{BaseType::I64, 0, 0};
    };

    Type result{BaseType::Void, 0, 0};
    bool found_return = false;

    std::function<void(const Stmt*)> walk = [&](const Stmt* stmt) {
        if (stmt == nullptr) {
            return;
        }
        switch (stmt->kind) {
        case StmtKind::Decl:
            for (const auto& declarator : stmt->decls) {
                Type type = declarator.type;
                if (type.base == BaseType::Auto) {
                    type = declarator.init ? infer(declarator.init.get())
                                           : Type{BaseType::I64, 0, 0};
                }
                vars[declarator.name] = type;
            }
            break;
        case StmtKind::Block:
            for (const auto& child : stmt->stmts) {
                walk(child.get());
            }
            break;
        case StmtKind::If:
            walk(stmt->then_branch.get());
            walk(stmt->else_branch.get());
            break;
        case StmtKind::While:
        case StmtKind::DoWhile:
            walk(stmt->body.get());
            break;
        case StmtKind::For:
            walk(stmt->init.get());
            walk(stmt->body.get());
            break;
        case StmtKind::ForEach:
            walk(stmt->init.get());
            walk(stmt->body.get());
            break;
        case StmtKind::Switch:
            for (const auto& current : stmt->cases) {
                for (const auto& child : current.body) {
                    walk(child.get());
                }
            }
            break;
        case StmtKind::Return:
            if (!found_return && stmt->expr) {
                result = infer(stmt->expr.get());
                found_return = true;
            }
            break;
        default:
            break;
        }
    };

    walk(function.body.get());
    function.return_type = result;
}

void CodeGenerator::emit_global(GlobalDecl& global) {
    for (auto& declarator : global.decls) {
        const Type type = resolve_type(declarator);
        const std::uint64_t size = type_size(type);
        if (size == 0) {
            error(global.loc, "global '" + declarator.name + "' has an incomplete type");
            continue;
        }

        const bool has_list = !declarator.init_list.empty();
        const bool has_string = declarator.init && declarator.init->kind == ExprKind::Str;

        if (!declarator.init && !has_list) {
            bss_ << declarator.name << ": resb " << size << "\n";
            continue;
        }

        if (type.is_array()) {
            data_ << declarator.name << ":";
            const Type element = element_type(type);
            const std::uint64_t element_size = type_size(element);
            const char* directive = element_size == 1   ? " db "
                                    : element_size == 2 ? " dw "
                                    : element_size == 4 ? " dd "
                                                        : " dq ";
            data_ << "\n";
            for (std::uint64_t i = 0; i < type.array_length; ++i) {
                std::uint64_t value = 0;
                if (has_list) {
                    if (i < declarator.init_list.size()) {
                        const Expr* init = declarator.init_list[i].get();
                        if (!const_int(init, value)) {
                            error(init->loc,
                                  "global array initializer must be an integer constant");
                            return;
                        }
                    }
                } else if (has_string && element_size == 1) {
                    if (i < declarator.init->text.size()) {
                        value = static_cast<unsigned char>(declarator.init->text[i]);
                    }
                } else if (has_string) {
                    error(declarator.init->loc, "string initializer requires a U8 array");
                    return;
                }
                data_ << directive << (value & mask_for_size(element_size)) << "\n";
            }
            continue;
        }

        if (declarator.init) {
            const Expr* init = declarator.init.get();
            std::uint64_t constant = 0;
            if (!is_float_type(type) && const_int(init, constant)) {
                data_ << declarator.name << ":";
                switch (size) {
                case 1: data_ << " db "; break;
                case 2: data_ << " dw "; break;
                case 4: data_ << " dd "; break;
                default: data_ << " dq "; break;
                }
                data_ << (constant & mask_for_size(size)) << "\n";
                continue;
            }
            if (init->kind == ExprKind::Float && is_float_type(type)) {
                data_ << declarator.name << ": dq " << double_bits(init->float_value) << "\n";
                continue;
            }
            if (init->kind == ExprKind::Str && type.pointer > 0 && type.base == BaseType::U8) {
                const std::string label = intern_string(init->text);
                data_ << declarator.name << ": dq " << label << "\n";
                continue;
            }
        }

        // Non-constant initializer: reserve storage and assign at start-up.
        bss_ << declarator.name << ": resb " << size << "\n";
        if (declarator.init) {
            auto assignment = std::make_unique<Expr>();
            assignment->kind = ExprKind::Assign;
            assignment->assign_op = AssignOp::Assign;
            assignment->loc = declarator.init->loc;
            auto target = std::make_unique<Expr>();
            target->kind = ExprKind::Var;
            target->loc = declarator.init->loc;
            target->name = declarator.name;
            assignment->lhs = std::move(target);
            assignment->rhs = std::move(declarator.init);
            auto stmt = std::make_unique<Stmt>();
            stmt->kind = StmtKind::Expr;
            stmt->loc = assignment->loc;
            stmt->expr = std::move(assignment);
            global_inits_.push_back(std::move(stmt));
        }
    }
}

Type CodeGenerator::resolve_type(const Declarator& declarator) const {
    Type type = declarator.type;

    if (type.base == BaseType::Auto) {
        if (!declarator.init_list.empty()) {
            type = Type{BaseType::I64, 0, true,
                        static_cast<std::uint64_t>(declarator.init_list.size())};
        } else if (declarator.init) {
            switch (declarator.init->kind) {
            case ExprKind::Str:
                type = Type{BaseType::U8, 1, false, 0};
                break;
            case ExprKind::Int:
            case ExprKind::Char:
                type = Type{BaseType::I64, 0, false, 0};
                break;
            case ExprKind::Float:
                type = Type{BaseType::F64, 0, false, 0};
                break;
            default:
                type = type_of(declarator.init.get());
                break;
            }
        } else {
            type = Type{BaseType::I64, 0, false, 0};
        }
    }

    // An unsized array takes its length from the initializer.
    if (type.is_array() && type.array_length == 0) {
        if (!declarator.init_list.empty()) {
            type.array_length = declarator.init_list.size();
        } else if (declarator.init && declarator.init->kind == ExprKind::Str) {
            type.array_length = declarator.init->text.size() + 1;
        }
    }
    return type;
}

void CodeGenerator::emit_local_array_init(const Declarator& declarator, const Type& type) {
    if (declarator.init && declarator.init->kind != ExprKind::Str) {
        error(declarator.init->loc,
              "array initializer must be a brace list or a string literal");
        return;
    }
    if (declarator.init && type.base != BaseType::U8) {
        error(declarator.init->loc, "string initializer requires a U8 array");
        return;
    }

    const Type element = element_type(type);
    const std::uint64_t element_size = type_size(element);

    for (std::uint64_t i = 0; i < type.array_length; ++i) {
        if (declarator.init) {
            const std::uint64_t value =
                i < declarator.init->text.size()
                    ? static_cast<unsigned char>(declarator.init->text[i])
                    : 0;
            text_ << "  mov rax, " << value << "\n";
        } else if (i < declarator.init_list.size()) {
            emit_expr(declarator.init_list[i].get());
        } else {
            text_ << "  xor eax, eax\n";
        }

        const std::int64_t displacement =
            static_cast<std::int64_t>(i * element_size) - declarator.offset;
        if (displacement >= 0) {
            text_ << "  lea rcx, [rbp + " << displacement << "]\n";
        } else {
            text_ << "  lea rcx, [rbp - " << -displacement << "]\n";
        }
        store_to_rcx(element);
    }
}

std::int64_t CodeGenerator::alloc_slot(const Type& type) {    std::uint64_t size = type_size(type);
    if (size < 8) {
        size = 8;
    }
    next_offset_ += static_cast<std::int64_t>(size);
    next_offset_ = (next_offset_ + 7) & ~std::int64_t{7};
    return next_offset_;
}

void CodeGenerator::push_scope() {
    scopes_.emplace_back();
}

void CodeGenerator::pop_scope() {
    if (!scopes_.empty()) {
        scopes_.pop_back();
    }
}

void CodeGenerator::assign_offsets(Stmt* stmt) {
    if (stmt == nullptr) {
        return;
    }
    switch (stmt->kind) {
    case StmtKind::Decl:
        for (auto& declarator : stmt->decls) {
            declarator.type = resolve_type(declarator);
            declarator.offset = alloc_slot(declarator.type);
            local_types_[declarator.name] = declarator.type;
        }
        break;
    case StmtKind::Block:
        for (const auto& child : stmt->stmts) {
            assign_offsets(child.get());
        }
        break;
    case StmtKind::If:
        assign_offsets(stmt->then_branch.get());
        assign_offsets(stmt->else_branch.get());
        break;
    case StmtKind::While:
        assign_offsets(stmt->body.get());
        break;
    case StmtKind::For:
        assign_offsets(stmt->init.get());
        assign_offsets(stmt->body.get());
        break;
    case StmtKind::ForEach: {
        const Type iterable = type_of(stmt->expr.get());
        if (!iterable.is_array()) {
            error(stmt->loc, "range-for requires an array");
            break;
        }
        const Type element = element_type(iterable);
        auto& declarator = stmt->init->decls[0];
        if (declarator.type.base == BaseType::Auto) {
            declarator.type = element;
        }
        declarator.type = resolve_type(declarator);
        declarator.offset = alloc_slot(declarator.type);
        local_types_[declarator.name] = declarator.type;
        stmt->aux_offset = alloc_slot(Type{BaseType::U8, 1, 0});
        stmt->index_offset = alloc_slot(Type{BaseType::I64, 0, 0});
        assign_offsets(stmt->body.get());
        break;
    }
    case StmtKind::Switch:
        for (auto& current : stmt->cases) {
            for (const auto& child : current.body) {
                assign_offsets(child.get());
            }
        }
        break;
    case StmtKind::DoWhile:
        assign_offsets(stmt->body.get());
        break;
    default:
        break;
    }
}

void CodeGenerator::emit_function(FunctionDecl& function) {
    scopes_.clear();
    local_types_.clear();
    push_scope();
    next_offset_ = 0;
    stack_depth_ = 0;
    frame_size_ = 0;
    return_label_ = make_label("ret");
    goto_prefix_ = function.name + "_";
    current_return_type_ = function.return_type;

    static const char* arg_regs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

    std::vector<std::int64_t> param_offsets;
    std::vector<bool> param_is_float;
    std::vector<int> param_registers;
    int integer_registers = 0;
    int float_registers = 0;

    if (function.variadic) {
        const std::int64_t argc_offset = alloc_slot(Type{BaseType::I64, 0, 0});
        const std::int64_t argv_offset = alloc_slot(Type{BaseType::U64, 1, 0});
        scopes_.back()["argc"] = VarInfo{Type{BaseType::I64, 0, 0}, argc_offset, false};
        scopes_.back()["argv"] = VarInfo{Type{BaseType::U64, 1, 0}, argv_offset, false};
        local_types_["argc"] = Type{BaseType::I64, 0, 0};
        local_types_["argv"] = Type{BaseType::U64, 1, 0};
        param_offsets.push_back(argc_offset);
        param_offsets.push_back(argv_offset);
        param_is_float.push_back(false);
        param_is_float.push_back(false);
        param_registers.push_back(0);
        param_registers.push_back(1);
    } else {
        for (std::size_t i = 0; i < function.params.size(); ++i) {
            const Type& param_type = function.params[i].type;
            const bool is_float = is_float_type(param_type);
            const int register_index = is_float ? float_registers++ : integer_registers++;
            if (register_index >= 6) {
                error(function.loc,
                      "functions with more than 6 register parameters are not supported");
                break;
            }
            const std::int64_t offset = alloc_slot(param_type);
            param_offsets.push_back(offset);
            param_is_float.push_back(is_float);
            param_registers.push_back(register_index);
            scopes_.back()[function.params[i].name] = VarInfo{param_type, offset, false};
            local_types_[function.params[i].name] = param_type;
        }
    }

    assign_offsets(function.body.get());
    frame_size_ = (next_offset_ + 15) & ~std::int64_t{15};

    text_ << "global " << function.name << "\n" << function.name << ":\n";
    text_ << "  push rbp\n  mov rbp, rsp\n";
    if (frame_size_ > 0) {
        text_ << "  sub rsp, " << frame_size_ << "\n";
    }
    for (std::size_t i = 0; i < param_offsets.size(); ++i) {
        if (function.variadic && i < 2) {
            text_ << "  mov [rbp - " << param_offsets[i] << "], "
                  << (i == 0 ? "rdi" : "rsi") << "\n";
        } else if (param_is_float[i]) {
            text_ << "  movsd [rbp - " << param_offsets[i] << "], xmm"
                  << param_registers[i] << "\n";
        } else {
            text_ << "  mov [rbp - " << param_offsets[i] << "], "
                  << arg_regs[param_registers[i]] << "\n";
        }
    }

    emit_stmt(function.body.get());
    text_ << return_label_ << ":\n  leave\n  ret\n\n";
    pop_scope();
}

void CodeGenerator::emit_main_shim() {
    text_ << "global main\nmain:\n";
    text_ << "  push rbp\n  mov rbp, rsp\n";
    text_ << "  call __holycc_top_level\n";
    text_ << "  xor eax, eax\n";
    text_ << "  pop rbp\n  ret\n";
}

void CodeGenerator::emit_top_level() {
    FunctionDecl script;
    script.name = "__holycc_top_level";
    script.return_type = Type{BaseType::Void, 0, 0};
    script.loc = program_.top_level.empty() ? SourceLoc{} : program_.top_level.front()->loc;

    auto body = std::make_unique<Stmt>();
    body->kind = StmtKind::Block;
    body->loc = script.loc;
    // HolyC runs top-level code in source order, so a global whose initializer
    // is not a compile-time constant must be assigned at the point where it is
    // declared, not before the surrounding statements.
    const auto earlier = [](const SourceLoc& a, const SourceLoc& b) {
        if (a.line != b.line) {
            return a.line < b.line;
        }
        return a.column < b.column;
    };

    std::size_t next_init = 0;
    for (auto& statement : program_.top_level) {
        while (next_init < global_inits_.size() &&
               earlier(global_inits_[next_init]->loc, statement->loc)) {
            body->stmts.push_back(std::move(global_inits_[next_init++]));
        }
        body->stmts.push_back(std::move(statement));
    }
    while (next_init < global_inits_.size()) {
        body->stmts.push_back(std::move(global_inits_[next_init++]));
    }
    global_inits_.clear();
    program_.top_level.clear();
    script.body = std::move(body);

    emit_function(script);
}

void CodeGenerator::emit_stmt(Stmt* stmt) {
    if (stmt == nullptr) {
        return;
    }

    switch (stmt->kind) {
    case StmtKind::Empty:
        break;

    case StmtKind::Asm: {
        const std::string prefix = ".Lasm" + std::to_string(label_counter_++) + "_";
        std::string expanded;
        for (std::size_t i = 0; i < stmt->asm_text.size();) {
            if (stmt->asm_text[i] == '@' && i + 1 < stmt->asm_text.size() &&
                stmt->asm_text[i + 1] == '@') {
                expanded += prefix;
                i += 2;
            } else {
                expanded.push_back(stmt->asm_text[i]);
                ++i;
            }
        }
        for (std::size_t at = expanded.find("MOVQ"); at != std::string::npos;
             at = expanded.find("MOVQ", at)) {
            expanded.replace(at, 4, "MOV ");
        }
        text_ << expanded << "\n";
        break;
    }

    case StmtKind::Expr:
        if (stmt->expr) {
            emit_expr_statement(stmt->expr.get());
        }
        break;

    case StmtKind::Print: {
        Expr call;
        call.kind = ExprKind::Call;
        call.loc = stmt->loc;
        if (stmt->args.empty()) {
            // No arguments: print the literal itself, no format interpretation.
            call.name = "PutS";
            call.args.push_back(std::move(stmt->expr));
        } else {
            call.name = "Print";
            call.args.push_back(std::move(stmt->expr));
            for (auto& arg : stmt->args) {
                call.args.push_back(std::move(arg));
            }
        }
        emit_call(&call);
        break;
    }

    case StmtKind::Decl: {
        for (auto& declarator : stmt->decls) {
            const Type type = resolve_type(declarator);
            scopes_.back()[declarator.name] = VarInfo{type, declarator.offset, false};
            if (!declarator.init_list.empty() || (declarator.init && type.is_array())) {
                emit_local_array_init(declarator, type);
            } else if (declarator.init) {
                emit_expr(declarator.init.get());
                text_ << "  lea rcx, [rbp - " << declarator.offset << "]\n";
                store_to_rcx(type);
            }
        }
        break;
    }

    case StmtKind::Block:
        push_scope();
        for (const auto& child : stmt->stmts) {
            emit_stmt(child.get());
        }
        pop_scope();
        break;

    case StmtKind::If: {
        const std::string else_label = make_label("else");
        const std::string end_label = make_label("endif");
        emit_expr(stmt->cond.get());
        text_ << "  test rax, rax\n  jz " << else_label << "\n";
        emit_stmt(stmt->then_branch.get());
        if (stmt->else_branch) {
            text_ << "  jmp " << end_label << "\n";
        }
        text_ << else_label << ":\n";
        if (stmt->else_branch) {
            emit_stmt(stmt->else_branch.get());
            text_ << end_label << ":\n";
        }
        break;
    }

    case StmtKind::While: {
        const std::string cond_label = make_label("while_cond");
        const std::string end_label = make_label("while_end");
        break_labels_.push_back(end_label);
        continue_labels_.push_back(cond_label);
        text_ << cond_label << ":\n";
        emit_expr(stmt->cond.get());
        text_ << "  test rax, rax\n  jz " << end_label << "\n";
        emit_stmt(stmt->body.get());
        text_ << "  jmp " << cond_label << "\n";
        text_ << end_label << ":\n";
        continue_labels_.pop_back();
        break_labels_.pop_back();
        break;
    }

    case StmtKind::For: {
        const std::string cond_label = make_label("for_cond");
        const std::string step_label = make_label("for_step");
        const std::string end_label = make_label("for_end");
        push_scope();
        if (stmt->init) {
            emit_stmt(stmt->init.get());
        }
        break_labels_.push_back(end_label);
        continue_labels_.push_back(step_label);
        text_ << cond_label << ":\n";
        if (stmt->cond) {
            emit_expr(stmt->cond.get());
            text_ << "  test rax, rax\n  jz " << end_label << "\n";
        }
        emit_stmt(stmt->body.get());
        text_ << step_label << ":\n";
        if (stmt->step) {
            emit_expr(stmt->step.get());
        }
        text_ << "  jmp " << cond_label << "\n";
        text_ << end_label << ":\n";
        continue_labels_.pop_back();
        break_labels_.pop_back();
        pop_scope();
        break;
    }

    case StmtKind::ForEach: {
        const Type iterable = type_of(stmt->expr.get());
        if (!iterable.is_array()) {
            error(stmt->loc, "range-for requires an array");
            break;
        }
        const Type element = element_type(iterable);
        const std::uint64_t length = iterable.array_length;
        const std::uint64_t element_size = type_size(element);
        auto& declarator = stmt->init->decls[0];

        const std::string cond_label = make_label("foreach_cond");
        const std::string step_label = make_label("foreach_step");
        const std::string end_label = make_label("foreach_end");

        emit_expr(stmt->expr.get());
        text_ << "  lea rcx, [rbp - " << stmt->aux_offset << "]\n  mov [rcx], rax\n";
        text_ << "  lea rcx, [rbp - " << stmt->index_offset << "]\n";
        text_ << "  xor eax, eax\n  mov [rcx], rax\n";

        scopes_.back()[declarator.name] =
            VarInfo{declarator.type, declarator.offset, false};
        break_labels_.push_back(end_label);
        continue_labels_.push_back(step_label);

        text_ << cond_label << ":\n";
        text_ << "  lea rcx, [rbp - " << stmt->index_offset << "]\n  mov rax, [rcx]\n";
        text_ << "  mov rcx, " << length << "\n  cmp rax, rcx\n  jge " << end_label << "\n";
        text_ << "  lea rcx, [rbp - " << stmt->aux_offset << "]\n  mov rcx, [rcx]\n";
        if (element_size > 1) {
            text_ << "  imul rax, " << element_size << "\n";
        }
        text_ << "  add rcx, rax\n";
        load_from_rcx(element);
        text_ << "  lea rcx, [rbp - " << declarator.offset << "]\n";
        store_to_rcx(declarator.type);

        emit_stmt(stmt->body.get());

        text_ << step_label << ":\n";
        text_ << "  lea rcx, [rbp - " << stmt->index_offset << "]\n";
        text_ << "  mov rax, [rcx]\n  inc rax\n  mov [rcx], rax\n";
        text_ << "  jmp " << cond_label << "\n";
        text_ << end_label << ":\n";
        continue_labels_.pop_back();
        break_labels_.pop_back();
        break;
    }

    case StmtKind::Switch: {
        const std::string end_label = make_label("switch_end");
        std::vector<std::string> labels;
        labels.reserve(stmt->cases.size());
        for (std::size_t i = 0; i < stmt->cases.size(); ++i) {
            labels.push_back(make_label("case"));
        }

        emit_expr(stmt->cond.get());
        std::string default_label = end_label;
        for (std::size_t i = 0; i < stmt->cases.size(); ++i) {
            if (stmt->cases[i].is_default) {
                default_label = labels[i];
            }
        }
        for (std::size_t i = 0; i < stmt->cases.size(); ++i) {
            const SwitchCase& current = stmt->cases[i];
            if (current.is_default) {
                continue;
            }
            text_ << "  mov rcx, " << current.low << "\n  cmp rax, rcx\n";
            if (current.high == current.low) {
                text_ << "  je " << labels[i] << "\n";
            } else {
                const std::string skip = make_label("case_skip");
                text_ << "  jl " << skip << "\n";
                text_ << "  mov rcx, " << current.high << "\n  cmp rax, rcx\n";
                text_ << "  jle " << labels[i] << "\n";
                text_ << skip << ":\n";
            }
        }
        text_ << "  jmp " << default_label << "\n";

        break_labels_.push_back(end_label);
        for (std::size_t i = 0; i < stmt->cases.size(); ++i) {
            text_ << labels[i] << ":\n";
            for (const auto& child : stmt->cases[i].body) {
                emit_stmt(child.get());
            }
        }
        break_labels_.pop_back();
        text_ << end_label << ":\n";
        break;
    }

    case StmtKind::Goto:
        text_ << "  jmp .Lgoto_" << goto_prefix_ << stmt->label << "\n";
        break;

    case StmtKind::Label:
        text_ << ".Lgoto_" << goto_prefix_ << stmt->label << ":\n";
        break;

    case StmtKind::DoWhile: {
        const std::string body_label = make_label("do_body");
        const std::string cond_label = make_label("do_cond");
        const std::string end_label = make_label("do_end");
        break_labels_.push_back(end_label);
        continue_labels_.push_back(cond_label);
        text_ << body_label << ":\n";
        emit_stmt(stmt->body.get());
        text_ << cond_label << ":\n";
        emit_expr(stmt->cond.get());
        text_ << "  test rax, rax\n  jnz " << body_label << "\n";
        text_ << end_label << ":\n";
        continue_labels_.pop_back();
        break_labels_.pop_back();
        break;
    }

    case StmtKind::Break:
        if (break_labels_.empty()) {
            error(stmt->loc, "'break' outside of a loop");
        } else {
            text_ << "  jmp " << break_labels_.back() << "\n";
        }
        break;

    case StmtKind::Continue:
        if (continue_labels_.empty()) {
            error(stmt->loc, "'continue' outside of a loop");
        } else {
            text_ << "  jmp " << continue_labels_.back() << "\n";
        }
        break;

    case StmtKind::Return:
        if (stmt->expr) {
            emit_expr(stmt->expr.get());
            if (is_float_type(current_return_type_)) {
                text_ << "  movq xmm0, rax\n";
            }
        }
        text_ << "  jmp " << return_label_ << "\n";
        break;
    }
}

Type CodeGenerator::type_of(const Expr* expr) const {
    switch (expr->kind) {
    case ExprKind::Int:
        return Type{BaseType::I64, 0, 0};
    case ExprKind::Float:
        return Type{BaseType::F64, 0, 0};
    case ExprKind::Char:
        return Type{BaseType::U8, 0, 0};
    case ExprKind::Str:
        return Type{BaseType::U8, 1, 0};
    case ExprKind::Var: {
        const VarInfo* info = lookup(expr->name);
        if (info != nullptr) {
            return info->type;
        }
        const auto hint = local_types_.find(expr->name);
        if (hint != local_types_.end()) {
            return hint->second;
        }
        if (functions_.count(expr->name) != 0) {
            return Type{BaseType::U8, 1, 0};
        }
        return Type{BaseType::I64, 0, 0};
    }
    case ExprKind::Unary:
        switch (expr->unary_op) {
        case UnaryOp::Not:
            return Type{BaseType::Bool, 0, 0};
        case UnaryOp::Deref:
            return element_type(type_of(expr->lhs.get()));
        case UnaryOp::AddrOf:
            return pointer_to(type_of(expr->lhs.get()));
        default:
            return type_of(expr->lhs.get());
        }
    case ExprKind::Binary:
        switch (expr->binary_op) {
        case BinaryOp::Lt:
        case BinaryOp::Gt:
        case BinaryOp::Le:
        case BinaryOp::Ge:
        case BinaryOp::Eq:
        case BinaryOp::Ne:
        case BinaryOp::LogAnd:
        case BinaryOp::LogOr:
            return Type{BaseType::Bool, 0, 0};
        case BinaryOp::Add:
        case BinaryOp::Sub: {
            const Type left = type_of(expr->lhs.get());
            if (left.is_pointer()) {
                return decay(left);
            }
            const Type right = type_of(expr->rhs.get());
            if (right.is_pointer()) {
                return decay(right);
            }
            return left;
        }
        default:
            return type_of(expr->lhs.get());
        }
    case ExprKind::Assign:
        return type_of(expr->lhs.get());
    case ExprKind::Call: {
        if (!expr->name.empty()) {
            const auto found = functions_.find(expr->name);
            if (found != functions_.end()) {
                return found->second.return_type;
            }
        }
        return Type{BaseType::I64, 0, 0};
    }
    case ExprKind::Index:
        return element_type(type_of(expr->lhs.get()));
    case ExprKind::Member:
        return member_type(expr);
    case ExprKind::Cast:
        return expr->cast_type;
    case ExprKind::Sizeof:
        return Type{BaseType::U64, 0, 0};
    case ExprKind::Ternary:
        return type_of(expr->lhs.get());
    }
    return Type{BaseType::I64, 0, 0};
}

const CodeGenerator::VarInfo* CodeGenerator::lookup(const std::string& name) const {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        const auto found = it->find(name);
        if (found != it->end()) {
            return &found->second;
        }
    }
    const auto found = globals_.find(name);
    if (found != globals_.end()) {
        return &found->second;
    }
    return nullptr;
}

void CodeGenerator::push_rax() {
    text_ << "  push rax\n";
    ++stack_depth_;
}

void CodeGenerator::pop_to(const char* reg) {
    text_ << "  pop " << reg << "\n";
    --stack_depth_;
}

void CodeGenerator::load_from_rcx(const Type& type) {
    const std::uint64_t size = type_size(type);
    const bool is_signed = is_signed_base(type.base);

    switch (size) {
    case 1:
        text_ << (is_signed ? "  movsx rax, byte [rcx]\n" : "  movzx rax, byte [rcx]\n");
        break;
    case 2:
        text_ << (is_signed ? "  movsx rax, word [rcx]\n" : "  movzx rax, word [rcx]\n");
        break;
    case 4:
        text_ << (is_signed ? "  movsxd rax, dword [rcx]\n" : "  mov eax, dword [rcx]\n");
        break;
    default:
        text_ << "  mov rax, [rcx]\n";
        break;
    }
}

void CodeGenerator::store_to_rcx(const Type& type) {
    const std::uint64_t size = type_size(type);

    switch (size) {
    case 1: text_ << "  mov [rcx], al\n"; break;
    case 2: text_ << "  mov [rcx], ax\n"; break;
    case 4: text_ << "  mov [rcx], eax\n"; break;
    default: text_ << "  mov [rcx], rax\n"; break;
    }
}

std::string CodeGenerator::make_label(const std::string& prefix) {
    return "L" + prefix + "_" + std::to_string(label_counter_++);
}

std::string CodeGenerator::intern_string(const std::string& value) {
    const std::string label = "Lstr" + std::to_string(string_counter_++);
    rodata_ << label << ": db ";
    for (const char character : value) {
        rodata_ << static_cast<unsigned int>(static_cast<unsigned char>(character)) << ", ";
    }
    rodata_ << "0\n";
    return label;
}

void CodeGenerator::emit_address(const Expr* expr) {
    if (expr->kind == ExprKind::Var) {
        const VarInfo* info = lookup(expr->name);
        if (info == nullptr) {
            if (functions_.count(expr->name) != 0) {
                text_ << "  lea rax, [rel " << expr->name << "]\n";
                return;
            }
            error(expr->loc, "unknown variable '" + expr->name + "'");
            text_ << "  xor eax, eax\n";
            return;
        }
        if (info->global) {
            text_ << "  lea rax, [rel " << expr->name << "]\n";
        } else {
            text_ << "  lea rax, [rbp - " << info->offset << "]\n";
        }
        return;
    }

    if (expr->kind == ExprKind::Member) {
        if (expr->arrow) {
            emit_expr(expr->lhs.get());
        } else {
            emit_address(expr->lhs.get());
        }
        Type base = type_of(expr->lhs.get());
        if (expr->arrow || base.pointer > 0) {
            base = element_type(base);
        }
        if (base.is_array()) {
            base = element_type(base);
        }
        const Field* field = find_field(base, expr->name);
        if (field == nullptr) {
            error(expr->loc, "unknown member '" + expr->name + "'");
            return;
        }
        if (field->offset != 0) {
            text_ << "  add rax, " << field->offset << "\n";
        }
        return;
    }

    if (expr->kind == ExprKind::Index) {
        const Type element = element_type(type_of(expr->lhs.get()));
        emit_expr(expr->lhs.get());
        push_rax();
        emit_expr(expr->rhs.get());
        const std::uint64_t scale = type_size(element);
        if (scale > 1) {
            text_ << "  imul rax, " << scale << "\n";
        }
        pop_to("rcx");
        text_ << "  add rax, rcx\n";
        return;
    }

    if (expr->kind == ExprKind::Unary && expr->unary_op == UnaryOp::Deref) {
        emit_expr(expr->lhs.get());
        return;
    }

    error(expr->loc, "expression is not assignable");
    text_ << "  xor eax, eax\n";
}

void CodeGenerator::emit_binary(const Expr* expr) {
    if (expr->binary_op == BinaryOp::LogAnd || expr->binary_op == BinaryOp::LogOr) {
        const bool is_and = expr->binary_op == BinaryOp::LogAnd;
        const std::string short_label = make_label(is_and ? "and_short" : "or_short");
        const std::string end_label = make_label("logic_end");

        emit_expr(expr->lhs.get());
        text_ << "  test rax, rax\n";
        text_ << (is_and ? "  jz " : "  jnz ") << short_label << "\n";
        emit_expr(expr->rhs.get());
        text_ << "  test rax, rax\n";
        text_ << (is_and ? "  jz " : "  jnz ") << short_label << "\n";
        text_ << (is_and ? "  mov eax, 1\n" : "  xor eax, eax\n");
        text_ << "  jmp " << end_label << "\n";
        text_ << short_label << ":\n";
        text_ << (is_and ? "  xor eax, eax\n" : "  mov eax, 1\n");
        text_ << end_label << ":\n";
        return;
    }

    emit_expr(expr->lhs.get());
    push_rax();
    emit_expr(expr->rhs.get());
    text_ << "  mov rcx, rax\n";
    pop_to("rax");

    const Type left = type_of(expr->lhs.get());
    const Type right = type_of(expr->rhs.get());

    if (is_float_type(left) || is_float_type(right)) {
        if (is_float_type(left)) {
            text_ << "  movq xmm0, rax\n";
        } else {
            text_ << "  cvtsi2sd xmm0, rax\n";
        }
        if (is_float_type(right)) {
            text_ << "  movq xmm1, rcx\n";
        } else {
            text_ << "  cvtsi2sd xmm1, rcx\n";
        }
        switch (expr->binary_op) {
        case BinaryOp::Add: text_ << "  addsd xmm0, xmm1\n"; break;
        case BinaryOp::Sub: text_ << "  subsd xmm0, xmm1\n"; break;
        case BinaryOp::Mul: text_ << "  mulsd xmm0, xmm1\n"; break;
        case BinaryOp::Div: text_ << "  divsd xmm0, xmm1\n"; break;
        case BinaryOp::Lt: text_ << "  comisd xmm0, xmm1\n  setb al\n  movzx rax, al\n"; return;
        case BinaryOp::Gt: text_ << "  comisd xmm0, xmm1\n  seta al\n  movzx rax, al\n"; return;
        case BinaryOp::Le: text_ << "  comisd xmm0, xmm1\n  setbe al\n  movzx rax, al\n"; return;
        case BinaryOp::Ge: text_ << "  comisd xmm0, xmm1\n  setae al\n  movzx rax, al\n"; return;
        case BinaryOp::Eq: text_ << "  comisd xmm0, xmm1\n  sete al\n  movzx rax, al\n"; return;
        case BinaryOp::Ne: text_ << "  comisd xmm0, xmm1\n  setne al\n  movzx rax, al\n"; return;
        default:
            error(expr->loc, "operator is not supported for F64");
            return;
        }
        text_ << "  movq rax, xmm0\n";
        return;
    }

    if ((expr->binary_op == BinaryOp::Add || expr->binary_op == BinaryOp::Sub) &&
        left.is_pointer() && !right.is_pointer()) {
        const std::uint64_t scale = type_size(element_type(left));
        if (scale > 1) {
            text_ << "  imul rcx, " << scale << "\n";
        }
    }

    switch (expr->binary_op) {
    case BinaryOp::Add: text_ << "  add rax, rcx\n"; break;
    case BinaryOp::Sub: text_ << "  sub rax, rcx\n"; break;
    case BinaryOp::Mul: text_ << "  imul rax, rcx\n"; break;
    case BinaryOp::Div:
        if (is_signed_base(type_of(expr->lhs.get()).base)) {
            text_ << "  cqo\n  idiv rcx\n";
        } else {
            text_ << "  xor edx, edx\n  div rcx\n";
        }
        break;
    case BinaryOp::Mod:
        if (is_signed_base(type_of(expr->lhs.get()).base)) {
            text_ << "  cqo\n  idiv rcx\n  mov rax, rdx\n";
        } else {
            text_ << "  xor edx, edx\n  div rcx\n  mov rax, rdx\n";
        }
        break;
    case BinaryOp::Shl: text_ << "  shl rax, cl\n"; break;
    case BinaryOp::Shr:
        if (is_signed_base(type_of(expr->lhs.get()).base)) {
            text_ << "  sar rax, cl\n";
        } else {
            text_ << "  shr rax, cl\n";
        }
        break;
    case BinaryOp::BitAnd: text_ << "  and rax, rcx\n"; break;
    case BinaryOp::BitOr: text_ << "  or rax, rcx\n"; break;
    case BinaryOp::BitXor: text_ << "  xor rax, rcx\n"; break;
    case BinaryOp::Lt: text_ << "  cmp rax, rcx\n  setl al\n  movzx rax, al\n"; break;
    case BinaryOp::Gt: text_ << "  cmp rax, rcx\n  setg al\n  movzx rax, al\n"; break;
    case BinaryOp::Le: text_ << "  cmp rax, rcx\n  setle al\n  movzx rax, al\n"; break;
    case BinaryOp::Ge: text_ << "  cmp rax, rcx\n  setge al\n  movzx rax, al\n"; break;
    case BinaryOp::Eq: text_ << "  cmp rax, rcx\n  sete al\n  movzx rax, al\n"; break;
    case BinaryOp::Ne: text_ << "  cmp rax, rcx\n  setne al\n  movzx rax, al\n"; break;
    case BinaryOp::LogAnd:
    case BinaryOp::LogOr:
        break;
    }
}

void CodeGenerator::emit_assign(const Expr* expr) {
    const Type target = type_of(expr->lhs.get());

    if (expr->assign_op == AssignOp::Assign) {
        emit_address(expr->lhs.get());
        push_rax();
        emit_expr(expr->rhs.get());
        pop_to("rcx");
        store_to_rcx(target);
        return;
    }

    emit_address(expr->lhs.get());
    push_rax();
    text_ << "  mov rcx, rax\n";
    load_from_rcx(target);
    push_rax();
    emit_expr(expr->rhs.get());
    text_ << "  mov rcx, rax\n";
    pop_to("rax");

    if ((expr->assign_op == AssignOp::Add || expr->assign_op == AssignOp::Sub) &&
        target.is_pointer()) {
        const std::uint64_t scale = type_size(element_type(target));
        if (scale > 1) {
            text_ << "  imul rcx, " << scale << "\n";
        }
    }

    switch (expr->assign_op) {
    case AssignOp::Assign: break;
    case AssignOp::Add: text_ << "  add rax, rcx\n"; break;
    case AssignOp::Sub: text_ << "  sub rax, rcx\n"; break;
    case AssignOp::Mul: text_ << "  imul rax, rcx\n"; break;
    case AssignOp::Div:
        if (is_signed_base(target.base)) {
            text_ << "  cqo\n  idiv rcx\n";
        } else {
            text_ << "  xor edx, edx\n  div rcx\n";
        }
        break;
    case AssignOp::Mod:
        if (is_signed_base(target.base)) {
            text_ << "  cqo\n  idiv rcx\n  mov rax, rdx\n";
        } else {
            text_ << "  xor edx, edx\n  div rcx\n  mov rax, rdx\n";
        }
        break;
    case AssignOp::Shl: text_ << "  shl rax, cl\n"; break;
    case AssignOp::Shr:
        if (is_signed_base(target.base)) {
            text_ << "  sar rax, cl\n";
        } else {
            text_ << "  shr rax, cl\n";
        }
        break;
    case AssignOp::BitAnd: text_ << "  and rax, rcx\n"; break;
    case AssignOp::BitOr: text_ << "  or rax, rcx\n"; break;
    case AssignOp::BitXor: text_ << "  xor rax, rcx\n"; break;
    }

    pop_to("rcx");
    store_to_rcx(target);
}

void CodeGenerator::emit_call(const Expr* expr) {
    static const char* arg_regs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

    auto found = functions_.end();
    if (!expr->name.empty()) {
        found = functions_.find(expr->name);
    }

    if (found == functions_.end()) {
        // Indirect call through a function pointer expression.
        if (expr->lhs != nullptr) {
            std::vector<const Expr*> actual;
            for (const auto& arg : expr->args) {
                if (!arg) {
                    error(expr->loc, "missing argument in indirect call");
                    text_ << "  xor eax, eax\n";
                    return;
                }
                actual.push_back(arg.get());
            }
            emit_indirect_call(expr, actual);
            return;
        }
        error(expr->loc, "unknown function '" + expr->name + "'");
        text_ << "  xor eax, eax\n";
        return;
    }

    const FunctionInfo& info = found->second;

    // Resolve every parameter position: explicit argument, or its default.
    std::vector<const Expr*> actual;
    if (info.variadic) {
        for (const auto& arg : expr->args) {
            if (!arg) {
                error(expr->loc, "missing argument in call to '" + expr->name + "'");
                text_ << "  xor eax, eax\n";
                return;
            }
            actual.push_back(arg.get());
        }
    } else {
        if (expr->args.size() > info.params.size()) {
            error(expr->loc, "function '" + expr->name + "' expects at most " +
                                 std::to_string(info.params.size()) + " argument(s)");
            text_ << "  xor eax, eax\n";
            return;
        }
        actual.assign(info.params.size(), nullptr);
        for (std::size_t i = 0; i < expr->args.size(); ++i) {
            actual[i] = expr->args[i].get();
        }
        for (std::size_t i = 0; i < actual.size(); ++i) {
            if (actual[i] != nullptr) {
                continue;
            }
            const Expr* fallback = i < info.defaults.size() ? info.defaults[i] : nullptr;
            if (fallback == nullptr) {
                error(expr->loc, "missing argument " + std::to_string(i + 1) +
                                     " in call to '" + expr->name + "'");
                text_ << "  xor eax, eax\n";
                return;
            }
            actual[i] = fallback;
        }
    }

    const std::string target = info.asm_name.empty() ? expr->name : info.asm_name;

    // HolyC `...` functions receive argc and a pointer to the argument array.
    if (info.holyc_variadic) {
        const std::size_t count = actual.size();
        if (count > 0) {
            text_ << "  sub rsp, " << count * 8 << "\n";
            stack_depth_ += static_cast<int>(count);
        }
        for (std::size_t i = 0; i < actual.size(); ++i) {
            emit_expr(actual[i]);
            text_ << "  mov [rsp + " << i * 8 << "], rax\n";
        }
        text_ << "  mov rsi, rsp\n";
        text_ << "  mov rdi, " << count << "\n";
        text_ << "  xor eax, eax\n";
        emit_direct_call(target);
        if (count > 0) {
            text_ << "  add rsp, " << count * 8 << "\n";
            stack_depth_ -= static_cast<int>(count);
        }
        return;
    }

    struct Placement {
        bool is_float = false;
        int index = 0;
    };
    std::vector<Placement> placements;
    placements.reserve(actual.size());
    int integer_registers = 0;
    int float_registers = 0;
    for (std::size_t i = 0; i < actual.size(); ++i) {
        Type type = type_of(actual[i]);
        if (!info.variadic && i < info.params.size()) {
            type = info.params[i];
        }
        Placement placement;
        if (is_float_type(type)) {
            placement.is_float = true;
            placement.index = float_registers++;
        } else {
            placement.index = integer_registers++;
        }
        placements.push_back(placement);
    }
    if (integer_registers > 6 || float_registers > 6) {
        error(expr->loc, "more than 6 register arguments are not supported");
        return;
    }

    for (const Expr* arg : actual) {
        emit_expr(arg);
        push_rax();
    }
    for (std::size_t i = actual.size(); i > 0; --i) {
        const Placement& placement = placements[i - 1];
        pop_to("rax");
        if (placement.is_float) {
            text_ << "  movq xmm" << placement.index << ", rax\n";
        } else {
            text_ << "  mov " << arg_regs[placement.index] << ", rax\n";
        }
    }

    // al carries the number of vector registers used for variadic calls.
    text_ << "  mov eax, " << float_registers << "\n";
    emit_direct_call(target);
    if (is_float_type(info.return_type)) {
        text_ << "  movq rax, xmm0\n";
    }
}

void CodeGenerator::emit_indirect_call(const Expr* expr,
                                       const std::vector<const Expr*>& args) {
    static const char* arg_regs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

    const Expr* callee = expr->lhs.get();
    // `(*fp)()` calls the function pointer itself, not the bytes it points at.
    if (callee->kind == ExprKind::Unary && callee->unary_op == UnaryOp::Deref) {
        callee = callee->lhs.get();
    }
    emit_expr(callee);
    push_rax(); // callee address
    struct Placement {
        bool is_float = false;
        int index = 0;
    };
    std::vector<Placement> placements;
    int integer_registers = 0;
    int float_registers = 0;
    for (const Expr* arg : args) {
        Placement placement;
        if (is_float_type(type_of(arg))) {
            placement.is_float = true;
            placement.index = float_registers++;
        } else {
            placement.index = integer_registers++;
        }
        placements.push_back(placement);
        emit_expr(arg);
        push_rax();
    }
    if (integer_registers > 6 || float_registers > 6) {
        error(expr->loc, "more than 6 register arguments are not supported");
        return;
    }

    for (std::size_t i = args.size(); i > 0; --i) {
        const Placement& placement = placements[i - 1];
        pop_to("rax");
        if (placement.is_float) {
            text_ << "  movq xmm" << placement.index << ", rax\n";
        } else {
            text_ << "  mov " << arg_regs[placement.index] << ", rax\n";
        }
    }
    pop_to("r11");
    text_ << "  mov eax, " << float_registers << "\n";
    const bool misaligned = (stack_depth_ % 2) != 0;
    if (misaligned) {
        text_ << "  sub rsp, 8\n";
    }
    text_ << "  call r11\n";
    if (misaligned) {
        text_ << "  add rsp, 8\n";
    }
    const Type callee_type = type_of(callee);
    if (callee_type.pointer > 0 && is_float_type(element_type(callee_type))) {
        text_ << "  movq rax, xmm0\n";
    }
}

void CodeGenerator::emit_direct_call(const std::string& name) {
    const bool misaligned = (stack_depth_ % 2) != 0;
    if (misaligned) {
        text_ << "  sub rsp, 8\n";
    }
    text_ << "  call " << name << "\n";
    if (misaligned) {
        text_ << "  add rsp, 8\n";
    }
}

void CodeGenerator::emit_expr_statement(const Expr* expr) {
    // HolyC: a char literal all alone is sent to PutChars().
    if (expr->kind == ExprKind::Char) {
        Expr call;
        call.kind = ExprKind::Call;
        call.loc = expr->loc;
        call.name = "PutChar";
        auto arg = std::make_unique<Expr>();
        arg->kind = ExprKind::Char;
        arg->loc = expr->loc;
        arg->int_value = expr->int_value;
        call.args.push_back(std::move(arg));
        emit_call(&call);
        return;
    }

    // HolyC: a function with no arguments can be called as a bare name.
    if (expr->kind == ExprKind::Var && lookup(expr->name) == nullptr &&
        functions_.count(expr->name) != 0) {
        Expr call;
        call.kind = ExprKind::Call;
        call.loc = expr->loc;
        call.name = expr->name;
        emit_call(&call);
        return;
    }

    emit_expr(expr);
}

void CodeGenerator::emit_inc_dec(const Expr* expr, bool increment, bool is_prefix) {
    const Type target = type_of(expr->lhs.get());
    std::uint64_t step = 1;
    if (target.is_pointer()) {
        step = type_size(element_type(target));
    }
    if (step == 0) {
        step = 1;
    }

    emit_address(expr->lhs.get());
    push_rax();
    text_ << "  mov rcx, rax\n";
    load_from_rcx(target);
    if (!is_prefix) {
        text_ << "  mov r8, rax\n";
    }
    text_ << (increment ? "  add rax, " : "  sub rax, ") << step << "\n";
    pop_to("rcx");
    store_to_rcx(target);
    if (!is_prefix) {
        text_ << "  mov rax, r8\n";
    }
}

void CodeGenerator::emit_expr(const Expr* expr) {
    switch (expr->kind) {
    case ExprKind::Int:
    case ExprKind::Char:
        text_ << "  mov rax, " << expr->int_value << "\n";
        break;

    case ExprKind::Float:
        text_ << "  mov rax, " << double_bits(expr->float_value) << "\n";
        break;

    case ExprKind::Str:
        text_ << "  lea rax, [rel " << intern_string(expr->text) << "]\n";
        break;

    case ExprKind::Var: {
        const VarInfo* info = lookup(expr->name);
        if (info == nullptr) {
            error(expr->loc, "unknown variable '" + expr->name + "'");
            text_ << "  xor eax, eax\n";
            break;
        }
        if (info->type.is_array()) {
            if (info->global) {
                text_ << "  lea rax, [rel " << expr->name << "]\n";
            } else {
                text_ << "  lea rax, [rbp - " << info->offset << "]\n";
            }
            break;
        }
        if (info->global) {
            text_ << "  lea rcx, [rel " << expr->name << "]\n";
        } else {
            text_ << "  lea rcx, [rbp - " << info->offset << "]\n";
        }
        load_from_rcx(info->type);
        break;
    }

    case ExprKind::Unary:
        switch (expr->unary_op) {
        case UnaryOp::Neg:
            emit_expr(expr->lhs.get());
            if (is_float_type(type_of(expr->lhs.get()))) {
                text_ << "  btc rax, 63\n";
            } else {
                text_ << "  neg rax\n";
            }
            break;
        case UnaryOp::Not:
            emit_expr(expr->lhs.get());
            text_ << "  test rax, rax\n  sete al\n  movzx rax, al\n";
            break;
        case UnaryOp::BitNot:
            emit_expr(expr->lhs.get());
            text_ << "  not rax\n";
            break;
        case UnaryOp::Deref:
            emit_expr(expr->lhs.get());
            text_ << "  mov rcx, rax\n";
            load_from_rcx(element_type(type_of(expr->lhs.get())));
            break;
        case UnaryOp::AddrOf:
            emit_address(expr->lhs.get());
            break;
        case UnaryOp::PreInc:
            emit_inc_dec(expr, true, true);
            break;
        case UnaryOp::PreDec:
            emit_inc_dec(expr, false, true);
            break;
        case UnaryOp::PostInc:
            emit_inc_dec(expr, true, false);
            break;
        case UnaryOp::PostDec:
            emit_inc_dec(expr, false, false);
            break;
        }
        break;

    case ExprKind::Binary:
        emit_binary(expr);
        break;

    case ExprKind::Assign:
        emit_assign(expr);
        break;

    case ExprKind::Call:
        emit_call(expr);
        break;

    case ExprKind::Index:
        emit_address(expr);
        text_ << "  mov rcx, rax\n";
        load_from_rcx(element_type(type_of(expr->lhs.get())));
        break;

    case ExprKind::Member:
        emit_address(expr);
        text_ << "  mov rcx, rax\n";
        load_from_rcx(member_type(expr));
        break;

    case ExprKind::Ternary: {
        const std::string else_label = make_label("ternary_else");
        const std::string end_label = make_label("ternary_end");
        emit_expr(expr->cond.get());
        text_ << "  test rax, rax\n  jz " << else_label << "\n";
        emit_expr(expr->lhs.get());
        text_ << "  jmp " << end_label << "\n";
        text_ << else_label << ":\n";
        emit_expr(expr->rhs.get());
        text_ << end_label << ":\n";
        break;
    }

    case ExprKind::Cast: {
        const Type source = type_of(expr->lhs.get());
        emit_expr(expr->lhs.get());
        const bool to_float = is_float_type(expr->cast_type);
        const bool from_float = is_float_type(source);
        if (to_float && !from_float) {
            text_ << "  cvtsi2sd xmm0, rax\n  movq rax, xmm0\n";
            break;
        }
        if (!to_float && from_float) {
            text_ << "  movq xmm0, rax\n  cvttsd2si rax, xmm0\n";
            break;
        }
        const std::uint64_t size = type_size(expr->cast_type);
        const bool is_signed = is_signed_base(expr->cast_type.base);
        if (size == 1) {
            text_ << (is_signed ? "  movsx rax, al\n" : "  movzx eax, al\n");
        } else if (size == 2) {
            text_ << (is_signed ? "  movsx rax, ax\n" : "  movzx eax, ax\n");
        } else if (size == 4) {
            text_ << (is_signed ? "  movsxd rax, eax\n" : "  mov eax, eax\n");
        }
        break;
    }

    case ExprKind::Sizeof: {
        const Type target = expr->lhs ? type_of(expr->lhs.get()) : expr->cast_type;
        text_ << "  mov rax, " << type_size(target) << "\n";
        break;
    }
    }
}

void CodeGenerator::emit_asm_blocks() {
    for (std::size_t block = 0; block < program_.asm_blocks.size(); ++block) {
        std::string text = program_.asm_blocks[block];
        const std::string local_prefix = ".Lasm" + std::to_string(block) + "_";

        // HolyC assembly uses `@@NN` for local labels.
        std::string expanded;
        for (std::size_t i = 0; i < text.size();) {
            if (text[i] == '@' && i + 1 < text.size() && text[i + 1] == '@') {
                expanded += local_prefix;
                i += 2;
            } else {
                expanded.push_back(text[i]);
                ++i;
            }
        }

        // `label::` declares a global label.
        std::string line;
        std::istringstream lines(expanded);
        while (std::getline(lines, line)) {
            // NASM spells 64-bit GPR moves MOV, not the MASM MOVQ.
            for (std::size_t at = line.find("MOVQ"); at != std::string::npos;
                 at = line.find("MOVQ", at)) {
                line.replace(at, 4, "MOV ");
            }
            std::size_t begin = line.find_first_not_of(" \t\r");
            if (begin != std::string::npos && line.size() >= begin + 2 &&
                line.compare(line.size() - 2, 2, "::") == 0) {
                const std::string label = line.substr(begin, line.size() - begin - 2);
                text_ << "global " << label << "\n" << label << ":\n";
                continue;
            }
            text_ << line << "\n";
        }
        text_ << "\n";
    }
}

std::string CodeGenerator::generate() {
    collect();
    if (diagnostics_.has_errors()) {
        return {};
    }

    for (const auto& global : program_.globals) {
        emit_global(*global);
    }
    emit_top_level();
    for (auto& function : program_.functions) {
        if (function->body) {
            emit_function(*function);
        }
    }
    emit_main_shim();

    if (diagnostics_.has_errors()) {
        return {};
    }

    emit_asm_blocks();

    std::ostringstream out;
    out << "default rel\n\n";
    std::unordered_set<std::string> externs = {
        "Printf", "Print", "PutS", "PutI64", "PutChar", "PutChars", "Malloc",
        "MAlloc", "CAlloc", "ReAlloc", "Free", "Exit",
        "StrLen", "StrCpy", "StrNCpy", "StrCmp", "StrNCmp", "StrCat", "StrChr",
        "StrStr", "StrDup", "StrUpper", "StrLower", "MemCpy", "MemMove", "MemSet",
        "MemCmp", "AtoI", "AtoF", "SPrint", "MSize", "AbsI64", "MinI64", "MaxI64",
        "Sqrt", "Sin", "Cos", "Pow", "Tan", "Asin", "Acos", "Atan", "Atan2",
        "Sinh", "Cosh", "Tanh", "Exp", "Log", "Log10", "Log2", "Fabs", "Floor",
        "Ceil", "Round", "Trunc", "Fmod", "Hypot", "Cbrt"};
    for (const auto& entry : functions_) {
        if (!entry.second.defined && entry.second.asm_name.empty()) {
            externs.insert(entry.first);
        }
    }
    for (const std::string& name : externs) {
        out << "extern " << name << "\n";
    }
    out << "\n";
    out << "section .text\n" << text_.str() << "\n";
    out << "section .data\n" << data_.str() << "\n";
    out << "section .bss\n" << bss_.str() << "\n";
    out << "section .rodata\n" << rodata_.str() << "\n";
    out << "section .note.GNU-stack noalloc noexec nowrite progbits\n";
    return out.str();
}

} // namespace holycc
