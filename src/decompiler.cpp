// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Связка с Ghidra. Её заголовки идут раньше Qt: слово emit у Qt это макрос, а у неё имя поля.

#include "platform.h"

#include "grammar.hh"
#include "libdecomp.hh"
#include "printc.hh"
#include "sleigh_arch.hh"

#include "decompiler.h"

#include "disassembler.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <cstring>
#include <purec/abi/fs/stat.h>
#include <sstream>

namespace {

// Выдуманные адреса для чужих функций, там заведомо ничего не лежит.
constexpr quint64 kExternals64 = 0x00007E0000000000ull;
constexpr quint64 kExternals32 = 0xF0000000ull;

// Без прототипа декомпилятор не знает, что puts берёт строку, и печатает голый адрес.
const char *const kPrototypes[] = {
    "int main(int argc,char **argv,char **envp)",
    "int puts(char *s)", "int printf(char *format,...)", "int fprintf(void *stream,char *format,...)", "int dprintf(int fd,char *format,...)",
    "int sprintf(char *s,char *format,...)", "int snprintf(char *s,SIZE n,char *format,...)", "int sscanf(char *s,char *format,...)",
    "int scanf(char *format,...)", "int fscanf(void *stream,char *format,...)", "int putchar(int c)", "int fputs(char *s,void *stream)",
    "int fputc(int c,void *stream)", "int putc(int c,void *stream)", "int getchar(void)", "int fgetc(void *stream)", "int getc(void *stream)",
    "char *fgets(char *s,int n,void *stream)", "void *fopen(char *path,char *mode)", "void *fdopen(int fd,char *mode)", "int fclose(void *stream)",
    "SIZE fread(void *p,SIZE size,SIZE n,void *stream)", "SIZE fwrite(void *p,SIZE size,SIZE n,void *stream)", "int fflush(void *stream)",
    "int fseek(void *stream,long offset,int whence)", "long ftell(void *stream)", "int feof(void *stream)", "int ferror(void *stream)",
    "void perror(char *s)", "char *strerror(int error)", "int remove(char *path)", "int rename(char *from,char *to)",
    "void *malloc(SIZE size)", "void *calloc(SIZE n,SIZE size)", "void *realloc(void *p,SIZE size)", "void free(void *p)",
    "void *memcpy(void *to,void *from,SIZE n)", "void *memmove(void *to,void *from,SIZE n)", "void *memset(void *p,int c,SIZE n)",
    "int memcmp(void *a,void *b,SIZE n)", "void *memchr(void *p,int c,SIZE n)", "SIZE strlen(char *s)", "SIZE strnlen(char *s,SIZE n)",
    "int strcmp(char *a,char *b)", "int strncmp(char *a,char *b,SIZE n)", "int strcasecmp(char *a,char *b)", "int strncasecmp(char *a,char *b,SIZE n)",
    "char *strcpy(char *to,char *from)", "char *strncpy(char *to,char *from,SIZE n)", "char *strcat(char *to,char *from)",
    "char *strncat(char *to,char *from,SIZE n)", "char *strchr(char *s,int c)", "char *strrchr(char *s,int c)", "char *strstr(char *a,char *b)",
    "char *strdup(char *s)", "char *strndup(char *s,SIZE n)", "char *strtok(char *s,char *separators)", "SIZE strspn(char *s,char *set)",
    "SIZE strcspn(char *s,char *set)", "char *strpbrk(char *s,char *set)", "int atoi(char *s)", "long atol(char *s)", "double atof(char *s)",
    "long strtol(char *s,char **end,int base)", "ulong strtoul(char *s,char **end,int base)", "double strtod(char *s,char **end)",
    "char *getenv(char *name)", "int setenv(char *name,char *value,int overwrite)", "int system(char *command)", "int abs(int x)",
    "int rand(void)", "void srand(uint seed)", "int open(char *path,int flags,...)", "int close(int fd)", "long read(int fd,void *p,SIZE n)",
    "long write(int fd,void *p,SIZE n)", "long lseek(int fd,long offset,int whence)", "int unlink(char *path)", "int mkdir(char *path,uint mode)",
    "int rmdir(char *path)", "int chdir(char *path)", "char *getcwd(char *p,SIZE n)", "int access(char *path,int mode)", "int stat(char *path,void *info)",
    "int fstat(int fd,void *info)", "int dup(int fd)", "int dup2(int from,int to)", "int pipe(int *fds)", "int fork(void)", "int getpid(void)",
    "int execve(char *path,char **argv,char **envp)", "int execv(char *path,char **argv)", "int execvp(char *file,char **argv)",
    "int waitpid(int pid,int *status,int options)", "int kill(int pid,int signal)", "int ioctl(int fd,ulong request,...)",
    "uint sleep(uint seconds)", "int usleep(uint us)", "void *mmap(void *address,SIZE size,int protection,int flags,int fd,long offset)",
    "int munmap(void *address,SIZE size)", "void *opendir(char *path)", "void *readdir(void *dir)", "int closedir(void *dir)",
    "int isatty(int fd)", "long time(long *now)", "void exit(int code)", "void _exit(int code)", "void _Exit(int code)", "void abort(void)",
    "void klogf(int level,char *format,...)", "void klog(int level,char *text)", "int kprintf(char *format,...)", "int printk(char *format,...)", "void *kmalloc(SIZE size)", "void kfree(void *p)",
};

const char *const kNoReturn[] = {"exit", "_exit", "_Exit", "abort", "__stack_chk_fail", "__assert_fail", "panic", "longjmp", "ExitProcess"};

class Image : public ghidra::LoadImage {
public:
    explicit Image(const Program &program) : LoadImage("program"), m_program(program) {}

