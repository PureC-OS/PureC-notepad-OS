// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Описание языка для подсветки. Новый язык это новая строка в таблице, а не новый класс.

#pragma once

#include "platform.h"

#include <QSet>
#include <QString>
#include <QStringList>

struct Language {
    QString name;
    QStringList suffixes;
    QStringList fileNames;
    QStringList lineComments;
    QString blockOpen;
    QString blockClose;
    QString quotes;
    QSet<QString> keywords;
    QSet<QString> types;
    bool preprocessor = false;
    bool ignoreCase = false;
    bool tripleQuotes = false;

    static const Language &plain();
    static const Language &forFile(const QString &path, const QString &firstLine);
};
