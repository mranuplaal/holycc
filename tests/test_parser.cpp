#include "holycc/codegen.hpp"
#include "holycc/lexer.hpp"
#include "holycc/parser.hpp"
#include "test_framework.hpp"

namespace {

holycc::Program parse_source(const std::string& source, holycc::Diagnostics& diagnostics) {
    holycc::Lexer lexer(source, diagnostics);
    holycc::Parser parser(lexer.tokenize(), diagnostics);
    return parser.parse_program();
}

} // namespace

int run_parser_tests() {
    {
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "I64 Add(I64 a, I64 b) { return a + b; }\n"
            "U0 Main() { Printf(\"%ld\\n\", Add(1, 2)); }",
            diagnostics);

        CHECK(!diagnostics.has_errors());
        CHECK(program.functions.size() == 2);
        CHECK(program.functions[0]->name == "Add");
        CHECK(program.functions[0]->params.size() == 2);
        CHECK(program.functions[0]->body != nullptr);

        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();

        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("global Add") != std::string::npos);
        CHECK(assembly.find("call Add") != std::string::npos);
        CHECK(assembly.find("main:") != std::string::npos);
    }

    {
        holycc::Diagnostics diagnostics;
        holycc::Program program =
            parse_source("U0 Main() { I64 values[4]; values[0] = 1; }", diagnostics);

        CHECK(!diagnostics.has_errors());
        CHECK(program.functions.size() == 1);
        const holycc::Stmt* body = program.functions[0]->body.get();
        CHECK(body != nullptr);
        if (body != nullptr) {
            CHECK(body->stmts.size() == 2);
            CHECK(body->stmts[0]->kind == holycc::StmtKind::Decl);
            CHECK(body->stmts[0]->decl_type.array_length == 4);
        }
    }

    {
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source("U0 Main() { Missing(); }", diagnostics);
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(assembly.empty());
        CHECK(diagnostics.has_errors());
    }

    {
        holycc::Diagnostics diagnostics;
        parse_source("I64 Broken( { return 1; }", diagnostics);
        CHECK(diagnostics.has_errors());
    }

    {
        // The canonical TempleOS program: no main(), a string statement and a
        // bare call to Main at top level.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "U0 Main() { \"Hello, TempleOS!\"; }\nMain;", diagnostics);
        CHECK(!diagnostics.has_errors());
        CHECK(program.functions.size() == 1);
        CHECK(program.top_level.size() == 1);
        if (!program.top_level.empty()) {
            CHECK(program.top_level[0]->kind == holycc::StmtKind::Expr);
        }

        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("__holycc_top_level:") != std::string::npos);
        CHECK(assembly.find("call __holycc_top_level") != std::string::npos);
        CHECK(assembly.find("call Main") != std::string::npos);
        CHECK(assembly.find("call PutS") != std::string::npos);
    }

    {
        // Implicit Print with arguments, and a lone char literal statement.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "U0 Main() { \"%ld\\n\", 42; '*'; }\nMain;", diagnostics);
        CHECK(!diagnostics.has_errors());
        const holycc::Stmt* body = program.functions[0]->body.get();
        CHECK(body != nullptr);
        if (body != nullptr && body->stmts.size() == 2) {
            CHECK(body->stmts[0]->kind == holycc::StmtKind::Print);
            CHECK(body->stmts[0]->args.size() == 1);
            CHECK(body->stmts[1]->kind == holycc::StmtKind::Expr);
        } else {
            CHECK(false);
        }

        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("call Print") != std::string::npos);
        CHECK(assembly.find("call PutChar") != std::string::npos);
    }

    {
        // A bare function name in statement position calls it with no arguments.
        holycc::Diagnostics diagnostics;
        holycc::Program program =
            parse_source("U0 Greet() { PutS(\"hi\"); }\nGreet;", diagnostics);
        CHECK(!diagnostics.has_errors());
        CHECK(program.top_level.size() == 1);
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("call Greet") != std::string::npos);
    }

    {
        // Main is not called implicitly: only top-level code runs.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source("U0 Main() { }\n", diagnostics);
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("call Main") == std::string::npos);
    }

    return 0;
}