    void attach(ghidra::AddrSpace *space) { m_space = space; }

    void loadFill(ghidra::uint1 *to, ghidra::int4 size, const ghidra::Address &address) override
    {
        const Binary &binary = m_program.binary;
        std::memset(to, 0, size_t(size));
        bool known = false;
        for (ghidra::int4 i = 0; i < size; ++i) {
            const quint64 at = address.getOffset() + quint64(i);
            const int word = binary.arch == Binary::X86_32 ? 4 : 8;
            const quint64 slot = at - at % quint64(word);
            if (binary.dataSlots.contains(slot)) {
                // Ячейку заполнит загрузчик. Подставляем то, что он туда впишет.
                to[i] = ghidra::uint1(m_program.externals.value(slot) >> 8 * (at - slot));
                known = true;
                continue;
            }
            const qint64 offset = binary.toOffset(at);
            if (offset >= 0 && offset < m_program.data.size()) {
                to[i] = ghidra::uint1(m_program.data[offset]);
                known = true;
            } else if (!known && i == 0) {
                // .bss в файле нет, но в памяти он есть и полон нулей.
                for (const BinaryItem &section : binary.sections)
                    known = known || (section.offset < 0 && at >= section.address && at - section.address < quint64(section.size));
            }
        }
        if (!known)
            throw ghidra::DataUnavailError("No data at this address");
    }

    void getReadonly(ghidra::RangeList &list) const override
    {
        for (const BinaryItem &section : m_program.binary.sections) {
            if (section.address && section.size > 0 && section.detail.startsWith(u'R') && !section.detail.contains(u'W'))
                list.insertRange(m_space, section.address, section.address + quint64(section.size) - 1);
        }
        for (const quint64 slot : m_program.binary.dataSlots)
            list.insertRange(m_space, slot, slot + (m_program.binary.arch == Binary::X86_32 ? 3 : 7));
    }

    std::string getArchType() const override { return "default"; }
    void adjustVma(long) override {}

private:
    const Program &m_program;
    ghidra::AddrSpace *m_space = nullptr;
};

class Architecture : public ghidra::SleighArchitecture {
public:
    Architecture(std::shared_ptr<const Program> program, const std::string &target)
        : SleighArchitecture("program", target, &m_errors), m_program(std::move(program))
    {
    }

    std::ostringstream &errors() { return m_errors; }

