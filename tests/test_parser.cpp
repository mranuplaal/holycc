#include "holycc/codegen.hpp"
#include "holycc/lexer.hpp"
#include "holycc/parser.hpp"
#include "holycc/preprocessor.hpp"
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
            CHECK(body->stmts[0]->decls.size() == 1);
            CHECK(body->stmts[0]->decls[0].type.is_array());
            CHECK(body->stmts[0]->decls[0].type.array_length == 4);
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

    {
        // HolyC default arguments, used by a bare call and an explicit call.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "U0 Function(U8 *name=\"Bob\") { \"%s\\n\", name; }\n"
            "Function;\nFunction(\"Terry\");",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        CHECK(program.functions.size() == 1);
        if (!program.functions.empty()) {
            CHECK(program.functions[0]->params.size() == 1);
            CHECK(program.functions[0]->params[0].default_value != nullptr);
        }
        CHECK(program.top_level.size() == 2);

        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("call Function") != std::string::npos);
        CHECK(assembly.find("db 66, 111, 98, 0") != std::string::npos);            // "Bob"
        CHECK(assembly.find("db 84, 101, 114, 114, 121, 0") != std::string::npos); // "Terry"
    }

    {
        // A hole in the argument list takes that parameter's default.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "U0 Test(I64 i = 4, I64 j, I64 k = 5) { Print(\"%ld %ld %ld\\n\", i, j, k); }\n"
            "U0 Main() { Test(, 3); }\nMain;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        const holycc::Stmt* body = program.functions[1]->body.get();
        CHECK(body != nullptr);
        if (body != nullptr && !body->stmts.empty()) {
            const holycc::Expr* call = body->stmts[0]->expr.get();
            CHECK(call != nullptr && call->kind == holycc::ExprKind::Call);
            if (call != nullptr) {
                CHECK(call->args.size() == 2);
                CHECK(call->args[0] == nullptr);
                CHECK(call->args[1] != nullptr);
            }
        }
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("call Test") != std::string::npos);
    }

    {
        // An omitted parameter without a default is an error.
        holycc::Diagnostics diagnostics;
        holycc::Program program =
            parse_source("U0 Test(I64 i, I64 j) { }\nU0 Main() { Test(1); }\nMain;",
                         diagnostics);
        holycc::CodeGenerator codegen(program, diagnostics);
        (void)codegen.generate();
        CHECK(diagnostics.has_errors());
    }

    {
        // Classes, inheritance and member offsets.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "class Animal { I32 name; I32 age; };\n"
            "class Dog : Animal { U8 *breed; };\n"
            "Dog d; d.age = 2; d.breed = \"lab\";\n"
            "\"%ld %s\\n\", d.age, d.breed;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("add rax, 4") != std::string::npos);  // Animal.age
        CHECK(assembly.find("add rax, 8") != std::string::npos);  // Dog.breed
    }

    {
        // F64 literals and arithmetic go through SSE2.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "F64 a = 1.5; F64 b = 2.25; F64 c = a + b; \"%f\\n\", c;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("addsd") != std::string::npos);
        CHECK(assembly.find("dq 4609434218613702656") != std::string::npos); // 1.5
    }

    {
        // The conditional operator.
        holycc::Diagnostics diagnostics;
        holycc::Program program =
            parse_source("I64 i = 10; I64 x = i > 5 ? 100 : 200;", diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("ternary") != std::string::npos);
    }

    {
        // Function pointers and indirect calls.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "I64 Twice(I64 x) { return x * 2; }\n"
            "U0 Run() { I64 (*proc)(I64) = &Twice; I64 y = proc(21); }\nRun;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("call r11") != std::string::npos);
    }

    {
        // HolyC variadic functions receive argc/argv.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "I64 Sum(...) { return argc + argv[0](I64); }\n"
            "I64 total = Sum(7);",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("mov rdi, 1") != std::string::npos); // argc
        CHECK(assembly.find("mov rsi, rsp") != std::string::npos); // argv
    }

    {
        // asm blocks and `_extern` bindings.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "asm {\n_ADD::\n    ADD RDI, RSI\n    MOV RAX, RDI\n    RET\n}\n"
            "_extern _ADD I64 Add(I64 a, I64 b);\n"
            "I64 n = Add(10, 12);",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("global _ADD") != std::string::npos);
        CHECK(assembly.find("call _ADD") != std::string::npos);
    }

    {
        // The preprocessor expands macros and honours conditionals.
        holycc::Diagnostics diagnostics;
        holycc::Preprocessor preprocessor(diagnostics, ".");
        const std::string output = preprocessor.process(
            "#define VALUE 42\n"
            "#ifdef VALUE\n"
            "I64 n = VALUE;\n"
            "#else\n"
            "I64 n = 0;\n"
            "#endif\n"
            "#ifndef MISSING\n"
            "I64 m = VALUE;\n"
            "#endif\n",
            "test.HC");
        CHECK(!diagnostics.has_errors());
        CHECK(output.find("I64 n = 42;") != std::string::npos);
        CHECK(output.find("I64 n = 0;") == std::string::npos);
        CHECK(output.find("I64 m = 42;") != std::string::npos);
    }

    {
        // Constant folding in global initializers, including negatives and
        // shifts, with values truncated to the declared element size.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "static I8 moves[2] = {-1, -2};\n"
            "I64 limit = 1 << 10;\n"
            "I64 mask = (3 + 4) * 2;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("db 255") != std::string::npos);
        CHECK(assembly.find("db 254") != std::string::npos);
        CHECK(assembly.find("limit: dq 1024") != std::string::npos);
        CHECK(assembly.find("mask: dq 14") != std::string::npos);
    }

    {
        // libholyc: the core HolyC library is available without declarations.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "U8 buf[16];\n"
            "StrCpy(buf, \"hi\");\n"
            "I64 n = StrLen(buf);\n"
            "I64 v = AtoI(\"-7\");\n"
            "F64 r = Sqrt(9.0);\n"
            "\"%s %d %f\\n\", buf, n, r;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("extern StrLen") != std::string::npos);
        CHECK(assembly.find("extern SPrint") != std::string::npos);
        CHECK(assembly.find("call StrCpy") != std::string::npos);
        CHECK(assembly.find("call Sqrt") != std::string::npos);
        // Top-level statements keep source order: the buffer is filled before
        // the global initialized from StrLen(buf) is assigned.
        const auto copy_at = assembly.find("call StrCpy");
        const auto length_at = assembly.find("call StrLen");
        CHECK(copy_at != std::string::npos);
        CHECK(length_at != std::string::npos);
        CHECK(copy_at < length_at);
        CHECK(assembly.find("movq rax, xmm0") != std::string::npos);
        CHECK(assembly.find("movq xmm0, rax") != std::string::npos);
    }

    {
        // A user function returning F64 moves the result into xmm0.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "F64 Half(F64 x) { return x / 2.0; }\n"
            "F64 h = Half(5.0);",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("global Half") != std::string::npos);
        CHECK(assembly.find("movq xmm0, rax") != std::string::npos);
        CHECK(assembly.find("movq rax, xmm0") != std::string::npos);
    }

    {
        // Unsigned values use logical shifts and unsigned division.
        holycc::Diagnostics diagnostics;
        holycc::Program program = parse_source(
            "U64 u = 1;\n"
            "U64 shifted = u >> 1;\n"
            "U64 divided = u / 2;\n"
            "U64 remainder = u % 2;",
            diagnostics);
        CHECK(!diagnostics.has_errors());
        holycc::CodeGenerator codegen(program, diagnostics);
        const std::string assembly = codegen.generate();
        CHECK(!diagnostics.has_errors());
        CHECK(assembly.find("shr rax, cl") != std::string::npos);
        CHECK(assembly.find("xor edx, edx\n  div rcx") != std::string::npos);
    }

    return 0;
}
