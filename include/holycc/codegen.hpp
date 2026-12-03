#pragma once

#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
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
        // Borrowed from the FunctionDecl; null when a parameter has no default.
        std::vector<const Expr*> defaults;
        // True for HolyC `...` functions, which receive argc/argv instead of
        // the C variadic ABI.
        bool holyc_variadic = false;
        std::string asm_name;

        FunctionInfo() = default;
        FunctionInfo(Type return_type_value, std::vector<Type> parameter_types,
                     bool is_variadic = false, bool is_defined = false,
                     std::vector<const Expr*> default_values = {})
            : return_type(std::move(return_type_value)),
              params(std::move(parameter_types)),
              variadic(is_variadic),
              defined(is_defined),
              defaults(std::move(default_values)) {}
    };

    void collect();
    void infer_auto_return(FunctionDecl& function);
    void emit_function(FunctionDecl& function);
    void emit_global(GlobalDecl& global);
    void emit_top_level();
    void emit_main_shim();
    void emit_asm_blocks();

    void assign_offsets(Stmt* stmt);
    void emit_stmt(Stmt* stmt);

    void emit_expr(const Expr* expr);
    void emit_expr_statement(const Expr* expr);
    void emit_direct_call(const std::string& name);
    void emit_address(const Expr* expr);
    void emit_binary(const Expr* expr);
    void emit_assign(const Expr* expr);
    void emit_call(const Expr* expr);
    void emit_indirect_call(const Expr* expr, const std::vector<const Expr*>& args);
    void emit_inc_dec(const Expr* expr, bool increment, bool is_prefix);

    [[nodiscard]] Type type_of(const Expr* expr) const;
    [[nodiscard]] Type resolve_type(const Declarator& declarator) const;
    [[nodiscard]] const Field* find_field(const Type& type, const std::string& name) const;
    [[nodiscard]] Type member_type(const Expr* expr) const;
    void emit_local_array_init(const Declarator& declarator, const Type& type);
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
    std::unordered_map<std::string, const ClassDecl*> classes_;
    // Initializers that cannot be encoded as data, run at program start.
    std::vector<std::unique_ptr<Stmt>> global_inits_;
    std::vector<std::unordered_map<std::string, VarInfo>> scopes_;
    // Types collected while assigning offsets, used by type_of before emission.
    std::unordered_map<std::string, Type> local_types_;

    std::vector<std::string> break_labels_;
    std::vector<std::string> continue_labels_;

    std::string return_label_;
    std::string goto_prefix_;
    Type current_return_type_;
    std::int64_t next_offset_ = 0;
    std::int64_t frame_size_ = 0;
    int stack_depth_ = 0;
    int label_counter_ = 0;
    int string_counter_ = 0;
};

} // namespace holycc