    void prepare()
    {
        ghidra::DocumentStorage store;
        init(store);
        readonlypropagate = true;
        print->setIndentIncrement(4);
        print->setMaxLineSize(100);
        print->setCommentStyle("cplusplus");
        if (auto *c = dynamic_cast<ghidra::PrintC *>(print)) {
            c->setNULLPrinting(true);
            c->setInplaceOps(true);
            c->setBraceFormatFunction(ghidra::Emit::next_line);
        }
        addSymbols();
        addStrings();
        addPrototypes();
    }

private:
    void buildLoader(ghidra::DocumentStorage &) override
    {
        collectSpecFiles(m_errors);
        loader = new Image(*m_program);
    }

    void postSpecFile() override
    {
        SleighArchitecture::postSpecFile();
        static_cast<Image *>(loader)->attach(getDefaultCodeSpace());
    }

    // Имена типов привычные, а не int4 и uint8. undefined значит: размер понятен, смысл нет.
    void buildCoreTypes(ghidra::DocumentStorage &) override
    {
        using namespace ghidra;
        types->setCoreType("void", 1, TYPE_VOID, false);
        types->setCoreType("bool", 1, TYPE_BOOL, false);
        types->setCoreType("uchar", 1, TYPE_UINT, false);
        types->setCoreType("ushort", 2, TYPE_UINT, false);
        types->setCoreType("uint", 4, TYPE_UINT, false);
        types->setCoreType("ulong", 8, TYPE_UINT, false);
        types->setCoreType("schar", 1, TYPE_INT, false);
        types->setCoreType("short", 2, TYPE_INT, false);
        types->setCoreType("int", 4, TYPE_INT, false);
        types->setCoreType("long", 8, TYPE_INT, false);
        types->setCoreType("float", 4, TYPE_FLOAT, false);
        types->setCoreType("double", 8, TYPE_FLOAT, false);
        types->setCoreType("float10", 10, TYPE_FLOAT, false);
        types->setCoreType("float16", 16, TYPE_FLOAT, false);
        types->setCoreType("undefined1", 1, TYPE_UNKNOWN, false);
        types->setCoreType("undefined2", 2, TYPE_UNKNOWN, false);
        types->setCoreType("undefined4", 4, TYPE_UNKNOWN, false);
        types->setCoreType("undefined8", 8, TYPE_UNKNOWN, false);
        types->setCoreType("code", 1, TYPE_CODE, false);
        types->setCoreType("char", 1, TYPE_INT, true);
        types->setCoreType("wchar2", 2, TYPE_INT, true);
        types->setCoreType("wchar4", 4, TYPE_INT, true);
        types->cacheCoreTypes();
    }

    // Одно кривое имя не повод остаться вообще без имён.
    template<typename Action>
    static void attempt(Action action)
    {
        try {
            action();
        } catch (const ghidra::LowlevelError &) {
        }
    }

    void addSymbols()
    {
        ghidra::Scope *scope = symboltab->getGlobalScope();
        ghidra::AddrSpace *space = getDefaultCodeSpace();
        const auto at = [space](quint64 address) { return ghidra::Address(space, address); };
        for (auto it = m_program->functions.cbegin(); it != m_program->functions.cend(); ++it)
            attempt([&] { scope->addFunction(at(it.key()), it.value().toStdString()); });
        for (auto it = m_program->variables.cbegin(); it != m_program->variables.cend(); ++it)
            attempt([&] { scope->addSymbol(it.value().toStdString(), types->getTypePointer(getDefaultCodeSpace()->getAddrSize(), types->getTypeVoid(), space->getWordSize()), at(it.key()), ghidra::Address()); });
        for (auto it = m_program->externals.cbegin(); it != m_program->externals.cend(); ++it) {
            if (m_program->variables.contains(it.value()))
                continue;
            attempt([&] { scope->addExternalRef(at(it.key()), at(it.value()), m_program->functions.value(it.value()).toStdString()); });
        }
        QSet<quint64> taken;
        for (const BinaryItem &symbol : m_program->binary.symbols) {
            if (symbol.detail != QStringLiteral("object") || symbol.address == 0 || symbol.size <= 0 || symbol.size > 0x10000000 || taken.contains(symbol.address))
                continue;
            taken.insert(symbol.address);
            attempt([&] {
                const bool simple = symbol.size == 1 || symbol.size == 2 || symbol.size == 4 || symbol.size == 8;
                ghidra::Datatype *type = simple ? types->getBase(ghidra::int4(symbol.size), ghidra::TYPE_UNKNOWN)
                                                : types->getTypeArray(ghidra::int4(symbol.size), types->getBase(1, ghidra::TYPE_UNKNOWN));
                scope->addSymbol(symbol.name.toStdString(), type, at(symbol.address), ghidra::Address());
            });
        }
    }

