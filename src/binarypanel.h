// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Панель рядом с байтами: общее, секции, символы, строки. Клик ведёт на место.

#pragma once

#include "platform.h"

#include "binary.h"

#include <QAbstractTableModel>
#include <QWidget>

class QLabel;
class QLineEdit;
class QTabWidget;
class QTableView;

class BinaryModel : public QAbstractTableModel {
    Q_OBJECT
public:
    using QAbstractTableModel::QAbstractTableModel;

    void setItems(const QList<BinaryItem> &items);
    const BinaryItem &item(int row) const { return m_items[row]; }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : 4; }
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<BinaryItem> m_items;
};

class BinaryPanel : public QWidget {
    Q_OBJECT
public:
    explicit BinaryPanel(QWidget *parent = nullptr);

    void setBinary(const Binary &binary, const Binary::Read &read);

signals:
    void activated(qint64 offset, qint64 size);

private:
    struct Page {
        BinaryModel *model;
        QTableView *view;
        QLineEdit *filter;
    };
    Page addPage(const QString &title);
    void loadStrings();

    QTabWidget *m_tabs;
    QLabel *m_info;
    Page m_sections, m_symbols, m_strings;
    Binary m_binary;
    Binary::Read m_read;
    bool m_stringsLoaded = false;
};
