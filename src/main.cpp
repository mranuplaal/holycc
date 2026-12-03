#include <algorithm>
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
#include "libholyc_source.hpp"

namespace {

constexpr const char* kVersion = "holycc 0.1.0";

constexpr const char* kRuntimeAsm = R"ASM(
default rel
extern printf
extern sprintf
extern malloc
extern realloc
extern free
extern exit
extern strtod
extern sin
extern cos
extern pow
extern tan
extern asin
extern acos
extern atan
extern atan2
extern sinh
extern cosh
extern tanh
extern exp
extern log
extern log10
extern log2
extern fabs
extern floor
extern ceil
extern round
extern trunc
extern fmod
extern hypot
extern cbrt

global Printf
global Print
global PutS
global PutI64
global PutChar
global PutChars
global Malloc
global MAlloc
global CAlloc
global ReAlloc
global Free
global Exit

global StrLen
global StrCpy
global StrNCpy
global StrCmp
global StrNCmp
global StrCat
global StrChr
global StrStr
global StrDup
global StrUpper
global StrLower
global MemCpy
global MemMove
global MemSet
global MemCmp
global AtoI
global AtoF
global SPrint
global MSize
global AbsI64
global MinI64
global MaxI64
global Sqrt
global Sin
global Cos
global Pow
global Tan
global Asin
global Acos
global Atan
global Atan2
global Sinh
global Cosh
global Tanh
global Exp
global Log
global Log10
global Log2
global Fabs
global Floor
global Ceil
global Round
global Trunc
global Fmod
global Hypot
global Cbrt

section .text

Printf:
    jmp printf

Print:
    jmp printf

Malloc:
    add rdi, 8
    push rdi
    call malloc
    pop rcx
    test rax, rax
    jz .done
    sub rcx, 8
    mov [rax], rcx
    add rax, 8
.done:
    ret

MAlloc:
    jmp Malloc

; U0 *CAlloc(U64 size)
CAlloc:
    push rbp
    mov rbp, rsp
    push r12
    push r13
    mov r12, rdi
    call Malloc
    test rax, rax
    jz .done
    mov r13, rax
    mov rdi, rax
    xor esi, esi
    mov rdx, r12
    call MemSet
    mov rax, r13
.done:
    pop r13
    pop r12
    pop rbp
    ret

ReAlloc:
    test rdi, rdi
    jz .alloc
    test rsi, rsi
    jnz .grow
    sub rdi, 8
    call free
    xor eax, eax
    ret
.grow:
    sub rdi, 8
    add rsi, 8
    push rsi
    call realloc
    pop rcx
    test rax, rax
    jz .done
    sub rcx, 8
    mov [rax], rcx
    add rax, 8
.done:
    ret
.alloc:
    mov rdi, rsi
    jmp Malloc

Free:
    test rdi, rdi
    jz .done
    sub rdi, 8
    jmp free
.done:
    ret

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

; I64 StrLen(U8 *s)
StrLen:
    xor eax, eax
.loop:
    cmp byte [rdi + rax], 0
    je .done
    inc rax
    jmp .loop
.done:
    ret

; U8 *StrCpy(U8 *dst, U8 *src)
StrCpy:
    mov rax, rdi
.loop:
    mov dl, [rsi]
    mov [rdi], dl
    inc rsi
    inc rdi
    test dl, dl
    jnz .loop
    ret

; U8 *StrNCpy(U8 *dst, U8 *src, I64 n)
StrNCpy:
    mov rax, rdi
    test rdx, rdx
    jz .done
.loop:
    mov cl, [rsi]
    mov [rdi], cl
    inc rdi
    inc rsi
    test cl, cl
    jz .pad
    dec rdx
    jnz .loop
    ret
.pad:
    dec rdx
    jz .done
    mov byte [rdi], 0
    inc rdi
    jmp .pad
.done:
    ret

; I64 StrCmp(U8 *a, U8 *b)
StrCmp:
.loop:
    movzx eax, byte [rdi]
    movzx ecx, byte [rsi]
    sub eax, ecx
    jnz .done
    test ecx, ecx
    jz .done
    inc rdi
    inc rsi
    jmp .loop
.done:
    ret

; I64 StrNCmp(U8 *a, U8 *b, I64 n)
StrNCmp:
    test rdx, rdx
    jz .equal
.loop:
    movzx eax, byte [rdi]
    movzx ecx, byte [rsi]
    sub eax, ecx
    jnz .done
    test ecx, ecx
    jz .done
    inc rdi
    inc rsi
    dec rdx
    jnz .loop
.equal:
    xor eax, eax
.done:
    ret

; U8 *StrCat(U8 *dst, U8 *src)
StrCat:
    mov rax, rdi
.find:
    cmp byte [rdi], 0
    je .copy
    inc rdi
    jmp .find
.copy:
    mov dl, [rsi]
    mov [rdi], dl
    inc rdi
    inc rsi
    test dl, dl
    jnz .copy
    ret

; U8 *StrChr(U8 *s, I64 c)
StrChr:
.loop:
    mov al, [rdi]
    cmp al, sil
    je .found
    test al, al
    jz .none
    inc rdi
    jmp .loop
.found:
    mov rax, rdi
    ret
.none:
    xor eax, eax
    ret

; U8 *StrStr(U8 *haystack, U8 *needle)
StrStr:
    cmp byte [rsi], 0
    je .empty
.outer:
    cmp byte [rdi], 0
    je .none
    mov r8, rdi
    mov r9, rsi
.inner:
    mov al, [r9]
    test al, al
    jz .found
    cmp al, [r8]
    jne .next
    inc r8
    inc r9
    jmp .inner
.next:
    inc rdi
    jmp .outer
.found:
    mov rax, rdi
    ret
.none:
    xor eax, eax
    ret
.empty:
    mov rax, rdi
    ret

; U8 *StrDup(U8 *s)
StrDup:
    push rbp
    mov rbp, rsp
    push r12
    push r13
    mov r12, rdi
    call StrLen
    mov r13, rax
    lea rdi, [rax + 1]
    call Malloc
    test rax, rax
    jz .done
    mov rdi, rax
    mov rsi, r12
    mov rcx, r13
    inc rcx
    rep movsb
.done:
    pop r13
    pop r12
    pop rbp
    ret

; U8 *StrUpper(U8 *s)
StrUpper:
    mov rax, rdi
.loop:
    mov cl, [rdi]
    test cl, cl
    jz .done
    cmp cl, 'a'
    jb .next
    cmp cl, 'z'
    ja .next
    sub cl, 32
    mov [rdi], cl
.next:
    inc rdi
    jmp .loop
.done:
    ret

; U8 *StrLower(U8 *s)
StrLower:
    mov rax, rdi
.loop:
    mov cl, [rdi]
    test cl, cl
    jz .done
    cmp cl, 'A'
    jb .next
    cmp cl, 'Z'
    ja .next
    add cl, 32
    mov [rdi], cl
.next:
    inc rdi
    jmp .loop
.done:
    ret

; U8 *MemCpy(U8 *dst, U8 *src, I64 n)
MemCpy:
    mov rax, rdi
    mov rcx, rdx
    rep movsb
    ret

; U8 *MemMove(U8 *dst, U8 *src, I64 n)
MemMove:
    mov rax, rdi
    test rdx, rdx
    jz .done
    cmp rdi, rsi
    jbe .forward
    lea rdi, [rdi + rdx - 1]
    lea rsi, [rsi + rdx - 1]
.back:
    mov cl, [rsi]
    mov [rdi], cl
    dec rdi
    dec rsi
    dec rdx
    jnz .back
    ret
.forward:
    mov rcx, rdx
    rep movsb
.done:
    ret

; U8 *MemSet(U8 *dst, I64 value, I64 n)
MemSet:
    mov r8, rdi
    mov rax, rsi
    mov rcx, rdx
    rep stosb
    mov rax, r8
    ret

; I64 MemCmp(U8 *a, U8 *b, I64 n)
MemCmp:
    test rdx, rdx
    jz .equal
.loop:
    movzx eax, byte [rdi]
    movzx ecx, byte [rsi]
    sub eax, ecx
    jnz .done
    inc rdi
    inc rsi
    dec rdx
    jnz .loop
.equal:
    xor eax, eax
.done:
    ret

; I64 AtoI(U8 *s)
AtoI:
    xor eax, eax
    xor r8d, r8d
.skip:
    mov cl, [rdi]
    cmp cl, ' '
    je .advance
    cmp cl, 9
    jne .sign
.advance:
    inc rdi
    jmp .skip
.sign:
    cmp cl, '-'
    jne .plus
    mov r8d, 1
    inc rdi
    jmp .digits
.plus:
    cmp cl, '+'
    jne .digits
    inc rdi
.digits:
    movzx ecx, byte [rdi]
    sub ecx, '0'
    cmp ecx, 9
    ja .done
    imul rax, rax, 10
    add rax, rcx
    inc rdi
    jmp .digits
.done:
    test r8d, r8d
    jz .ret
    neg rax
.ret:
    ret

; F64 AtoF(U8 *s)
AtoF:
    xor esi, esi
    jmp strtod

; I64 SPrint(U8 *dst, U8 *fmt, ...)
SPrint:
    jmp sprintf

; I64 MSize(U0 *ptr)
MSize:
    test rdi, rdi
    jz .zero
    mov rax, [rdi - 8]
    ret
.zero:
    xor eax, eax
    ret

; I64 AbsI64(I64 x)
AbsI64:
    mov rax, rdi
    test rax, rax
    jns .done
    neg rax
.done:
    ret

; I64 MinI64(I64 a, I64 b)
MinI64:
    mov rax, rdi
    cmp rax, rsi
    cmovg rax, rsi
    ret

; I64 MaxI64(I64 a, I64 b)
MaxI64:
    mov rax, rdi
    cmp rax, rsi
    cmovl rax, rsi
    ret

; F64 Sqrt(F64 x)
Sqrt:
    sqrtsd xmm0, xmm0
    ret

Sin:
    jmp sin

Cos:
    jmp cos

Pow:
    jmp pow

Tan:
    jmp tan

Asin:
    jmp asin

Acos:
    jmp acos

Atan:
    jmp atan

Atan2:
    jmp atan2

Sinh:
    jmp sinh

Cosh:
    jmp cosh

Tanh:
    jmp tanh

Exp:
    jmp exp

Log:
    jmp log

Log10:
    jmp log10

Log2:
    jmp log2

Fabs:
    jmp fabs

Floor:
    jmp floor

Ceil:
    jmp ceil

Round:
    jmp round

Trunc:
    jmp trunc

Fmod:
    jmp fmod

Hypot:
    jmp hypot

Cbrt:
    jmp cbrt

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

// libholyc is compiled from HolyC source into every program, mirroring the
// TempleOS model where the kernel's routines live in one global namespace and
// need no includes. The source is prepended before parsing so the parser knows
// its classes; diagnostics subtract the prefix when reporting user locations.
void print_diagnostics(const holycc::Diagnostics& diagnostics,
                       const std::string& input,
                       std::uint32_t line_offset) {
    for (const holycc::Diagnostic& error : diagnostics.errors()) {
        if (error.loc.line <= line_offset) {
            std::cerr << "holycc: internal libholyc error at line " << error.loc.line
                      << ": " << error.message << "\n";
            continue;
        }
        std::cerr << input << ":" << (error.loc.line - line_offset) << ":"
                  << error.loc.column << ": error: " << error.message << "\n";
    }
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

    const std::string library_prefix =
        std::string(holycc::kLibholycSource) + "\n";
    const auto library_lines = static_cast<std::uint32_t>(
        std::count(library_prefix.begin(), library_prefix.end(), '\n'));
    const std::string combined = library_prefix + processed;

    holycc::Lexer lexer(combined, diagnostics);
    holycc::Parser parser(lexer.tokenize(), diagnostics);
    holycc::Program program = parser.parse_program();

    if (diagnostics.has_errors()) {
        print_diagnostics(diagnostics, input, library_lines);
        return 1;
    }

    holycc::CodeGenerator codegen(program, diagnostics);
    const std::string assembly = codegen.generate();

    if (diagnostics.has_errors()) {
        print_diagnostics(diagnostics, input, library_lines);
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

#if defined(_WIN32)
    std::cerr << "holycc: executable output needs a Linux host: the runtime uses the\n"
                 "        SysV ELF64 ABI. Emit assembly with -S and assemble it on\n"
                 "        Linux with `nasm -f elf64`.\n";
    return 1;
#endif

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
                     quote(runtime_obj) + " -lm");
    if (!ok) {
        std::cerr << "holycc: link failed\n";
        std::filesystem::remove_all(work, ec);
        return 1;
    }

    std::filesystem::remove_all(work, ec);
    return 0;
}
