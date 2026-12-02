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

    return 0;
}
