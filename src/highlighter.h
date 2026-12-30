// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Подсветка синтаксиса.

#pragma once

#include "platform.h"

#include "language.h"

#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class Highlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit Highlighter(QTextDocument *document);

    void setLanguage(const Language &language);
    void applyTheme();
    const Language &language() const { return m_language; }

protected:
    void highlightBlock(const QString &text) override;

private:
    Language m_language = Language::plain();
    QTextCharFormat m_keyword, m_type, m_string, m_number, m_comment, m_directive, m_function;
};
