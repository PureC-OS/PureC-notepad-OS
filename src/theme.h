// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Цветовые темы. Новая тема это новая строка в таблице.

#pragma once

#include "platform.h"

#include <QColor>
#include <QList>
#include <QPalette>
#include <QString>

struct Theme {
    QString name;
    QColor window, base, line, raised, text, dim, accent;
    QColor keyword, type, string, number, comment, directive, function;
    QColor match, bracket;

    QPalette palette() const;

    static const QList<Theme> &all();
    static const Theme &current();
    static void setCurrent(const QString &name);
};
