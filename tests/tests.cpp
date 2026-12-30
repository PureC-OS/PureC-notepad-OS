// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Тесты блокнота. Идут только на PureC OS: на чужом ядре сам блокнот врёт, и проверять там нечего.
// Код возврата 0, если всё прошло. Последняя строка "N/N passed", её ищет CI.

#include "platform.h"

#include "binary.h"
#include "decompiler.h"
#include "disassembler.h"
#include "editor.h"
#include "hexview.h"
#include "language.h"
#include "projectindex.h"
#include "purecfile.h"
#include "search.h"
#include "symbols.h"
#include "textformat.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>
#include <sys/stat.h>

static int total = 0, passed = 0;

#define CHECK(condition) check(bool(condition), #condition, __LINE__)

static void check(bool ok, const char *what, int line)
{
    ++total;
    passed += ok;
    if (!ok)
        std::printf("FAIL line %d: %s\n", line, what);
}

static QString folder;

static QString write(const QString &name, const QByteArray &data)
{
    const QString path = folder + u'/' + name;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
        std::printf("cannot write %s\n", qPrintable(path));
    return path;
}

static QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

static unsigned mode(const QString &path)
{
    struct stat info{};
    return ::stat(QFile::encodeName(path).constData(), &info) ? 0 : info.st_mode & 0777;
}

static void encodings()
{
    // Что прочитали, то и должны записать, байт в байт.
    const QByteArray samples[] = {"plain\ntext\n", "one\r\ntwo\r\n", "\xEF\xBB\xBFwith bom\n", QByteArray("\xFF\xFE" "a\0\n\0", 6),
                                  "\xCF\xF0\xE8\xE2\xE5\xF2\n", "Привет\n", ""};
    for (const QByteArray &sample : samples) {
        TextFormat format;
        const QString text = decodeText(sample, &format);
        QByteArray back;
        QString lines = text;
        lines.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        CHECK(encodeText(format.crlf ? lines : text, format, &back));
        CHECK(back == sample);
    }
    TextFormat format;
    CHECK(decodeText("\xCF\xF0\xE8\xE2\xE5\xF2", &format) == QStringLiteral("Привет"));
    CHECK(format.encoding == "windows-1251");
    QByteArray out;
    CHECK(!encodeText(QStringLiteral("漢"), format, &out));
    CHECK(looksBinary(QByteArray("\x7f" "ELF\0", 5)));
    CHECK(!looksBinary("text"));
}

static void searching()
{
    SearchQuery query{QStringLiteral("a.c")};
    CHECK(query.expression().match(QStringLiteral("xA.Cx")).hasMatch());
    CHECK(!query.expression().match(QStringLiteral("abc")).hasMatch());
    query.regex = true;
    CHECK(query.expression().match(QStringLiteral("abc")).hasMatch());
    query = {QStringLiteral("int"), true, true};
    CHECK(!query.expression().match(QStringLiteral("print")).hasMatch());
    CHECK(SearchQuery{QStringLiteral("48 83 E4")}.bytes() == "\x48\x83\xE4");
    CHECK(SearchQuery{QStringLiteral("0x4883E4")}.bytes() == "\x48\x83\xE4");
    CHECK(SearchQuery{QStringLiteral("\"72\"")}.bytes() == "72");
    const auto match = QRegularExpression(QStringLiteral("(\\w+)=(\\w+)")).match(QStringLiteral("key=value"));
    CHECK(expandReplacement(QStringLiteral("\\2\\t\\1\\\\"), match) == QStringLiteral("value\tkey\\"));
}

