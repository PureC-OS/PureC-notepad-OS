// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Экран с ассемблерным кодом: одна секция целиком, как она лежит в файле.

#pragma once

#include "platform.h"

#include "disassembler.h"
#include "settings.h"

#include <QAbstractScrollArea>

#include <memory>

class QThread;

class DisasmView : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit DisasmView(QWidget *parent = nullptr);
    ~DisasmView() override;

    void setBinary(const Binary *binary, const Binary::Read &read);
    // Байты поменяли, разобранное устарело.
    void invalidate();
    // false, если по этому смещению не код или процессор нам незнаком.
    bool showAt(qint64 offset);
    void copy() const;
    void applySettings(const Settings &settings);

signals:
    void currentChanged(qint64 offset, qint64 size);
    // Перейти по ссылке: туда, где может оказаться и код, и данные.
    void followed(qint64 offset);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    // Старший бит: строка с именем функции, а не команда.
    static constexpr quint32 kLabel = 0x80000000u;

    struct Line {
        Instruction instruction;
        QString operands;
        QString comment;
        qint64 link = -1;
    };

    void build();
    void stop();
    void setRows(const QList<quint32> &rows);
    void select(qsizetype row, bool extend);
    void follow();
    void updateScroll();
    int visibleRows() const;
    qsizetype rowOf(quint32 at) const;
    qsizetype rowAt(QPointF point) const;
    Line lineAt(quint32 at) const;
    QString nameOf(quint64 address) const;
    QString textAt(qint64 offset) const;
    // Адрес в файл. У .o адресов нет, там всё считается от начала секции.
    qint64 offsetOf(quint64 address) const;
    void paintArrows(QPainter &painter, qsizetype top, qsizetype count, qreal right) const;

    const Binary *m_binary = nullptr;
    Binary::Read m_read;
    std::unique_ptr<Disassembler> m_disassembler;
    BinaryItem m_section;
    bool m_hasSection = false;
    QByteArray m_data;
    QList<quint32> m_rows;
    qsizetype m_current = 0;
    qsizetype m_anchor = 0;
    // Куда встать, когда большая секция дочитается.
    quint32 m_wanted = 0;
    QThread *m_thread = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancel;
};
