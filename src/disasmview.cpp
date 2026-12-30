// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Рисование команд, стрелки переходов и ссылки на функции и строки.

#include "platform.h"

#include "disasmview.h"

#include "theme.h"

#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QThread>

#include <algorithm>
#include <limits>

static constexpr int kGutter = 9; // ширина поля со стрелками, в буквах
static constexpr int kLanes = 6;

DisasmView::DisasmView(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
}

DisasmView::~DisasmView()
{
    stop();
}

void DisasmView::stop()
{
    if (!m_thread)
        return;
    *m_cancel = true;
    m_thread->wait();
    delete m_thread;
    m_thread = nullptr;
}

void DisasmView::setBinary(const Binary *binary, const Binary::Read &read)
{
    stop();
    m_binary = binary;
    m_read = read;
    m_disassembler = std::make_unique<Disassembler>(binary->arch);
    invalidate();
}

void DisasmView::invalidate()
{
    stop();
    m_hasSection = false;
    m_rows.clear();
    m_data.clear();
}

bool DisasmView::showAt(qint64 offset)
{
    const BinaryItem *section = m_binary ? m_binary->section(offset) : nullptr;
    if (!section || !section->isCode() || !m_disassembler->isOpen() || offset - section->offset >= kLabel)
        return false;
    m_wanted = quint32(offset - section->offset);
    if (!m_hasSection || m_section.offset != section->offset) {
        stop();
        m_section = *section;
        m_hasSection = true;
        build();
        return true;
    }
    if (m_thread)
        return true;
    select(rowOf(m_wanted), false);
    const qsizetype top = verticalScrollBar()->value();
    if (m_current < top + 2 || m_current >= top + visibleRows() - 2)
        verticalScrollBar()->setValue(int(qMax<qsizetype>(0, m_current - 3)));
    return true;
}

void DisasmView::build()
{
    m_rows.clear();
    m_data = m_read(m_section.offset, qMin<qint64>(m_section.size, kLabel - 1));
    QList<quint32> starts;
    for (const BinaryItem &symbol : m_binary->symbols) {
        const qint64 at = symbol.offset - m_section.offset;
        if (symbol.offset >= 0 && at >= 0 && at < m_data.size())
            starts << quint32(at);
    }
    std::sort(starts.begin(), starts.end());
    starts.erase(std::unique(starts.begin(), starts.end()), starts.end());

    // Метки вставляем в тот же список: тогда прокрутка знает настоящее число строк.
    const auto work = [data = m_data, starts, arch = m_binary->arch](const std::atomic_bool &cancel) {
        const Disassembler disassembler(arch);
        QList<quint32> rows;
        qsizetype next = 0;
        for (const quint32 at : disassembler.sweep(data, starts, cancel)) {
            while (next < starts.size() && starts[next] < at)
                ++next;
            if (next < starts.size() && starts[next] == at)
                rows << (at | kLabel);
            rows << at;
        }
        return rows;
    };
    m_cancel = std::make_shared<std::atomic_bool>(false);
    // Мелочь разбираем сразу, чтобы экран не моргал. Код браузера занимает секунды, ему нужен свой поток.
    if (m_data.size() < 512 * 1024) {
        setRows(work(*m_cancel));
        return;
    }
    updateScroll();
    viewport()->update();
    m_thread = QThread::create([this, work, cancel = m_cancel] {
        const QList<quint32> rows = work(*cancel);
        QMetaObject::invokeMethod(this, [this, rows, cancel] {
            if (*cancel)
                return;
            stop();
            setRows(rows);
        }, Qt::QueuedConnection);
    });
    m_thread->start(QThread::LowPriority);
}

void DisasmView::setRows(const QList<quint32> &rows)
{
    m_rows = rows;
    updateScroll();
    const qsizetype row = rowOf(m_wanted);
    verticalScrollBar()->setValue(int(qMax<qsizetype>(0, row - 3)));
    select(row, false);
}