static void languages()
{
    const QString none;
    CHECK(Language::forFile(QStringLiteral("/a/b.cpp"), none).name == QStringLiteral("C/C++"));
    CHECK(Language::forFile(QStringLiteral("/a/run"), QStringLiteral("#!/bin/sh")).name == QStringLiteral("Shell"));
    CHECK(Language::forFile(QStringLiteral("/a/run"), none).name == Language::plain().name);
    const QString path = QStringLiteral("/a/b.cpp");
    const QList<Symbol> symbols = scanSymbols(QStringLiteral("struct Point {\n    int x;\n};\n\nint area(int a)\n{\n    return a;\n}\n"),
                                              Language::forFile(path, none), path);
    const auto line = [&](const char *name) {
        for (const Symbol &symbol : symbols) {
            if (symbol.name == QLatin1String(name))
                return symbol.line;
        }
        return 0;
    };
    CHECK(line("Point") == 1);
    CHECK(line("x") == 2);
    CHECK(line("area") == 5);
}

static void files()
{
    const QString path = write(QStringLiteral("raw.bin"), QByteArray(100000, 'x') + "end");
    PurecFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    CHECK(file.size() == 100003);
    CHECK(file.readAll().endsWith("xend"));
    CHECK(file.seek(100000) && file.read(10) == "end");
    PurecFile missing(folder + QStringLiteral("/missing"));
    CHECK(!missing.open(QIODevice::ReadOnly) && missing.failed());
    PurecFile directory(folder);
    CHECK(!directory.open(QIODevice::ReadOnly));
}

static void documents()
{
    const QString path = write(QStringLiteral("text.txt"), "one\r\ntwo\r\n");
    ::chmod(QFile::encodeName(path).constData(), 0640);
    TextDocument text;
    QString error;
    CHECK(text.load(path, &error));
    CHECK(!text.isModified());
    CHECK(text.save(path, &error));
    CHECK(contents(path) == "one\r\ntwo\r\n");
    CHECK(mode(path) == 0640);
    CHECK(!text.load(folder + QStringLiteral("/missing"), &error) && !error.isEmpty());

    // Правка одного байта не трогает остальные.
    QByteArray bytes;
    for (int i = 0; i < 5000; ++i)
        bytes += char(i);
    const QString raw = write(QStringLiteral("hex.bin"), bytes);
    HexView view;
    CHECK(view.open(raw, &error));
    CHECK(view.read(256, 4) == QByteArray("\0\1\2\3", 4));
    CHECK(view.read(4999, 100).size() == 1);
    CHECK(view.find("\x10\x11\x12", true) && view.cursor() == 0x10);
    CHECK(view.save(raw, &error) && contents(raw) == bytes);
    const QString copy = folder + QStringLiteral("/copy.bin");
    CHECK(view.save(copy, &error) && contents(copy) == bytes);
}

// PE, у которого тысячи имён ведут в место без нуля. Раньше такой файл вешал разбор.
static QByteArray hostileExe()
{
    QByteArray data(2 << 20, 'A');
    const auto put = [&](qsizetype at, quint64 value, int size) {
        for (int i = 0; i < size; ++i)
            data[at + i] = char(value >> (i * 8));
    };
    data.replace(0, 64, QByteArray(64, '\0')).replace(0, 2, "MZ");
    put(60, 64, 4);
    data.replace(64, 264, QByteArray(264, '\0')).replace(64, 2, "PE");
    put(68, 0x8664, 2), put(84, 240, 2), put(86, 2, 2);
    put(88, 0x20b, 2), put(88 + 24, 0x400000, 8), put(88 + 60, data.size(), 4), put(88 + 108, 16, 4);
    put(88 + 112, 0x1000, 4), put(88 + 116, 40, 4);
    constexpr int count = 3000;
    data.replace(0x1000, 40, QByteArray(40, '\0'));
    put(0x1014, count, 4), put(0x1018, count, 4), put(0x101c, 0x2000, 4), put(0x1020, 0x8000, 4), put(0x1024, 0xe000, 4);
    for (int i = 0; i < count; ++i)
        put(0x2000 + i * 4, 1, 4), put(0x8000 + i * 4, 0x20000, 4), put(0xe000 + i * 2, 0, 2);
    return data;
}

static Binary parse(const QByteArray &data)
{
    return Binary::parse([&](qint64 offset, qint64 length) { return offset < 0 ? QByteArray() : data.mid(offset, length); }, data.size());
}

