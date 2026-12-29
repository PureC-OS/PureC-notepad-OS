// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Запуск, тема и разбор командной строки.

#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFontDatabase>
#include <QStyleFactory>

static QPalette darkPalette()
{
    QPalette palette;
    const QColor base(0x1e, 0x1e, 0x2e), window(0x18, 0x18, 0x25), raised(0x31, 0x32, 0x44);
    const QColor text(0xcd, 0xd6, 0xf4), dim(0x6c, 0x70, 0x86), accent(0x45, 0x59, 0x8a);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, QColor(0x2a, 0x2b, 0x3c));
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::Button, raised);
    palette.setColor(QPalette::ToolTipBase, raised);
    palette.setColor(QPalette::Highlight, accent);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText, QPalette::ToolTipText, QPalette::HighlightedText})
        palette.setColor(role, text);
    palette.setColor(QPalette::PlaceholderText, dim);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, dim);
    return palette;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("PureC-OS"));
    QApplication::setApplicationName(QStringLiteral("notepad"));
    QApplication::setApplicationVersion(QStringLiteral(NOTEPAD_VERSION));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setPalette(darkPalette());

    // Шрифт носим с собой: в системе моноширинного может не быть, и тогда hex расползается в кашу.
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/DejaVuSansMono.ttf"));
    QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/DejaVuSansMono-Bold.ttf"));
    QFont mono(QStringLiteral("DejaVu Sans Mono"));
    mono.setStyleHint(QFont::Monospace);
    mono.setFixedPitch(true);
    mono.setPointSize(11);
    QApplication::setFont(mono, "CodeEditor");
    QApplication::setFont(mono, "HexView");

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
    return QApplication::exec();
}