qsizetype DisasmView::rowOf(quint32 at) const
{
    // Строка с меткой стоит перед своей командой, и сравнение без старшего бита ставит их рядом.
    const auto it = std::upper_bound(m_rows.begin(), m_rows.end(), at, [](quint32 value, quint32 row) { return value < (row & ~kLabel); });
    return qMax<qsizetype>(0, it - m_rows.begin() - 1);
}

qint64 DisasmView::offsetOf(quint64 address) const
{
    if (address >= m_section.address && address - m_section.address < quint64(m_data.size()))
        return m_section.offset + qint64(address - m_section.address);
    return m_binary->toOffset(address);
}

QString DisasmView::textAt(qint64 offset) const
{
    const BinaryItem *section = m_binary->section(offset);
    if (!section || section->isCode())
        return {};
    const QByteArray data = m_read(offset, 200);
    const qsizetype end = data.indexOf('\0');
    const QByteArray text = end < 0 ? data : data.left(end);
    if (text.size() < 2 || (end >= 0 && !text.isValidUtf8()))
        return {};
    for (const char c : text) {
        if (uchar(c) < 0x20 && c != '\n' && c != '\t' && c != '\r' && c != '\x1b')
            return {};
    }
    QString shown = QString::fromUtf8(text).left(60);
    shown.replace(u'\n', QStringLiteral("\\n")).replace(u'\t', QStringLiteral("\\t")).replace(u'\r', QStringLiteral("\\r")).replace(QChar(0x1b), QStringLiteral("\\e"));
    return u'"' + shown + (text.size() > 60 ? QStringLiteral("...\"") : QStringLiteral("\""));
}

QString DisasmView::nameOf(quint64 address) const
{
    if (const auto slot = m_binary->slotNames.constFind(address); slot != m_binary->slotNames.constEnd())
        return *slot;
    const qint64 offset = offsetOf(address);
    if (offset < 0)
        return m_binary->symbolByAddress(address);
    const QString name = m_binary->symbolAt(offset);
    if (!name.isEmpty())
        return name;
    // Безымянный прыжок через таблицу это заглушка PLT. Имя берём у ячейки, в которую она смотрит.
    const BinaryItem *section = m_binary->section(offset);
    if (!section || !section->isCode())
        return {};
    const QByteArray stub = m_read(offset, 32);
    qsizetype at = 0;
    for (int i = 0; i < 2; ++i) {
        const Instruction instruction = m_disassembler->decode(stub, at, address + quint64(at));
        if (instruction.jump && instruction.hasMemory) {
            const auto slot = m_binary->slotNames.constFind(instruction.memory);
            return slot == m_binary->slotNames.constEnd() ? QString() : m_binary->format.startsWith(QStringLiteral("ELF")) ? *slot + QStringLiteral("@plt") : *slot;
        }
        at += instruction.size;
    }
    return {};
}

