// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Список символов с фильтром: и "перейти к имени", и выбор из нескольких мест.

#pragma once

#include "platform.h"

#include "symbols.h"

#include <QDialog>

class QLineEdit;
class QListView;
class QSortFilterProxyModel;

class SymbolPicker : public QDialog {
    Q_OBJECT
public:
    SymbolPicker(const QString &title, const QList<Symbol> &symbols, bool showPath, QWidget *parent);

    Symbol chosen() const;

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QList<Symbol> m_symbols;
    QLineEdit *m_filter;
    QListView *m_list;
    QSortFilterProxyModel *m_proxy;
};
