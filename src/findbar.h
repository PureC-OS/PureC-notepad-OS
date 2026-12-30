// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Полоска поиска и замены под вкладками.

#pragma once

#include "platform.h"

#include "search.h"

#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;

class FindBar : public QWidget {
    Q_OBJECT
public:
    explicit FindBar(QWidget *parent = nullptr);

    SearchQuery query() const;
    void open(const QString &text, bool canReplace);
    void showMessage(const QString &text);

signals:
    void queryChanged();
    void findRequested(bool forward);
    void replaceRequested(const QString &replacement);
    void replaceAllRequested(const QString &replacement);
    void closed();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    QLineEdit *m_text, *m_replacement;
    QCheckBox *m_case, *m_word, *m_regex;
    QWidget *m_replaceRow;
    QLabel *m_message;
};
