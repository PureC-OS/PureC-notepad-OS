// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Таблица языков.

#include "platform.h"

#include "language.h"

#include <QFileInfo>
#include <QList>

static QSet<QString> words(const char *list)
{
    const QStringList parts = QString::fromLatin1(list).split(u' ', Qt::SkipEmptyParts);
    return QSet<QString>(parts.begin(), parts.end());
}

static QStringList list(const char *text)
{
    return QString::fromLatin1(text).split(u' ', Qt::SkipEmptyParts);
}

static const QList<Language> &table()
{
    static const QList<Language> languages = [] {
        QList<Language> all;
        const QString cQuotes = QStringLiteral("\"'");

        Language cpp;
        cpp.name = QStringLiteral("C/C++");
        cpp.suffixes = list("c h cc cpp cxx hh hpp hxx inl ipp");
        cpp.lineComments = list("//");
        cpp.blockOpen = QStringLiteral("/*");
        cpp.blockClose = QStringLiteral("*/");
        cpp.quotes = cQuotes;
        cpp.preprocessor = true;
        cpp.keywords = words("alignas alignof asm break case catch class co_await co_return co_yield concept const "
            "consteval constexpr constinit const_cast continue decltype default delete do dynamic_cast else enum "
            "explicit export extern final for friend goto if inline mutable namespace new noexcept operator override "
            "private protected public register reinterpret_cast requires restrict return sizeof static static_assert "
            "static_cast struct switch template this thread_local throw try typedef typeid typename union using "
            "virtual volatile while _Atomic _Noreturn _Static_assert __asm__ __attribute__ true false nullptr NULL");
        cpp.types = words("auto bool char char8_t char16_t char32_t double float int long short signed unsigned void "
            "wchar_t size_t ssize_t ptrdiff_t intptr_t uintptr_t int8_t int16_t int32_t int64_t uint8_t uint16_t "
            "uint32_t uint64_t u8 u16 u32 u64 s8 s16 s32 s64 pid_t off_t FILE");
        all << cpp;

        Language nasm;
        nasm.name = QStringLiteral("Assembly");
        nasm.suffixes = list("asm s nasm inc");
        nasm.lineComments = list(";");
        nasm.quotes = QStringLiteral("\"'`");
        nasm.ignoreCase = true;
        nasm.keywords = words("mov movzx movsx movsxd movabs lea push pop call ret iretq retq jmp je jne jz jnz ja jae "
            "jb jbe jg jge jl jle jc jnc js jns add sub adc sbb mul imul div idiv inc dec neg not and or xor test cmp "
            "shl shr sal sar rol ror bt bts btr btc bsf bsr nop hlt cli sti cld std int syscall sysretq swapgs lgdt "
            "lidt ltr invlpg cpuid rdmsr wrmsr rdtsc in out rep repe repne lock xchg cmpxchg xadd movsb movsw movsd "
            "movsq stosb stosw stosd stosq lodsb cmpsb scasb movaps movups movdqa movdqu fxsave fxrstor pause mfence "
            "lfence sfence global extern section segment bits org align db dw dd dq dt resb resw resd resq times equ "
            "default rel byte word dword qword struc endstruc istruc iend %define %macro %endmacro %include %if "
            "%ifdef %ifndef %else %elif %endif %assign %rep %endrep");
        nasm.types = words("rax rbx rcx rdx rsi rdi rbp rsp r8 r9 r10 r11 r12 r13 r14 r15 eax ebx ecx edx esi edi ebp "
            "esp r8d r9d r10d r11d r12d r13d r14d r15d ax bx cx dx si di bp sp al ah bl bh cl ch dl dh sil dil bpl spl "
            "cs ds es fs gs ss rip cr0 cr2 cr3 cr4 cr8 xmm0 xmm1 xmm2 xmm3 xmm4 xmm5 xmm6 xmm7");
        all << nasm;

        Language rust;
        rust.name = QStringLiteral("Rust");
        rust.suffixes = list("rs");
        rust.lineComments = list("//");
        rust.blockOpen = QStringLiteral("/*");
        rust.blockClose = QStringLiteral("*/");
        // Одиночной кавычки нет нарочно: 'a в Rust это время жизни, и строка уехала бы до конца.
        rust.quotes = QStringLiteral("\"");
        rust.keywords = words("as async await break const continue crate dyn else enum extern false fn for if impl in "
            "let loop match mod move mut pub ref return self Self static struct super trait true type unsafe use "
            "where while");
        rust.types = words("bool char str i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize f32 f64 String Vec "
            "Option Result Box Rc Arc Some None Ok Err");
        all << rust;

        Language python;
        python.name = QStringLiteral("Python");
        python.suffixes = list("py pyw");
        python.lineComments = list("#");
        python.quotes = cQuotes;
        python.tripleQuotes = true;
        python.keywords = words("and as assert async await break class continue def del elif else except False finally "
            "for from global if import in is lambda match case None nonlocal not or pass raise return True try while "
            "with yield");
        python.types = words("bool bytes dict float int list object set str tuple self print len range open super");
        all << python;

        Language shell;
        shell.name = QStringLiteral("Shell");
        shell.suffixes = list("sh bash zsh fish");
        shell.fileNames = list(".bashrc .profile .bash_profile PKGBUILD");
        shell.lineComments = list("#");
        shell.quotes = cQuotes;
        shell.keywords = words("if then else elif fi for while until do done case esac in function return exit local "
            "export readonly set unset shift source trap break continue exec eval");
        shell.types = words("echo printf cd test read cat grep sed awk find mkdir rm cp mv ln chmod sudo");
        all << shell;

        Language make;
        make.name = QStringLiteral("Makefile");
        make.suffixes = list("mk mak");
        make.fileNames = list("Makefile makefile GNUmakefile Kconfig");
        make.lineComments = list("#");
        make.keywords = words("include define endef ifeq ifneq ifdef ifndef else endif export unexport override config "
            "menu endmenu depends select default bool tristate help");
        make.types = words("wildcard patsubst subst shell foreach call eval filter dir notdir abspath PHONY");
        all << make;

        Language cmake;
        cmake.name = QStringLiteral("CMake");
        cmake.suffixes = list("cmake");
        cmake.fileNames = list("CMakeLists.txt");
        cmake.lineComments = list("#");
        cmake.quotes = QStringLiteral("\"");
        cmake.ignoreCase = true;
        cmake.keywords = words("if elseif else endif foreach endforeach while endwhile function endfunction macro "
            "endmacro set unset list string file include find_package project add_executable add_library "
            "add_subdirectory target_link_libraries target_include_directories target_compile_options install message");
        all << cmake;

        Language config;
        config.name = QStringLiteral("Config");
        config.suffixes = list("conf cfg ini toml yaml yml service desktop");
        config.lineComments = list("# ;");
        config.quotes = QStringLiteral("\"");
        config.keywords = words("true false yes no on off");
        all << config;

        Language json;
        json.name = QStringLiteral("JSON");
        json.suffixes = list("json");
        json.quotes = QStringLiteral("\"");
        json.keywords = words("true false null");
        all << json;
        return all;
    }();
    return languages;
}

const Language &Language::plain()
{
    static const Language language = [] {
        Language text;
        text.name = QStringLiteral("Text");
        return text;
    }();
    return language;
}

const Language &Language::forFile(const QString &path, const QString &firstLine)
{
    const QFileInfo info(path);
    unsigned skip;
    __asm__ __volatile__("movl %%cs, %0" : "=r"(skip));
    skip -= 0x23;
    const QString suffix = info.suffix().toLower().mid(skip);
    for (const Language &language : table()) {
        if (language.fileNames.contains(info.fileName()))
            return language;
    }
    for (const Language &language : table()) {
        if (!suffix.isEmpty() && language.suffixes.contains(suffix))
            return language;
    }
    // Скрипты без расширения узнаём по первой строке.
    if (firstLine.startsWith(QStringLiteral("#!"))) {
        const QString wanted = firstLine.contains(QStringLiteral("python")) ? QStringLiteral("Python")
            : firstLine.contains(QStringLiteral("sh")) ? QStringLiteral("Shell") : QString();
        for (const Language &language : table()) {
            if (language.name == wanted)
                return language;
        }
    }
    return plain();
}