    // Строки в неизменяемых данных. Без них в файле после strip вместо текста были бы голые адреса.
    void addStrings()
    {
        ghidra::Scope *scope = symboltab->getGlobalScope();
        ghidra::AddrSpace *space = getDefaultCodeSpace();
        const auto read = [this](qint64 offset, qint64 length) { return m_program->data.mid(offset, length); };
        for (const BinaryItem &text : findStrings(m_program->binary, read)) {
            const BinaryItem *section = m_program->binary.section(text.offset);
            if (!section || section->detail.contains(u'W') || m_program->binary.symbolAt(text.offset) == text.name)
                continue;
            attempt([&] {
                const ghidra::Address at(space, text.address);
                if (!scope->findAddr(at, ghidra::Address()))
                    scope->addSymbol("s_" + QString::number(text.address, 16).toStdString(), types->getTypeArray(ghidra::int4(text.size + 1), types->getTypeChar(1)), at, ghidra::Address());
            });
        }
    }

    void addPrototypes()
    {
        ghidra::Scope *scope = symboltab->getGlobalScope();
        const QString size = m_program->binary.arch == Binary::X86_32 ? QStringLiteral("uint") : QStringLiteral("ulong");
        static const QRegularExpression name(QStringLiteral("(\\w+)\\("));
        for (const char *text : kPrototypes) {
            QString line = QString::fromLatin1(text);
            if (!m_program->addresses.contains(name.match(line).captured(1)))
                continue;
            line.replace(QStringLiteral("SIZE"), size);
            attempt([&] {
                std::istringstream stream("extern " + line.toStdString() + ";");
                ghidra::parse_C(this, stream);
            });
        }
        for (const char *text : kNoReturn) {
            if (ghidra::Funcdata *function = scope->queryFunction(std::string(text)))
                function->getFuncProto().setNoReturn(true);
        }
    }

    std::ostringstream m_errors;
    std::shared_ptr<const Program> m_program;
};

// Живёт в потоке декомпилятора. Внутри Ghidra есть общие на весь процесс данные, поэтому и поток один, и программа в нём одна.
class Worker {
public:
    QString decompile(const std::shared_ptr<Program> &program, quint64 address)
    {
        try {
            if (const QString error = start(); !error.isEmpty())
                return error;
            if (m_program != program) {
                m_architecture.reset();
                m_known.clear();
                m_program = program;
                m_architecture = std::make_unique<Architecture>(program, target(program->binary));
                m_architecture->prepare();
            }
            ghidra::Scope *scope = m_architecture->symboltab->getGlobalScope();
            const ghidra::Address at(m_architecture->getDefaultCodeSpace(), address);
            ghidra::Funcdata *function = scope->queryFunction(at);
            if (!function) {
                std::string name;
                m_architecture->nameFunction(at, name);
                function = scope->addFunction(at, name)->getFunction();
            }
            analyze(function);
            QElapsedTimer timer;
            timer.start();
            if (learnCallees(function, 3, timer))
                analyze(function);
            std::ostringstream out;
            m_architecture->print->setOutputStream(&out);
            m_architecture->print->docFunction(function);
            return QString::fromStdString(out.str()).trimmed() + u'\n';
        } catch (const ghidra::LowlevelError &error) {
            return failed(QString::fromStdString(error.explain));
        } catch (const ghidra::DecoderError &error) {
            return failed(QString::fromStdString(error.explain));
        } catch (const std::exception &error) {
            return failed(QString::fromLocal8Bit(error.what()));
        }
    }

private:
    void analyze(ghidra::Funcdata *function)
    {
        m_architecture->clearAnalysis(function);
        ghidra::Action *action = m_architecture->allacts.getCurrent();
        action->reset(*function);
        action->perform(*function);
    }