static void binaries(const QString &self)
{
    const QByteArray data = contents(self);
    const Binary binary = parse(data);
    CHECK(binary.isValid() && binary.arch == Binary::X86_64);
    CHECK(binary.toOffset(binary.entry) > 0);
    CHECK(!binary.sections.isEmpty());

    QElapsedTimer timer;
    timer.start();
    CHECK(parse(hostileExe()).symbols.size() == 3000);
    CHECK(timer.elapsed() < 20000);
    // Обрубки и мусор не должны ронять разбор.
    for (int size : {0, 3, 4, 63, 64, 65, 200, 4000})
        parse(data.left(size)), parse(hostileExe().left(size));
    for (int i = 0; i < 300; ++i) {
        QByteArray broken = data.left(4096);
        for (int k = 0; k < 8; ++k)
            broken[(i * 131 + k * 977) % 4092 + 4] = char(i * 37 + k * 11);
        parse(broken);
    }
    CHECK(!parse("just text").isValid());

    const Disassembler x64(Binary::X86_64);
    CHECK(x64.isOpen());
    const Instruction push = x64.decode("\x55", 0, 0x1000);
    CHECK(push.valid && push.size == 1 && push.mnemonic == QStringLiteral("push"));
    const Instruction call = x64.decode(QByteArray("\xE8\x05\0\0\0", 5), 0, 0x1000);
    CHECK(call.call && call.hasTarget && call.target == 0x100a);
    const Instruction bad = x64.decode("\x06", 0, 0);
    CHECK(!bad.valid && bad.size == 1);
}

static void pseudoCode(const QString &self)
{
    const QByteArray data = contents(self);
    const auto program = std::make_shared<Program>(parse(data), data);
    program->latest = 1;
    QString code;
    QObject::connect(Decompiler::instance(), &Decompiler::finished, qApp, [&](const Program *, quint64, const QString &text) { code = text; });
    Decompiler::instance()->request(program, program->functionStart(program->binary.entry), 1);
    QElapsedTimer timer;
    timer.start();
    while (code.isEmpty() && timer.elapsed() < 60000)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 100);
    CHECK(code.contains(u'{') && code.contains(u'}'));
}

static void projects()
{
    QDir().mkpath(folder + QStringLiteral("/project/src"));
    QDir().mkpath(folder + QStringLiteral("/project/build"));
    write(QStringLiteral("project/src/a.c"), "int answer(void)\n{\n    return 42;\n}\n");
    write(QStringLiteral("project/build/b.c"), "int generated(void)\n{\n    return 0;\n}\n");
    ProjectIndex index;
    index.setRoot(folder + QStringLiteral("/project"));
    index.start();
    QElapsedTimer timer;
    timer.start();
    while (!index.isReady() && timer.elapsed() < 20000)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 100);
    CHECK(index.isReady());
    CHECK(index.find(QStringLiteral("answer")).size() == 1);
    CHECK(index.find(QStringLiteral("generated")).isEmpty());
    CHECK(index.filesEndingWith(QStringLiteral("src/a.c")).size() == 1);
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("notepad-tests"));
    QTemporaryDir temporary;
    folder = temporary.path();
    const QString self = QFileInfo(QString::fromLocal8Bit(argv[0])).absoluteFilePath();

    CHECK(runsOnPurec());
    const struct { const char *name; std::function<void()> run; } groups[] = {
        {"encodings", encodings}, {"searching", searching}, {"languages", languages}, {"files", files}, {"documents", documents},
        {"binaries", [&] { binaries(self); }}, {"pseudo-c", [&] { pseudoCode(self); }}, {"projects", projects}};
    for (const auto &group : groups) {
        const int before = total - passed;
        group.run();
        std::printf("%s %s\n", total - passed == before ? "ok  " : "FAIL", group.name);
        std::fflush(stdout);
    }
    Decompiler::shutdown();
    std::printf("%d/%d passed\n", passed, total);
    std::fflush(stdout);
    // Без деструкторов: поток декомпилятора может ещё дышать.
    std::_Exit(passed == total ? 0 : 1);
}