DisasmView::Line DisasmView::lineAt(quint32 at) const
{
    Line line;
    unsigned slide;
    __asm__ __volatile__("movl %%ss, %0" : "=r"(slide));
    slide -= 0x1B;
    line.instruction = m_disassembler->decode(m_data.mid(at, 16), 0, m_section.address + at + (quint64(slide) << 20));
    Instruction &instruction = line.instruction;
    // Перед началом функции команду обрезали при разборе. Показываем то же, что посчитали там.
    const qsizetype row = rowOf(at);
    if (instruction.valid && row + 1 < m_rows.size() && (m_rows[row + 1] & ~kLabel) < at + quint32(instruction.size)) {
        instruction = {};
        instruction.size = int((m_rows[row + 1] & ~kLabel) - at);
        instruction.mnemonic = QStringLiteral("db");
        instruction.operands = QStringLiteral("0x") + QString::fromLatin1(m_data.mid(at, instruction.size).toHex());
    }
    line.operands = instruction.operands;

    // В объектном файле вместо адресов нули, а настоящее имя лежит в таблице перемещений.
    for (int i = 0; i < instruction.size && !m_binary->relocations.isEmpty(); ++i) {
        const auto it = m_binary->relocations.constFind(m_section.offset + at + i);
        if (it != m_binary->relocations.constEnd()) {
            if (instruction.call || instruction.jump)
                line.operands = *it;
            else
                line.comment = *it;
            if (const BinaryItem *item = m_binary->find(*it))
                line.link = item->offset;
            return line;
        }
    }

    if (instruction.hasTarget) {
        line.link = offsetOf(instruction.target);
        const QString name = nameOf(instruction.target);
        if (!name.isEmpty() && !name.contains(QStringLiteral("+0x"))) {
            line.operands = name;
        } else if (instruction.call) {
            line.comment = name;
        }
        return line;
    }
    if (!instruction.hasMemory && !instruction.hasImmediate)
        return line;
    const quint64 address = instruction.hasMemory ? instruction.memory : instruction.immediate;
    // Мелкое число это почти всегда просто число, а не адрес.
    if (!instruction.hasMemory && (address < 0x1000 || m_binary->toOffset(address) < 0))
        return line;
    // Вызов чужой функции через ячейку: важна она сама, а не ячейка.
    if (const auto slot = m_binary->slotNames.constFind(address); instruction.hasMemory && (instruction.call || instruction.jump) && slot != m_binary->slotNames.constEnd()) {
        line.operands = *slot;
        return line;
    }
    line.link = m_binary->toOffset(address);
    line.comment = nameOf(address);
    if (const QString text = line.link >= 0 ? textAt(line.link) : QString(); !text.isEmpty())
        line.comment = text;
    else if (line.comment.isEmpty() && instruction.hasMemory)
        line.comment = QStringLiteral("0x") + QString::number(address, 16);
    return line;
}

int DisasmView::visibleRows() const
{
    return qMax(1, viewport()->height() / fontMetrics().height());
}

void DisasmView::updateScroll()
{
    verticalScrollBar()->setRange(0, int(std::clamp<qsizetype>(m_rows.size() - visibleRows(), 0, std::numeric_limits<int>::max())));
    verticalScrollBar()->setPageStep(visibleRows());
}

void DisasmView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScroll();
}

void DisasmView::applySettings(const Settings &settings)
{
    QFont changed = font();
    changed.setPointSize(settings.fontSize);
    setFont(changed);
    updateScroll();
    viewport()->update();
}

void DisasmView::paintArrows(QPainter &painter, qsizetype top, qsizetype count, qreal right) const
{
    const Theme &theme = Theme::current();
    const qreal advance = QFontMetricsF(font()).horizontalAdvance(u'0');
    const int height = fontMetrics().height();
    struct Arrow {
        qsizetype from, to;
        bool visible;
    };
    QList<Arrow> arrows;
    for (qsizetype row = top; row < qMin(m_rows.size(), top + count); ++row) {
        if (m_rows[row] & kLabel)
            continue;
        const quint32 at = m_rows[row];
        const Instruction instruction = m_disassembler->decode(m_data.mid(at, 16), 0, m_section.address + at);
        const quint64 target = instruction.target - m_section.address;
        if (!instruction.jump || !instruction.hasTarget || target >= quint64(m_data.size()))
            continue;
        const qsizetype to = rowOf(quint32(target));
        arrows.append({row, qBound(top - 1, to, top + count), to >= top && to < top + count});
    }
    // Короткие ближе к коду, длинные снаружи: так линии почти не пересекаются.
    std::stable_sort(arrows.begin(), arrows.end(), [](const Arrow &a, const Arrow &b) { return qAbs(a.to - a.from) < qAbs(b.to - b.from); });
    QList<QPair<qsizetype, qsizetype>> lanes[kLanes];
    for (const Arrow &arrow : std::as_const(arrows)) {
        const qsizetype low = qMin(arrow.from, arrow.to), high = qMax(arrow.from, arrow.to);
        int lane = 0;
        while (lane + 1 < kLanes && std::any_of(lanes[lane].begin(), lanes[lane].end(), [&](const auto &used) { return low <= used.second && high >= used.first; }))
            ++lane;
        lanes[lane].append({low, high});
        const bool active = arrow.from == m_current || arrow.to == m_current;
        const QColor color = active ? theme.directive : theme.dim;
        const qreal x = right - (lane + 1.5) * advance;
        const qreal fromY = (arrow.from - top + 0.5) * height, toY = (arrow.to - top + 0.5) * height;
        painter.setPen(QPen(color, active ? 2 : 1));
        painter.drawLine(QPointF(right - 2, fromY), QPointF(x, fromY));
        painter.drawLine(QPointF(x, fromY), QPointF(x, toY));
        if (!arrow.visible)
            continue;
        painter.drawLine(QPointF(x, toY), QPointF(right - 3, toY));
        QPainterPath head(QPointF(right, toY));
        head.lineTo(right - 6, toY - 4);
        head.lineTo(right - 6, toY + 4);
        head.closeSubpath();
        painter.fillPath(head, color);
    }
}