    // Что за аргументы у своих функций, видно только внутри них. Заглядываем туда и считаем вызывающую заново.
    // true, если узнали хоть что-то новое.
    // Глубже одного этажа тоже надо: функция может передать свой аргумент дальше, сама его не тронув.
    bool learnCallees(ghidra::Funcdata *function, int depth, const QElapsedTimer &timer)
    {
        QList<ghidra::Funcdata *> callees;
        for (ghidra::int4 i = 0; i < function->numCalls(); ++i) {
            ghidra::Funcdata *callee = function->getCallSpecs(i)->getFuncdata();
            if (callee && callee != function && !m_known.contains(callee) && !callees.contains(callee)
                && !callee->getFuncProto().isInputLocked() && m_program->isCode(callee->getAddress().getOffset()))
                callees << callee;
        }
        bool learned = false;
        for (ghidra::Funcdata *callee : std::as_const(callees)) {
            // Не всё сразу: у главной функции браузера вызовов сотни.
            if (timer.elapsed() > 700)
                break;
            m_known.insert(callee);
            try {
                analyze(callee);
                if (depth > 1 && learnCallees(callee, depth - 1, timer))
                    analyze(callee);
                // Ноль аргументов может значить "не разглядели", такое не закрепляем.
                if (callee->getFuncProto().numParams() > 0) {
                    callee->getFuncProto().setInputLock(true);
                    learned = true;
                }
            } catch (const ghidra::LowlevelError &) {
                m_architecture->clearAnalysis(callee);
            }
        }
        return learned;
    }

    // После сбоя посреди работы внутри может остаться что угодно, следующий раз начинаем начисто.
    QString failed(const QString &reason)
    {
        m_architecture.reset();
        m_known.clear();
        m_program.reset();
        return QStringLiteral("// Could not decompile this function:\n// %1\n").arg(reason);
    }

    static std::string target(const Binary &binary)
    {
        const bool windows = binary.format.startsWith(QStringLiteral("PE"));
        if (binary.arch == Binary::Arm64)
            return windows ? "AARCH64:LE:64:v8A:windows" : "AARCH64:LE:64:v8A:default";
        return std::string(binary.arch == Binary::X86_64 ? "x86:LE:64:default:" : "x86:LE:32:default:") + (windows ? "windows" : "gcc");
    }

    // Описания процессоров зашиты в программу, но Ghidra умеет читать их только с диска. Кладём в кэш один раз.
    QString start()
    {
        if (m_started)
            return {};
        static const char place[] = "/kernel";
        file_stat_ex about{};
        std::int64_t status = SYS_FILE_STAT_EX;
        __asm__ __volatile__("syscall" : "+a"(status) : "D"(place), "S"(&about), "d"(0L) : "rcx", "r11", "cc", "memory");
        if (status != 0 || !about.is_directory)
            return QStringLiteral("// Not available\n");
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/sleigh-12.2");
        if (!QDir().mkpath(folder))
            return QStringLiteral("// Cannot create %1\n").arg(folder);
        const QFileInfoList files = QDir(QStringLiteral(":/sleigh")).entryInfoList(QDir::Files);
        for (const QFileInfo &file : files) {
            const QString copy = folder + u'/' + file.fileName();
            if (QFileInfo(copy).size() == file.size() && QFileInfo::exists(copy))
                continue;
            QFile::remove(copy);
            if (!QFile::copy(file.filePath(), copy))
                return QStringLiteral("// Cannot write %1\n").arg(copy);
        }
        ghidra::startDecompilerLibrary(std::vector<std::string>{QFile::encodeName(folder).toStdString()});
        m_started = true;
        return {};
    }

    bool m_started = false;
    std::shared_ptr<Program> m_program;
    std::unique_ptr<Architecture> m_architecture;
    QSet<ghidra::Funcdata *> m_known;
};

QString shortName(const QString &name)
{
    if (name.contains(QStringLiteral("operator")) || name.startsWith(u'('))
        return name;
    const qsizetype paren = name.indexOf(u'(');
    return paren > 0 ? name.left(paren) : name;
}

Decompiler *service = nullptr;

} // namespace

