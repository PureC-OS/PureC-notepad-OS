// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Кодировка и концы строк. Файл должен вернуться на диск таким же, каким пришёл.

#pragma once

#include "platform.h"

#include <QByteArray>
#include <QString>

struct TextFormat {
    QByteArray encoding = "UTF-8";
    bool bom = false;
    bool crlf = false;

    QString name() const;
};

bool looksBinary(const QByteArray &data);
QString decodeText(const QByteArray &data, TextFormat *format);
// false, если в тексте есть буквы, которых нет в кодировке.
bool encodeText(QString text, const TextFormat &format, QByteArray *out);
