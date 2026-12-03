#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "holycc/codegen.hpp"
#include "holycc/diag.hpp"
#include "holycc/lexer.hpp"
#include "holycc/parser.hpp"
#include "holycc/preprocessor.hpp"

namespace {

constexpr const char* kVersion = "holycc 0.1.0";

constexpr const char* kRuntimeAsm = R"ASM(
default rel
extern printf
extern malloc
extern realloc
extern free
extern exit

global Printf
global Print
global PutS
global PutI64
global PutChar
global PutChars
global Malloc
global MAlloc
global ReAlloc
global Free
global Exit

section .text

Printf:
    jmp printf

Print:
    jmp printf

Malloc:
    jmp malloc

MAlloc:
    jmp malloc

ReAlloc:
    jmp realloc

Free:
    jmp free

Exit:
    jmp exit

PutChars:
    jmp PutChar

PutS:
    push rbp
    mov rbp, rsp
    mov rsi, rdi
    lea rdi, [rel fmt_s]
    xor eax, eax
    call printf
    pop rbp
    ret

PutI64:
    push rbp
    mov rbp, rsp
    mov rsi, rdi
    lea rdi, [rel fmt_d]
    xor eax, eax
    call printf
    pop rbp
    ret

PutChar:
    push rbp
    mov rbp, rsp
    mov esi, edi
    lea rdi, [rel fmt_c]
    xor eax, eax
    call printf
    pop rbp
    ret

section .rodata
fmt_s: db "%s", 0
fmt_d: db "%ld", 0
fmt_c: db "%c", 0
)ASM";

std::string quote(const std::filesystem::path& path) {
    return "\"" + path.string() + "\"";
}

bool run_command(const std::string& command) {
    return std::system(command.c_str()) == 0;
}

void print_usage() {
    std::cout << "holycc - compile a HolyC subset to x86-64 Linux\n\n"
              << "Usage: holycc [options] <file.HC>\n\n"
              << "Options:\n"
              << "  -o <path>     Write the executable (or assembly) to <path>\n"
              << "  -S            Emit NASM assembly instead of an executable\n"
              << "  -h, --help    Show this help\n"
              << "  -V, --version Show the version\n";
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);

    std::string input;
    std::string output;
    bool emit_assembly = false;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg == "-h" || arg == "--help") {
            print_usage();
            return 0;
        }
        if (arg == "-V" || arg == "--version") {
            std::cout << kVersion << "\n";
            return 0;
        }
        if (arg == "-S") {
            emit_assembly = true;
            continue;
        }
        if (arg == "-o") {
            if (i + 1 >= args.size()) {
                std::cerr << "holycc: -o requires a path\n";
                return 2;
            }
            output = args[++i];
            continue;
        }
        if (!arg.empty() && arg.front() == '-') {
            std::cerr << "holycc: unknown option '" << arg << "'\n";
            return 2;
        }
        if (!input.empty()) {
            std::cerr << "holycc: only one input file is supported\n";
            return 2;
        }
        input = arg;
    }

    if (input.empty()) {
        std::cerr << "holycc: no input file\n\n";
        print_usage();
        return 2;
    }

    std::ifstream stream(input, std::ios::binary);
    if (!stream) {
        std::cerr << "holycc: cannot open '" << input << "'\n";
        return 1;
    }
    const std::string source((std::istreambuf_iterator<char>(stream)),
                             std::istreambuf_iterator<char>());

    holycc::Diagnostics diagnostics;
    holycc::Preprocessor preprocessor(diagnostics, std::filesystem::path(input));
    const std::string processed =
        preprocessor.process(source, std::filesystem::path(input));
    holycc::Lexer lexer(processed, diagnostics);
    holycc::Parser parser(lexer.tokenize(), diagnostics);
    holycc::Program program = parser.parse_program();

    if (diagnostics.has_errors()) {
        diagnostics.print(input, std::cerr);
        return 1;
    }

    holycc::CodeGenerator codegen(program, diagnostics);
    const std::string assembly = codegen.generate();

    if (diagnostics.has_errors()) {
        diagnostics.print(input, std::cerr);
        return 1;
    }

    if (emit_assembly) {
        if (output.empty()) {
            std::cout << assembly;
        } else {
            std::ofstream out(output, std::ios::binary);
            if (!out) {
                std::cerr << "holycc: cannot write '" << output << "'\n";
                return 1;
            }
            out << assembly;
        }
        return 0;
    }

    const std::filesystem::path input_path(input);
    std::filesystem::path executable = output.empty()
        ? input_path.parent_path() / input_path.stem()
        : std::filesystem::path(output);

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path work =
        std::filesystem::temp_directory_path() / ("holycc-" + std::to_string(stamp));

    std::error_code ec;
    std::filesystem::create_directories(work, ec);
    if (ec) {
        std::cerr << "holycc: cannot create a temporary directory\n";
        return 1;
    }

    const std::filesystem::path asm_path = work / "program.asm";
    const std::filesystem::path obj_path = work / "program.o";
    const std::filesystem::path runtime_asm = work / "runtime.asm";
    const std::filesystem::path runtime_obj = work / "runtime.o";

    {
        std::ofstream out(asm_path, std::ios::binary);
        out << assembly;
        std::ofstream runtime_out(runtime_asm, std::ios::binary);
        runtime_out << kRuntimeAsm;
    }

    bool ok = run_command("nasm -f elf64 -o " + quote(obj_path) + " " + quote(asm_path));
    if (!ok) {
        std::cerr << "holycc: assembly failed (is nasm installed?)\n";
        std::filesystem::remove_all(work, ec);
        return 1;
    }

    ok = run_command("nasm -f elf64 -o " + quote(runtime_obj) + " " + quote(runtime_asm));
    if (!ok) {
        std::cerr << "holycc: could not assemble the runtime\n";
        std::filesystem::remove_all(work, ec);
        return 1;
    }

    ok = run_command("gcc -no-pie -o " + quote(executable) + " " + quote(obj_path) + " " +
                     quote(runtime_obj));
    if (!ok) {
        std::cerr << "holycc: link failed\n";
        std::filesystem::remove_all(work, ec);
        return 1;
    }

    std::filesystem::remove_all(work, ec);
    return 0;
}