void DisasmView::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    const Theme &theme = Theme::current();
    const qreal advance = QFontMetricsF(font()).horizontalAdvance(u'0');
    const int height = fontMetrics().height(), ascent = fontMetrics().ascent();
    if (m_rows.isEmpty()) {
        painter.setPen(theme.dim);
        painter.drawText(viewport()->rect(), Qt::AlignCenter, m_thread ? tr("Disassembling %1...").arg(m_section.name) : tr("No code here"));
        return;
    }
    const qsizetype top = verticalScrollBar()->value(), count = visibleRows() + 1;
    const qreal addressLeft = kGutter * advance;
    const int digits = qMax<int>(8, QString::number(m_section.address + quint64(m_data.size()), 16).size());
    const qreal bytesLeft = addressLeft + (digits + 2) * advance;
    // На x86 команда бывает до 15 байт, но почти все короче восьми. Длинные обрезаем многоточием.
    const int shownBytes = 8;
    const qreal nameLeft = bytesLeft + (shownBytes * 3 + 1) * advance;
    const qreal operandsLeft = nameLeft + 9 * advance;

    for (qsizetype row = top; row < qMin(m_rows.size(), top + count); ++row) {
        const int y = int(row - top) * height;
        const quint32 at = m_rows[row] & ~kLabel;
        const bool selected = row >= qMin(m_current, m_anchor) && row <= qMax(m_current, m_anchor);
        if (selected)
            painter.fillRect(QRectF(addressLeft - advance / 2, y, viewport()->width(), height), row == m_current ? theme.accent : theme.line);
        if (m_rows[row] & kLabel) {
            painter.setPen(theme.raised);
            painter.drawLine(QPointF(addressLeft, y), QPointF(viewport()->width(), y));
            painter.setPen(theme.function);
            painter.drawText(QPointF(addressLeft, y + ascent), m_binary->symbolAt(m_section.offset + at) + u':');
            continue;
        }
        const Line line = lineAt(at);
        const QColor quiet = selected && row == m_current ? theme.text : theme.dim;
        painter.setPen(quiet);
        painter.drawText(QPointF(addressLeft, y + ascent), QStringLiteral("%1").arg(m_section.address + at, digits, 16, QLatin1Char('0')));
        QString bytes = QString::fromLatin1(m_data.mid(at, qMin(line.instruction.size, shownBytes)).toHex(' ').toUpper());
        if (line.instruction.size > shownBytes)
            bytes = bytes.left(shownBytes * 3 - 4) + QStringLiteral("...");
        painter.drawText(QPointF(bytesLeft, y + ascent), bytes);
        painter.setPen(!line.instruction.valid ? theme.dim : line.instruction.ret || line.instruction.jump ? theme.directive
                                                         : line.instruction.call ? theme.function : theme.keyword);
        painter.drawText(QPointF(nameLeft, y + ascent), line.instruction.mnemonic);
        qreal x = qMax(operandsLeft, nameLeft + (line.instruction.mnemonic.size() + 1) * advance);

        if (line.operands != line.instruction.operands) {
            painter.setPen(theme.function);
            painter.drawText(QPointF(x, y + ascent), line.operands);
            x += line.operands.size() * advance;
        } else {
            // Числа, регистры и слова вроде "qword ptr" красим по-разному.
            static const QStringList sizes = {QStringLiteral("ptr"), QStringLiteral("byte"), QStringLiteral("word"), QStringLiteral("dword"),
                                              QStringLiteral("qword"), QStringLiteral("xmmword"), QStringLiteral("ymmword")};
            for (qsizetype i = 0; i < line.operands.size();) {
                qsizetype end = i + 1;
                const bool word = line.operands[i].isLetterOrNumber();
                while (word && end < line.operands.size() && line.operands[end].isLetterOrNumber())
                    ++end;
                const QString token = line.operands.mid(i, end - i);
                painter.setPen(!word ? theme.text : token[0].isDigit() ? theme.number : sizes.contains(token) ? theme.dim : theme.type);
                painter.drawText(QPointF(x, y + ascent), token);
                x += token.size() * advance;
                i = end;
            }
        }
        if (!line.comment.isEmpty()) {
            painter.setPen(line.comment.startsWith(u'"') ? theme.string : row == m_current ? theme.text : theme.comment);
            painter.drawText(QPointF(qMax(x + 2 * advance, operandsLeft + 30 * advance), y + ascent), QStringLiteral("; ") + line.comment);
        }
    }
    paintArrows(painter, top, count, addressLeft - advance);
}