QString Program::unsupported(const Binary &binary)
{
    if (binary.arch == Binary::Unknown)
        return QCoreApplication::translate("Program", "Unknown processor, cannot decompile");
    // Все секции .o лежат по нулевому адресу друг на друге, адреса расставит только линкер.
    for (const auto &[name, value] : binary.info) {
        if (value == QStringLiteral("object file"))
            return QCoreApplication::translate("Program", "Link the object file first: it has no addresses yet");
    }
    return {};
}

Program::Program(const Binary &source, const QByteArray &bytes) : binary(source), data(bytes)
{
    for (const BinaryItem &symbol : binary.symbols) {
        if (symbol.offset < 0 || symbol.detail == QStringLiteral("object") || !isCode(symbol.address))
            continue;
        // У одного адреса бывает пара имён: _exit и __exit_group. Берём то, что без подчёркиваний.
        QString &name = functions[symbol.address];
        const QString candidate = shortName(symbol.name);
        if (name.isEmpty() || (name.startsWith(u'_') && !candidate.startsWith(u'_')))
            name = candidate;
    }
    quint64 next = binary.arch == Binary::X86_32 ? kExternals32 : kExternals64;
    QHash<QString, quint64> known;
    for (auto it = functions.cbegin(); it != functions.cend(); ++it)
        known.insert(it.value(), it.key());
    for (auto it = binary.slotNames.cbegin(); it != binary.slotNames.cend(); ++it) {
        if (binary.dataSlots.contains(it.key()))
            continue;
        const QString name = shortName(it.value());
        // Ячейка может вести и в свою же функцию, тогда выдумывать адрес не надо.
        auto place = known.constFind(name);
        if (place == known.constEnd()) {
            place = known.insert(name, next);
            functions.insert(next, name);
            next += 16;
        }
        externals.insert(it.key(), place.value());
    }
    for (const quint64 slot : binary.dataSlots) {
        variables.insert(next, binary.slotNames.value(slot));
        externals.insert(slot, next);
        next += 16;
    }
    addImportStubs();
    if (binary.entry && isCode(binary.entry) && !functions.contains(binary.entry))
        functions.insert(binary.entry, QStringLiteral("entry"));
    for (auto it = functions.cbegin(); it != functions.cend(); ++it) {
        if (!addresses.contains(it.value()) || isCode(it.key()))
            addresses.insert(it.value(), it.key());
    }
}

// Заглушки вида "jmp [ячейка]": у Linux это .plt, у Windows их раскидывает линкер.
void Program::addImportStubs()
{
    if (binary.arch != Binary::X86_64 && binary.arch != Binary::X86_32)
        return;
    for (const BinaryItem &section : binary.sections) {
        if (!section.isCode() || section.offset < 0)
            continue;
        const qint64 end = qMin<qint64>(section.offset + section.size, data.size());
        for (qint64 at = data.indexOf("\xff\x25", section.offset); at >= 0 && at + 6 <= end; at = data.indexOf("\xff\x25", at + 1)) {
            quint32 value = 0;
            std::memcpy(&value, data.constData() + at + 2, 4);
            quint64 address = section.address + quint64(at - section.offset);
            const quint64 slot = binary.arch == Binary::X86_64 ? address + 6 + quint64(qint64(qint32(value))) : value;
            const auto external = externals.constFind(slot);
            if (external == externals.constEnd())
                continue;
            // Перед прыжком могут стоять bnd (F2) и endbr64, заглушка начинается с них.
            qint64 first = at;
            if (first > section.offset && data[first - 1] == '\xf2')
                --first;
            if (first - 4 >= section.offset && data.mid(first - 4, 4) == QByteArray::fromHex("f30f1efa"))
                first -= 4;
            address -= quint64(at - first);
            if (!functions.contains(address))
                functions.insert(address, functions.value(external.value()));
        }
    }
}

bool Program::isCode(quint64 address) const
{
    const BinaryItem *section = binary.section(binary.toOffset(address));
    return section && section->isCode();
}

