// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Что искать. Один запрос на всех: текст и hex понимают его каждый по-своему.

#pragma once

#include "platform.h"

#include <QByteArray>
#include <QRegularExpression>
#include <QString>

struct SearchQuery {
    QString text;
    bool caseSensitive = false;
    bool wholeWord = false;
    bool regex = false;

    QRegularExpression expression() const;
    // "48 83 E4" и "0x4883E4" это байты, всё остальное текст в UTF-8.
    // Кавычки говорят "это точно текст": иначе "72" никак не найти буквами.
    QByteArray bytes() const;
};

// Разворачивает \n, \t, \\ и группы \0..\9 в строке замены.
QString expandReplacement(const QString &pattern, const QRegularExpressionMatch &match);
