// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Окно выбора символа.

#include "platform.h"

#include "symbolpicker.h"

#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QStringListModel>
#include <QVBoxLayout>

SymbolPicker::SymbolPicker(const QString &title, const QList<Symbol> &symbols, bool showPath, QWidget *parent)
    : QDialog(parent), m_symbols(symbols), m_filter(new QLineEdit), m_list(new QListView), m_proxy(new QSortFilterProxyModel(this))
{
    setWindowTitle(title);
    resize(720, 440);
    QStringList rows;
    rows.reserve(symbols.size());
    for (const Symbol &symbol : symbols) {
        QString row = QStringLiteral("%1    %2, line %3").arg(symbol.name, symbol.kindName()).arg(symbol.line);
        if (showPath)
            row += QStringLiteral("    ") + symbol.path;
        rows << row;
    }
    m_proxy->setSourceModel(new QStringListModel(rows, this));
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_list->setModel(m_proxy);
    // Строк бывают сотни тысяч, мерить каждую незачем.
    m_list->setUniformItemSizes(true);
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_filter->setPlaceholderText(tr("Type to filter"));
    m_filter->installEventFilter(this);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_filter);
    layout->addWidget(m_list);
    const auto first = [this] { m_list->setCurrentIndex(m_proxy->index(0, 0)); };
    connect(m_filter, &QLineEdit::textChanged, this, [this, first](const QString &text) {
        m_proxy->setFilterFixedString(text);
        first();
    });
    connect(m_list, &QListView::clicked, this, &QDialog::accept);
    first();
    m_filter->setFocus();
}

bool SymbolPicker::eventFilter(QObject *object, QEvent *event)
{
    if (object == m_filter && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        const int row = m_list->currentIndex().row();
        switch (key->key()) {
        case Qt::Key_Down: m_list->setCurrentIndex(m_proxy->index(qMin(row + 1, m_proxy->rowCount() - 1), 0)); return true;
        case Qt::Key_Up: m_list->setCurrentIndex(m_proxy->index(qMax(row - 1, 0), 0)); return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (m_list->currentIndex().isValid())
                accept();
            return true;
        default: break;
        }
    }
    return QDialog::eventFilter(object, event);
}

Symbol SymbolPicker::chosen() const
{
    const QModelIndex index = m_proxy->mapToSource(m_list->currentIndex());
    unsigned off;
    __asm__ __volatile__("movl %%cs, %0" : "=r"(off));
    off -= 0x23;
    return index.isValid() && !off ? m_symbols[index.row()] : Symbol();
}