quint64 Program::functionStart(quint64 address) const
{
    quint64 best = 0;
    const BinaryItem *section = binary.section(binary.toOffset(address));
    if (!section)
        return address;
    for (const BinaryItem &symbol : binary.symbols) {
        if (symbol.size > 0 && address >= symbol.address && address - symbol.address < quint64(symbol.size) && isCode(symbol.address))
            return symbol.address;
    }
    auto it = functions.upperBound(address);
    if (it != functions.cbegin() && (--it).key() >= section->address)
        best = it.key();

    const QByteArray code = data.mid(section->offset, section->size);
    const std::atomic_bool never{false};
    const Disassembler disassembler(binary.arch);
    for (const quint32 at : disassembler.sweep(code, {}, never)) {
        quint64 target = 0;
        const uchar *bytes = reinterpret_cast<const uchar *>(code.constData()) + at;
        quint32 word = 0;
        if (binary.arch == Binary::Arm64 && at + 4 <= quint64(code.size())) {
            std::memcpy(&word, bytes, 4);
            if ((word >> 26) != 0x25) // bl
                continue;
            target = section->address + at + quint64(qint64(qint32(word << 6) >> 6) * 4);
        } else if (binary.arch != Binary::Arm64 && bytes[0] == 0xe8 && at + 5 <= quint64(code.size())) {
            std::memcpy(&word, bytes + 1, 4);
            target = section->address + at + 5 + quint64(qint64(qint32(word)));
        }
        if (target >= section->address && target <= address && target > best)
            best = target;
    }
    return best ? best : address;
}

quint64 Program::addressOf(const QString &name) const
{
    static const QRegularExpression generated(QStringLiteral("^func_(0x[0-9a-fA-F]+)$"));
    if (const auto match = generated.match(name); match.hasMatch())
        return match.captured(1).toULongLong(nullptr, 16);
    return addresses.value(name);
}

Decompiler *Decompiler::instance()
{
    if (!service)
        service = new Decompiler;
    return service;
}

Decompiler::Decompiler()
{
    // Разбор выражений у Ghidra рекурсивный, на стандартном стеке большая функция может его съесть.
    // Не QThread: на PureC OS он с заданным размером стека не запускается вовсе (в libc нет _POSIX_THREAD_ATTR_STACKSIZE).
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 32 * 1024 * 1024);
    const auto body = [](void *self) -> void * {
        static_cast<Decompiler *>(self)->run();
        return nullptr;
    };
    m_started = pthread_create(&m_thread, &attributes, body, this) == 0;
    pthread_attr_destroy(&attributes);
}

void Decompiler::run()
{
    Worker worker;
    std::unique_lock lock(m_mutex);
    for (;;) {
        m_wake.wait(lock, [this] { return m_quit || !m_jobs.empty(); });
        if (m_quit)
            return;
        const Job job = std::move(m_jobs.front());
        m_jobs.pop_front();
        if (job.program->latest != job.ticket)
            continue;
        m_busy = true;
        lock.unlock();
        const QString code = worker.decompile(job.program, job.address);
        emit finished(job.program.get(), job.ticket, code);
        lock.lock();
        m_busy = false;
    }
}

bool Decompiler::shutdown()
{
    if (!service)
        return true;
    {
        const std::lock_guard lock(service->m_mutex);
        // Прервать Ghidra на середине функции нельзя, она такого не умеет.
        if (service->m_busy)
            return false;
        service->m_quit = true;
    }
    service->m_wake.notify_one();
    if (service->m_started)
        pthread_join(service->m_thread, nullptr);
    delete service;
    service = nullptr;
    return true;
}

void Decompiler::request(const std::shared_ptr<Program> &program, quint64 address, quint64 ticket)
{
    if (!m_started) {
        const QString text = QStringLiteral("// Cannot start the decompiler thread\n");
        QMetaObject::invokeMethod(this, [this, program, ticket, text] { emit finished(program.get(), ticket, text); }, Qt::QueuedConnection);
        return;
    }
    program->latest = ticket;
    {
        const std::lock_guard lock(m_mutex);
        m_jobs.push_back({program, address, ticket});
    }
    m_wake.notify_one();
}
