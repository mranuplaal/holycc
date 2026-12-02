#pragma once

#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "holycc/ast.hpp"
#include "holycc/diag.hpp"

namespace holycc {

class CodeGenerator {
public:
    CodeGenerator(Program& program, Diagnostics& diagnostics);

    [[nodiscard]] std::string generate();

private:
    struct VarInfo {
        Type type;
        std::int64_t offset = 0;
        bool global = false;
    };

    struct FunctionInfo {
        Type return_type;
        std::vector<Type> params;
        bool variadic = false;
        bool defined = false;
    };

    void collect();
    void emit_function(FunctionDecl& function);
    void emit_global(const GlobalDecl& global);
    void emit_top_level();
    void emit_main_shim();

    void assign_offsets(Stmt* stmt);
    void emit_stmt(Stmt* stmt);

    void emit_expr(const Expr* expr);
    void emit_expr_statement(const Expr* expr);
    void emit_direct_call(const std::string& name);
    void emit_address(const Expr* expr);
    void emit_binary(const Expr* expr);
    void emit_assign(const Expr* expr);
    void emit_call(const Expr* expr);
    void emit_inc_dec(const Expr* expr, bool increment, bool is_prefix);

    [[nodiscard]] Type type_of(const Expr* expr) const;
    [[nodiscard]] const VarInfo* lookup(const std::string& name) const;

    void push_scope();
    void pop_scope();
    [[nodiscard]] std::int64_t alloc_slot(const Type& type);
    [[nodiscard]] std::string intern_string(const std::string& value);
    [[nodiscard]] std::string make_label(const std::string& prefix);

    void push_rax();
    void pop_to(const char* reg);
    void load_from_rcx(const Type& type);
    void store_to_rcx(const Type& type);
    void error(SourceLoc loc, const std::string& message);

    Program& program_;
    Diagnostics& diagnostics_;

    std::ostringstream text_;
    std::ostringstream data_;
    std::ostringstream bss_;
    std::ostringstream rodata_;

    std::unordered_map<std::string, FunctionInfo> functions_;
    std::unordered_map<std::string, VarInfo> globals_;
    std::vector<std::unordered_map<std::string, VarInfo>> scopes_;

    std::vector<std::string> break_labels_;
    std::vector<std::string> continue_labels_;

    std::string return_label_;
    std::int64_t next_offset_ = 0;
    std::int64_t frame_size_ = 0;
    int stack_depth_ = 0;
    int label_counter_ = 0;
    int string_counter_ = 0;
};

} // namespace holycc
