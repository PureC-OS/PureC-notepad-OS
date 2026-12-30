// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Поиск функций, типов и меток в исходниках. Это не компилятор: хватает, чтобы прыгать.

#pragma once

#include "platform.h"

#include "language.h"

#include <QList>
#include <QString>

struct Symbol {
    enum Kind : quint8 { Function, Type, Constant, Variable, Label, Declaration, Field };

    QString name;
    QString path;
    int line = 0; // с единицы, как в редакторе
    Kind kind = Function;

    QString kindName() const;
};

QList<Symbol> scanSymbols(const QString &text, const Language &language, const QString &path);
