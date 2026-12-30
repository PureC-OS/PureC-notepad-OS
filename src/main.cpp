// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Запуск, шрифт и разбор командной строки.

#include "platform.h"

#include "decompiler.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFontDatabase>
#include <QSettings>
#include <QStyleFactory>

#include <cstdint>
#include <cstdlib>

// Есть только в libpurec. Макросы можно подделать, а без нашей libc программа не слинкуется.
extern "C" std::int32_t pc_getpid(void);

int main(int argc, char **argv)
{
    if (pc_getpid() <= 0)
        return EXIT_FAILURE;

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("PureC-OS"));
    QApplication::setApplicationName(QStringLiteral("notepad"));
    QApplication::setApplicationVersion(QStringLiteral(NOTEPAD_VERSION));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    // Шрифт носим с собой: в системе моноширинного может не быть, и тогда hex расползается в кашу.
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/DejaVuSansMono.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/DejaVuSansMono-Bold.ttf"));
    QFont mono(QStringLiteral("DejaVu Sans Mono"));
    mono.setStyleHint(QFont::Monospace);
    mono.setFixedPitch(true);
    QApplication::setFont(mono, "CodeEditor");
    QApplication::setFont(mono, "HexView");
    QApplication::setFont(mono, "DisasmView");

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Text and hex editor for PureC OS"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Files to open"), QStringLiteral("[files...]"));
    parser.process(app);

    MainWindow window;
    window.show();
    const QStringList files = parser.positionalArguments();
    if (files.isEmpty())
        window.restoreSession();
    for (const QString &file : files)
        window.openPath(file);
    if (window.documentCount() == 0)
        window.newFile();
    const int code = QApplication::exec();
    // Декомпилятор увяз в огромной функции. Ждать его незачем, а обычный выход упал бы: поток ещё работает.
    if (!Decompiler::shutdown()) {
        QSettings().sync();
        std::_Exit(code);
    }
    return code;
}
