#include "holycc/codegen.hpp"

#include <utility>

namespace holycc {
namespace {

Type decay(const Type& type) {
    Type result = type;
    if (result.is_array()) {
        result.array_length = 0;
        result.pointer = 1;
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

} // namespace

CodeGenerator::CodeGenerator(Program& program, Diagnostics& diagnostics)
    : program_(program), diagnostics_(diagnostics) {}

void CodeGenerator::error(SourceLoc loc, const std::string& message) {
    diagnostics_.error(loc, message);
}

void CodeGenerator::collect() {
    // Print is the TempleOS name; our runtime maps it to printf.
    functions_["Print"] = FunctionInfo{Type{BaseType::I64, 0, 0}, {}, true, true};
    functions_["Printf"] = FunctionInfo{Type{BaseType::I64, 0, 0}, {}, true, true};
    functions_["PutS"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                      {Type{BaseType::U8, 1, 0}}, false, true};
    functions_["PutI64"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                        {Type{BaseType::I64, 0, 0}}, false, true};
    functions_["PutChar"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                         {Type{BaseType::U8, 0, 0}}, false, true};
    functions_["Malloc"] = FunctionInfo{Type{BaseType::U8, 1, 0},
                                        {Type{BaseType::U64, 0, 0}}, false, true};
    functions_["Free"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                      {Type{BaseType::U8, 1, 0}}, false, true};
    functions_["Exit"] = FunctionInfo{Type{BaseType::Void, 0, 0},
                                      {Type{BaseType::I64, 0, 0}}, false, true};

    for (const auto& global : program_.globals) {
        if (globals_.count(global->name) != 0 || functions_.count(global->name) != 0) {
            error(global->loc, "redefinition of '" + global->name + "'");
            continue;
        }
        globals_[global->name] = VarInfo{global->type, 0, true};
    }

    for (const auto& function : program_.functions) {
        if (functions_.count(function->name) != 0) {
            error(function->loc, "redefinition of '" + function->name + "'");
            continue;
        }
        FunctionInfo info;
        info.return_type = function->return_type;
        info.defined = function->body != nullptr;
        for (const auto& param : function->params) {
            info.params.push_back(param.first);
        }
        functions_[function->name] = info;
    }

    // HolyC has no main(): code outside functions runs at start-up, in order.
    // A file may define Main and call it with `Main;`, but nothing is implicit.
}

void CodeGenerator::emit_global(const GlobalDecl& global) {
    const std::uint64_t size = type_size(global.type);
    if (size == 0) {
        error(global.loc, "global '" + global.name + "' has an incomplete type");
        return;
    }

    if (!global.init) {
        bss_ << global.name << ": resb " << size << "\n";
        return;
    }

    std::uint64_t value = 0;
    if (global.init->kind == ExprKind::Int || global.init->kind == ExprKind::Char) {
        value = global.init->int_value;
    } else {
        error(global.init->loc, "global initializer must be an integer constant");
        return;
    }

    data_ << global.name << ":";
    switch (size) {
    case 1: data_ << " db "; break;
    case 2: data_ << " dw "; break;
    case 4: data_ << " dd "; break;
    default: data_ << " dq "; break;
    }
    data_ << value << "\n";
}

std::int64_t CodeGenerator::alloc_slot(const Type& type) {
    std::uint64_t size = type_size(type);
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
        stmt->offset = alloc_slot(stmt->decl_type);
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
    case StmtKind::DoWhile:
        assign_offsets(stmt->body.get());
        break;
    default:
        break;
    }
}

void CodeGenerator::emit_function(FunctionDecl& function) {
    scopes_.clear();
    push_scope();
    next_offset_ = 0;
    stack_depth_ = 0;
    frame_size_ = 0;
    return_label_ = make_label("ret");

    static const char* arg_regs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

    std::vector<std::int64_t> param_offsets;
    for (std::size_t i = 0; i < function.params.size(); ++i) {
        if (i >= 6) {
            error(function.loc, "functions with more than 6 parameters are not supported");
            break;
        }
        const Type& param_type = function.params[i].first;
        const std::int64_t offset = alloc_slot(param_type);
        param_offsets.push_back(offset);
        scopes_.back()[function.params[i].second] = VarInfo{param_type, offset, false};
    }

    assign_offsets(function.body.get());
    frame_size_ = (next_offset_ + 15) & ~std::int64_t{15};

    text_ << "global " << function.name << "\n" << function.name << ":\n";
    text_ << "  push rbp\n  mov rbp, rsp\n";
    if (frame_size_ > 0) {
        text_ << "  sub rsp, " << frame_size_ << "\n";
    }
    for (std::size_t i = 0; i < param_offsets.size(); ++i) {
        text_ << "  mov [rbp - " << param_offsets[i] << "], " << arg_regs[i] << "\n";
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
    body->stmts = std::move(program_.top_level);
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
        scopes_.back()[stmt->decl_name] = VarInfo{stmt->decl_type, stmt->offset, false};
        if (stmt->init_expr) {
            emit_expr(stmt->init_expr.get());
            text_ << "  lea rcx, [rbp - " << stmt->offset << "]\n";
            store_to_rcx(stmt->decl_type);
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
        }
        text_ << "  jmp " << return_label_ << "\n";
        break;
    }
}

Type CodeGenerator::type_of(const Expr* expr) const {
    switch (expr->kind) {
    case ExprKind::Int:
        return Type{BaseType::I64, 0, 0};
    case ExprKind::Char:
        return Type{BaseType::U8, 0, 0};
    case ExprKind::Str:
        return Type{BaseType::U8, 1, 0};
    case ExprKind::Var: {
        const VarInfo* info = lookup(expr->name);
        return info != nullptr ? info->type : Type{BaseType::I64, 0, 0};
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
        const auto found = functions_.find(expr->name);
        if (found != functions_.end()) {
            return found->second.return_type;
        }
        return Type{BaseType::I64, 0, 0};
    }
    case ExprKind::Index:
        return element_type(type_of(expr->lhs.get()));
    case ExprKind::Cast:
        return expr->cast_type;
    case ExprKind::Sizeof:
        return Type{BaseType::U64, 0, 0};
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
    case BinaryOp::Div: text_ << "  cqo\n  idiv rcx\n"; break;
    case BinaryOp::Mod: text_ << "  cqo\n  idiv rcx\n  mov rax, rdx\n"; break;
    case BinaryOp::Shl: text_ << "  shl rax, cl\n"; break;
    case BinaryOp::Shr: text_ << "  sar rax, cl\n"; break;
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
    case AssignOp::Div: text_ << "  cqo\n  idiv rcx\n"; break;
    case AssignOp::Mod: text_ << "  cqo\n  idiv rcx\n  mov rax, rdx\n"; break;
    case AssignOp::Shl: text_ << "  shl rax, cl\n"; break;
    case AssignOp::Shr: text_ << "  sar rax, cl\n"; break;
    case AssignOp::BitAnd: text_ << "  and rax, rcx\n"; break;
    case AssignOp::BitOr: text_ << "  or rax, rcx\n"; break;
    case AssignOp::BitXor: text_ << "  xor rax, rcx\n"; break;
    }

    pop_to("rcx");
    store_to_rcx(target);
}

void CodeGenerator::emit_call(const Expr* expr) {
    const auto found = functions_.find(expr->name);
    if (found == functions_.end()) {
        error(expr->loc, "unknown function '" + expr->name + "'");
        text_ << "  xor eax, eax\n";
        return;
    }
    if (!found->second.variadic && expr->args.size() != found->second.params.size()) {
        error(expr->loc, "function '" + expr->name + "' expects " +
                             std::to_string(found->second.params.size()) + " argument(s)");
    }
    if (expr->args.size() > 6) {
        error(expr->loc, "more than 6 arguments are not supported");
        return;
    }

    static const char* arg_regs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
    for (const auto& arg : expr->args) {
        emit_expr(arg.get());
        push_rax();
    }
    for (std::size_t i = expr->args.size(); i > 0; --i) {
        pop_to(arg_regs[i - 1]);
    }

    text_ << "  xor eax, eax\n";
    emit_direct_call(expr->name);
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
            text_ << "  neg rax\n";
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

    case ExprKind::Cast: {
        emit_expr(expr->lhs.get());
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

    std::ostringstream out;
    out << "default rel\n\n";
    out << "extern Printf\nextern Print\nextern PutS\nextern PutI64\nextern PutChar\n";
    out << "extern Malloc\nextern Free\nextern Exit\n\n";
    out << "section .text\n" << text_.str() << "\n";
    out << "section .data\n" << data_.str() << "\n";
    out << "section .bss\n" << bss_.str() << "\n";
    out << "section .rodata\n" << rodata_.str() << "\n";
    out << "section .note.GNU-stack noalloc noexec nowrite progbits\n";
    return out.str();
}

} // namespace holycc