void DisasmView::select(qsizetype row, bool extend)
{
    if (m_rows.isEmpty())
        return;
    m_current = qBound<qsizetype>(0, row, m_rows.size() - 1);
    if (!extend)
        m_anchor = m_current;
    const qsizetype top = verticalScrollBar()->value();
    if (m_current < top)
        verticalScrollBar()->setValue(int(m_current));
    else if (m_current >= top + visibleRows())
        verticalScrollBar()->setValue(int(m_current - visibleRows() + 1));
    viewport()->update();
    const quint32 at = m_rows[m_current] & ~kLabel;
    emit currentChanged(m_section.offset + at, qMax(1, lineAt(at).instruction.size));
}

void DisasmView::follow()
{
    if (m_rows.isEmpty() || (m_rows[m_current] & kLabel))
        return;
    const qint64 link = lineAt(m_rows[m_current]).link;
    if (link >= 0)
        emit followed(link);
}

void DisasmView::copy() const
{
    QStringList lines;
    for (qsizetype row = qMin(m_current, m_anchor); row <= qMax(m_current, m_anchor) && row < m_rows.size(); ++row) {
        const quint32 at = m_rows[row] & ~kLabel;
        if (m_rows[row] & kLabel) {
            lines << m_binary->symbolAt(m_section.offset + at) + u':';
            continue;
        }
        const Line line = lineAt(at);
        QString text = QStringLiteral("    ") + line.instruction.mnemonic + u' ' + line.operands;
        lines << (line.comment.isEmpty() ? text : text + QStringLiteral("  ; ") + line.comment);
    }
    QApplication::clipboard()->setText(lines.join(u'\n'));
}

qsizetype DisasmView::rowAt(QPointF point) const
{
    return verticalScrollBar()->value() + qsizetype(point.y()) / fontMetrics().height();
}

void DisasmView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        select(rowAt(event->position()), event->modifiers() & Qt::ShiftModifier);
}

void DisasmView::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton)
        select(rowAt(event->position()), true);
}

void DisasmView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        follow();
}

void DisasmView::keyPressEvent(QKeyEvent *event)
{
    const bool extend = event->modifiers() & Qt::ShiftModifier;
    switch (event->key()) {
    case Qt::Key_Up: select(m_current - 1, extend); return;
    case Qt::Key_Down: select(m_current + 1, extend); return;
    case Qt::Key_PageUp: select(m_current - visibleRows(), extend); return;
    case Qt::Key_PageDown: select(m_current + visibleRows(), extend); return;
    case Qt::Key_Home: select(0, extend); return;
    case Qt::Key_End: select(m_rows.size() - 1, extend); return;
    case Qt::Key_Return:
    case Qt::Key_Enter: follow(); return;
    default: QAbstractScrollArea::keyPressEvent(event);
    }
}
