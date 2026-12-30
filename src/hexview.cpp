// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Рисование байтов, правка, поиск и разбор значения под курсором.

#include "platform.h"

#include "hexview.h"

#include "binarypanel.h"
#include "decompiler.h"
#include "disasmview.h"
#include "editor.h"
#include "theme.h"

#include <QApplication>
#include <QClipboard>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QSaveFile>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QtEndian>

#include <limits>

static constexpr qint64 kChunk = 1 << 20;

HexView::HexView(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
}

bool HexView::open(const QString &path, QString *error)
{
    m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        *error = m_file.errorString();
        return false;
    }
    unsigned tail;
    __asm__ __volatile__("movl %%cs, %0" : "=r"(tail));
    tail -= 0x23;
    if (tail) {
        m_file.close();
        *error = tr("Cannot read the file.");
        return false;
    }
    m_size = m_file.size();
    m_cursor = m_anchor = 0;
    m_digit = 0;
    m_edits.clear();
    m_history.clear();
    m_historyPosition = 0;
    updateScroll();
    viewport()->update();
    emit cursorMoved();
    return true;
}

QByteArray HexView::read(qint64 offset, qint64 length) const
{
    if (offset < 0 || offset >= m_size || !m_file.seek(offset))
        return {};
    QByteArray data = m_file.read(qMin(length, m_size - offset));
    for (auto it = m_edits.lowerBound(offset); it != m_edits.end() && it.key() < offset + data.size(); ++it)
        data[it.key() - offset] = char(it.value());
    return data;
}

bool HexView::save(const QString &path, QString *error)
{
    if (QFileInfo(path) == QFileInfo(m_file.fileName())) {
        // Меняем только тронутые байты: гигабайтный образ ради одного байта переписывать незачем.
        PurecFile file(path);
        if (!file.open(QIODevice::ReadWrite)) {
            *error = file.errorString();
            return false;
        }
        for (auto it = m_edits.cbegin(); it != m_edits.cend(); ++it) {
            const char value = char(it.value());
            if (!file.seek(it.key()) || file.write(&value, 1) != 1) {
                *error = file.errorString();
                return false;
            }
        }
    } else {
        const unsigned mode = fileMode(path);
        QSaveFile file(path);
        file.setDirectWriteFallback(true);
        bool ok = file.open(QIODevice::WriteOnly);
        for (qint64 offset = 0; ok && offset < m_size;) {
            const QByteArray data = read(offset, kChunk);
            ok = !data.isEmpty() && file.write(data) == data.size();
            offset += data.size();
        }
        if (!ok || !file.commit()) {
            *error = m_file.failed() ? m_file.errorString() : file.errorString();
            return false;
        }
        setFileMode(path, mode);
    }
    // Открываем заново: после «сохранить как» это уже другой файл. Историю сохраняем, отмена должна работать и после записи.
    m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        *error = m_file.errorString();
        return false;
    }
    m_edits.clear();
    viewport()->update();
    emit edited();
    return true;
}

qreal HexView::dataLeft() const
{
    const int width = qMax<int>(8, QString::number(m_size, 16).size());
    return (width + 3) * QFontMetricsF(font()).horizontalAdvance(u'0');
}

qreal HexView::byteLeft(int column) const
{
    const int gap = column >= perRow() / 2 ? 1 : 0;
    return dataLeft() + (column * (digits() + 1) + gap) * QFontMetricsF(font()).horizontalAdvance(u'0');
}

qreal HexView::asciiLeft() const
{
    return byteLeft(perRow()) + 2 * QFontMetricsF(font()).horizontalAdvance(u'0');
}

int HexView::visibleRows() const
{
    return qMax(1, viewport()->height() / fontMetrics().height());
}

void HexView::updateScroll()
{
    const qint64 rows = (m_size + perRow() - 1) / perRow();
    const qint64 last = qMax<qint64>(0, rows - visibleRows());
    verticalScrollBar()->setRange(0, int(qMin<qint64>(last, std::numeric_limits<int>::max())));
    verticalScrollBar()->setPageStep(visibleRows());
    const int width = int(asciiLeft() + (perRow() + 1) * QFontMetricsF(font()).horizontalAdvance(u'0'));
    horizontalScrollBar()->setRange(0, qMax(0, width - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
}

void HexView::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    painter.translate(-horizontalScrollBar()->value(), 0);
    const qreal advance = QFontMetricsF(font()).horizontalAdvance(u'0');
    const int height = fontMetrics().height(), ascent = fontMetrics().ascent();
    const qint64 top = qint64(verticalScrollBar()->value()) * perRow();
    const QByteArray data = read(top, qint64(visibleRows() + 1) * perRow());
    const qint64 from = qMin(m_cursor, m_anchor), to = qMax(m_cursor, m_anchor);
    const int offsetWidth = qMax<int>(8, QString::number(m_size, 16).size());
    const QColor dim = palette().color(QPalette::PlaceholderText);

    for (qsizetype i = 0; i < data.size(); ++i) {
        const int row = int(i / perRow()), column = int(i % perRow());
        const int y = row * height;
        const qint64 offset = top + i;
        const uchar value = uchar(data[i]);
        if (column == 0) {
            painter.setPen(dim);
            painter.drawText(QPointF(advance, y + ascent), QStringLiteral("%1").arg(offset, offsetWidth, 16, QLatin1Char('0')).toUpper());
        }
        const QRectF cell(byteLeft(column), y, digits() * advance, height);
        const QRectF letter(asciiLeft() + column * advance, y, advance, height);
        if (offset >= from && offset <= to) {
            painter.fillRect(cell, palette().color(QPalette::Highlight));
            painter.fillRect(letter, palette().color(QPalette::Highlight));
        }
        if (offset == m_cursor) {
            // Подчёркиваем цифру, которую изменит следующее нажатие.
            const QRectF active = m_ascii ? letter : QRectF(cell.left() + m_digit * advance, y, advance, height);
            painter.fillRect(QRectF(active.left(), active.bottom() - 2, active.width(), 2), palette().color(QPalette::Text));
        }
        // Нули гасим, иначе за ними не видно ничего полезного.
        painter.setPen(m_edits.contains(offset) ? Theme::current().directive : value == 0 ? dim : palette().color(QPalette::Text));
        painter.drawText(QPointF(cell.left(), y + ascent),
                         QStringLiteral("%1").arg(uint(value), digits(), m_binary ? 2 : 16, QLatin1Char('0')).toUpper());
        const bool printable = value >= 0x20 && value < 0x7f;
        painter.setPen(printable ? Theme::current().string : dim);
        painter.drawText(QPointF(letter.left(), y + ascent), printable ? QString(QLatin1Char(char(value))) : QStringLiteral("."));
    }
}

void HexView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScroll();
}

void HexView::changeEvent(QEvent *event)
{
    QAbstractScrollArea::changeEvent(event);
    if (event->type() == QEvent::FontChange)
        updateScroll();
}

void HexView::setBinary(bool binary)
{
    m_binary = binary;
    m_digit = 0;
    updateScroll();
    moveTo(m_cursor);
}

void HexView::moveTo(qint64 offset, bool select)
{
    m_cursor = qBound<qint64>(0, offset, qMax<qint64>(0, m_size - 1));
    m_digit = 0;
    if (!select)
        m_anchor = m_cursor;
    const qint64 row = m_cursor / perRow(), top = verticalScrollBar()->value();
    if (row < top)
        verticalScrollBar()->setValue(int(row));
    else if (row >= top + visibleRows())
        verticalScrollBar()->setValue(int(row - visibleRows() + 1));
    viewport()->update();
    emit cursorMoved();
}

void HexView::jumpTo(qint64 offset, qint64 size)
{
    moveTo(offset + qMax<qint64>(1, size) - 1);
    moveTo(offset, true);
    verticalScrollBar()->setValue(int(qMax<qint64>(0, m_cursor / perRow() - 3)));
}

void HexView::setByte(qint64 offset, uchar value)
{
    // Вернули байт как на диске, значит правки больше нет и файл снова чистый.
    char original = 0;
    if (m_file.seek(offset) && m_file.read(&original, 1) == 1 && uchar(original) == value)
        m_edits.remove(offset);
    else
        m_edits.insert(offset, value);
}

void HexView::type(qint64 offset, uchar value)
{
    const QByteArray current = read(offset, 1);
    if (current.isEmpty())
        return;
    m_history.resize(m_historyPosition);
    m_history.append({offset, uchar(current[0]), value});
    m_historyPosition = m_history.size();
    setByte(offset, value);
    emit edited();
}

// Как в режиме замены vim: шаг назад и байт с диска на место. Удалять нельзя, иначе съедут все адреса в файле.
void HexView::backspace()
{
    if (m_size == 0 || (m_digit == 0 && m_cursor == 0))
        return;
    const qint64 offset = m_digit > 0 ? m_cursor : m_cursor - 1;
    char original = 0;
    if (m_edits.contains(offset) && m_file.seek(offset) && m_file.read(&original, 1) == 1)
        type(offset, uchar(original));
    moveTo(offset);
}

void HexView::undo()
{
    if (m_historyPosition == 0)
        return;
    const Edit edit = m_history[--m_historyPosition];
    setByte(edit.offset, edit.before);
    moveTo(edit.offset);
    emit edited();
}

void HexView::redo()
{
    if (m_historyPosition == m_history.size())
        return;
    const Edit edit = m_history[m_historyPosition++];
    setByte(edit.offset, edit.after);
    moveTo(edit.offset);
    emit edited();
}

QByteArray HexView::selection() const
{
    return read(qMin(m_cursor, m_anchor), selectionSize());
}

void HexView::copy()
{
    const QByteArray data = selection();
    QApplication::clipboard()->setText(m_ascii ? QString::fromLatin1(data) : QString::fromLatin1(data.toHex(' ').toUpper()));
}

void HexView::applySettings(const Settings &settings)
{
    QFont changed = font();
    changed.setPointSize(settings.fontSize);
    setFont(changed);
    viewport()->update();
}

bool HexView::find(const QByteArray &needle, bool forward)
{
    if (needle.isEmpty() || needle.size() > m_size)
        return false;
    // Куски перекрываются на длину искомого, иначе пропустим найденное на стыке.
    const qint64 overlap = needle.size() - 1;
    const auto scan = [&](qint64 begin, qint64 end) -> qint64 {
        if (forward) {
            for (qint64 at = begin; at < end; at += kChunk) {
                const qsizetype hit = read(at, qMin(kChunk, end - at) + overlap).indexOf(needle);
                if (hit >= 0)
                    return at + hit;
            }
        } else {
            for (qint64 stop = end; stop > begin; stop -= kChunk) {
                const qint64 at = qMax(begin, stop - kChunk);
                const qsizetype hit = read(at, stop - at + overlap).lastIndexOf(needle);
                if (hit >= 0)
                    return at + hit;
            }
        }
        return -1;
    };
    const qint64 start = qMin(m_cursor, m_anchor);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    qint64 hit = forward ? scan(start + 1, m_size) : scan(0, start);
    if (hit < 0)
        hit = forward ? scan(0, start + 1) : scan(start, m_size);
    QApplication::restoreOverrideCursor();
    if (hit < 0)
        return false;
    moveTo(hit + needle.size() - 1);
    moveTo(hit, true);
    return true;
}

qint64 HexView::offsetAt(QPointF point, bool *ascii) const
{
    const qreal advance = QFontMetricsF(font()).horizontalAdvance(u'0');
    const qreal x = point.x() + horizontalScrollBar()->value();
    const qint64 row = verticalScrollBar()->value() + qint64(point.y()) / fontMetrics().height();
    *ascii = x >= asciiLeft() - advance;
    int column = 0;
    if (*ascii)
        column = int((x - asciiLeft()) / advance);
    else
        while (column + 1 < perRow() && x >= byteLeft(column + 1))
            ++column;
    return qBound<qint64>(0, row * perRow() + qBound(0, column, perRow() - 1), qMax<qint64>(0, m_size - 1));
}

void HexView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        moveTo(offsetAt(event->position(), &m_ascii), event->modifiers() & Qt::ShiftModifier);
}

void HexView::mouseMoveEvent(QMouseEvent *event)
{
    bool ignored = false;
    if (event->buttons() & Qt::LeftButton)
        moveTo(offsetAt(event->position(), &ignored), true);
}

void HexView::keyPressEvent(QKeyEvent *event)
{
    const bool select = event->modifiers() & Qt::ShiftModifier;
    const bool control = event->modifiers() & Qt::ControlModifier;
    const qint64 rowStart = m_cursor - m_cursor % perRow();
    switch (event->key()) {
    case Qt::Key_Left: moveTo(m_cursor - 1, select); return;
    case Qt::Key_Right: moveTo(m_cursor + 1, select); return;
    case Qt::Key_Up: moveTo(m_cursor >= perRow() ? m_cursor - perRow() : m_cursor, select); return;
    case Qt::Key_Down: moveTo(m_cursor + perRow() < m_size ? m_cursor + perRow() : m_cursor, select); return;
    case Qt::Key_PageUp: moveTo(m_cursor - qint64(visibleRows()) * perRow(), select); return;
    case Qt::Key_PageDown: moveTo(m_cursor + qint64(visibleRows()) * perRow(), select); return;
    case Qt::Key_Home: moveTo(control ? 0 : rowStart, select); return;
    case Qt::Key_End: moveTo(control ? m_size - 1 : rowStart + perRow() - 1, select); return;
    case Qt::Key_Backspace: backspace(); return;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        m_ascii = !m_ascii;
        m_digit = 0;
        viewport()->update();
        return;
    default: break;
    }

    const QString text = event->text();
    if (control || (event->modifiers() & Qt::AltModifier) || text.size() != 1 || m_size == 0) {
        QAbstractScrollArea::keyPressEvent(event);
        return;
    }
    if (m_ascii) {
        const char16_t letter = text[0].unicode();
        if (letter < 0x20 || letter == 0x7f)
            return;
        // Русская буква занимает два байта, и перезапишет она тоже два.
        const QByteArray bytes = text.toUtf8();
        if (m_cursor + bytes.size() > m_size)
            return;
        for (const char byte : bytes) {
            type(m_cursor, uchar(byte));
            moveTo(m_cursor + 1);
        }
        return;
    }
    bool ok = false;
    const int digit = text.toInt(&ok, m_binary ? 2 : 16);
    const QByteArray current = read(m_cursor, 1);
    if (!ok || digit < 0 || current.isEmpty())
        return;
    const int bits = m_binary ? 1 : 4;
    const int shift = 8 - bits * (m_digit + 1);
    const int mask = ((1 << bits) - 1) << shift;
    const int position = m_digit;
    type(m_cursor, uchar((uchar(current[0]) & ~mask) | (digit << shift)));
    if (position + 1 == digits()) {
        moveTo(m_cursor + 1);
    } else {
        moveTo(m_cursor);
        m_digit = position + 1;
    }
}

HexDocument::HexDocument(QWidget *parent) : Document(parent), m_view(new HexView), m_panel(new BinaryPanel),
      m_disasm(new DisasmView), m_stack(new QStackedWidget), m_inspector(new QLabel)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *splitter = new QSplitter;
    splitter->addWidget(m_panel);
    m_stack->addWidget(m_view);
    m_stack->addWidget(m_disasm);
    m_code = new CodeEditor;
    m_code->setReadOnly(true);
    // Одного setReadOnly мало: он заодно запрещает ходить по тексту стрелками.
    m_code->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_code->setLanguage(Language::forFile(QStringLiteral("pseudo.c"), {}));
    m_stack->addWidget(m_code);
    connect(m_code, &CodeEditor::definitionRequested, this, &HexDocument::goToDefinition);
    connect(Decompiler::instance(), &Decompiler::finished, this, [this](const Program *program, quint64 ticket, const QString &code) {
        if (program == m_program.get() && ticket == m_ticket)
            m_code->setPlainText(code);
    });
    splitter->addWidget(m_stack);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({380, 800});
    m_panel->hide();
    layout->addWidget(splitter, 1);
    connect(m_panel, &BinaryPanel::activated, this, &HexDocument::jump);
    connect(m_disasm, &DisasmView::followed, this, [this](qint64 offset) { jump(offset, 1); });
    // Курсор в байтах главный: по нему считается строка состояния и работает переключение видов.
    connect(m_disasm, &DisasmView::currentChanged, this, [this](qint64 offset, qint64 size) {
        m_view->moveTo(offset + size - 1);
        m_view->moveTo(offset, true);
    });
    layout->addWidget(m_inspector);
    m_inspector->setContentsMargins(10, 6, 10, 6);
    m_inspector->setTextFormat(Qt::PlainText);
    // Длинная строка не должна распирать окно.
    m_inspector->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setFocusProxy(m_stack);
    m_stack->setFocusProxy(m_view);
    connect(m_view, &HexView::cursorMoved, this, [this] {
        updateInspector();
        emit statusChanged();
    });
    connect(m_view, &HexView::edited, this, [this] {
        m_disasm->invalidate();
        // Снимок файла устарел вместе со всем, что из него вывели.
        m_program.reset();
        m_function = 0;
        updateInspector();
        emit modifiedChanged();
    });
}

bool HexDocument::load(const QString &path, QString *error)
{
    if (!m_view->open(path, error))
        return false;
    setPath(path);
    inspectBinary();
    emit modifiedChanged();
    return true;
}

bool HexDocument::save(const QString &path, QString *error)
{
    if (!m_view->save(path, error))
        return false;
    setPath(path);
    inspectBinary();
    emit modifiedChanged();
    return true;
}

void HexDocument::inspectBinary()
{
    const Binary::Read read = [this](qint64 offset, qint64 length) { return m_view->read(offset, length); };
    m_binary = Binary::parse(read, m_view->size());
    m_panel->setVisible(m_binary.isValid());
    m_disasm->setBinary(&m_binary, read);
    if (m_binary.isValid())
        m_panel->setBinary(m_binary, read);
    m_program.reset();
    m_function = 0;
    sync();
}

bool HexDocument::setMode(Mode mode)
{
    m_problem.clear();
    if (mode != Bytes) {
        const BinaryItem *here = m_binary.section(m_view->cursor());
        qint64 offset = here && here->isCode() ? m_view->cursor() : m_binary.toOffset(m_binary.entry);
        // У .o и у библиотек точки входа нет, берём первую секцию с кодом.
        for (const BinaryItem &section : m_binary.sections) {
            const BinaryItem *found = m_binary.section(offset);
            if (found && found->isCode())
                break;
            if (section.isCode() && section.offset >= 0 && section.size > 0)
                offset = section.offset;
        }
        if (mode == Assembly ? !m_disasm->showAt(offset) : !decompile(offset)) {
            if (m_problem.isEmpty())
                m_problem = tr("No code to show in this file");
            return false;
        }
    }
    m_mode = mode;
    m_stack->setCurrentWidget(mode == Bytes ? static_cast<QWidget *>(m_view) : mode == Assembly ? static_cast<QWidget *>(m_disasm) : m_code);
    m_stack->setFocusProxy(m_stack->currentWidget());
    m_stack->currentWidget()->setFocus();
    emit statusChanged();
    return true;
}

bool HexDocument::decompile(qint64 offset)
{
    m_problem = Program::unsupported(m_binary);
    quint64 address = 0;
    const BinaryItem *section = m_binary.section(offset);
    if (!m_problem.isEmpty() || !section || !section->isCode() || !m_binary.toAddress(offset, &address))
        return false;
    if (!m_program)
        m_program = std::make_shared<Program>(m_binary, m_view->read(0, m_view->size()));
    const quint64 start = m_program->functionStart(address);
    if (start == m_function)
        return true;
    m_function = start;
    const QString name = m_program->functions.value(start, QStringLiteral("0x") + QString::number(start, 16));
    m_code->setPlainText(tr("// Decompiling %1...\n").arg(name));
    Decompiler::instance()->request(m_program, start, ++m_ticket);
    return true;
}

void HexDocument::goToDefinition()
{
    if (m_mode != PseudoC || !m_program)
        return;
    const quint64 address = m_program->addressOf(m_code->wordUnderCursor());
    const qint64 offset = address ? m_binary.toOffset(address) : -1;
    if (offset >= 0)
        jump(offset, 1);
}

void HexDocument::sync()
{
    const bool shown = m_mode == Bytes || (m_mode == Assembly ? m_disasm->showAt(m_view->cursor()) : decompile(m_view->cursor()));
    if (!shown)
        setMode(Bytes);
}

void HexDocument::showAt(qint64 offset, qint64 size)
{
    if (m_mode == Assembly && m_disasm->showAt(offset)) {
        m_disasm->setFocus();
        return;
    }
    if (m_mode == PseudoC && decompile(offset)) {
        m_view->moveTo(offset);
        m_code->setFocus();
        return;
    }
    m_leftMode = m_mode;
    m_view->jumpTo(offset, size);
    if (m_mode != Bytes)
        setMode(Bytes);
    m_view->setFocus();
    emit statusChanged();
}

void HexDocument::jump(qint64 offset, qint64 size)
{
    m_back << m_view->cursor();
    m_forward.clear();
    showAt(offset, size);
}

void HexDocument::goBack()
{
    if (m_back.isEmpty())
        return;
    m_forward << m_view->cursor();
    const qint64 offset = m_back.takeLast();
    // Из данных, куда привела ссылка в коде, возвращаемся обратно в код.
    const BinaryItem *section = m_binary.section(offset);
    m_view->moveTo(offset);
    if (section && section->isCode() && m_mode == Bytes && m_leftMode != Bytes)
        setMode(m_leftMode);
    showAt(offset, 1);
}

void HexDocument::goForward()
{
    if (m_forward.isEmpty())
        return;
    m_back << m_view->cursor();
    showAt(m_forward.takeLast(), 1);
}

QString HexDocument::selectedText() const
{
    const QString text = m_mode == PseudoC ? m_code->textCursor().selectedText() : QString();
    return text.contains(QChar::ParagraphSeparator) ? QString() : text;
}

void HexDocument::setQuery(const SearchQuery &query)
{
    m_needle = query.bytes();
    m_code->setQuery(query);
}

bool HexDocument::find(bool forward)
{
    if (m_mode == PseudoC)
        return m_code->find(forward);
    if (!m_view->find(m_needle, forward))
        return false;
    sync();
    return true;
}

void HexDocument::undo()
{
    m_view->undo();
    sync();
}

void HexDocument::redo()
{
    m_view->redo();
    sync();
}

void HexDocument::copy()
{
    if (m_mode == PseudoC)
        m_code->copy();
    else if (m_mode == Assembly)
        m_disasm->copy();
    else
        m_view->copy();
}

void HexDocument::applySettings(const Settings &settings)
{
    m_view->applySettings(settings);
    m_disasm->applySettings(settings);
    m_code->applySettings(settings);
}

void HexDocument::updateInspector()
{
    const QByteArray data = m_view->read(m_view->cursor(), 8);
    if (data.isEmpty()) {
        m_inspector->setText(tr("Empty file"));
        return;
    }
    const uchar byte = uchar(data[0]);
    QString text = QStringLiteral("bin %1   u8 %2   i8 %3").arg(uint(byte), 8, 2, QLatin1Char('0')).arg(byte).arg(int(qint8(byte)));
    if (data.size() >= 2)
        text += QStringLiteral("   u16 %1   i16 %2").arg(qFromLittleEndian<quint16>(data.data())).arg(qFromLittleEndian<qint16>(data.data()));
    if (data.size() >= 4)
        text += QStringLiteral("   u32 %1   i32 %2").arg(qFromLittleEndian<quint32>(data.data())).arg(qFromLittleEndian<qint32>(data.data()));
    if (data.size() >= 8)
        text += QStringLiteral("\nu64 %1   i64 %2   hex 0x%3")
                    .arg(qFromLittleEndian<quint64>(data.data()))
                    .arg(qFromLittleEndian<qint64>(data.data()))
                    .arg(qFromLittleEndian<quint64>(data.data()), 0, 16);
    else
        text += QStringLiteral("\n");
    m_inspector->setText(text);
}

QString HexDocument::status() const
{
    QString text = tr("%1   |   offset 0x%2 (%3)   |   %4 bytes")
                       .arg(m_mode == PseudoC ? tr("Pseudo-C") : m_mode == Assembly ? tr("Assembly") : tr("Hex"), QString::number(m_view->cursor(), 16).toUpper())
                       .arg(m_view->cursor())
                       .arg(m_view->size());
    quint64 address = 0;
    if (m_binary.isValid() && m_binary.toAddress(m_view->cursor(), &address))
        text += tr("   |   address 0x%1").arg(QString::number(address, 16).toUpper());
    if (const BinaryItem *section = m_binary.section(m_view->cursor()))
        text += QStringLiteral("   |   ") + section->name;
    if (const QString symbol = m_binary.symbolAt(m_view->cursor()); !symbol.isEmpty())
        text += QStringLiteral("   |   ") + symbol;
    if (m_view->selectionSize() > 1)
        text += tr("   |   %1 selected").arg(m_view->selectionSize());
    return text;
}

void HexDocument::goTo(const QString &where)
{
    bool ok = false;
    // Основание 0: 0x1E0 это шестнадцатеричное, 480 десятичное. Ведущий ноль Qt прочтёт как восьмеричное, срезаем.
    QString number = where.trimmed();
    // @ это адрес в памяти, как в дизассемблере: @0x401000.
    const bool isAddress = number.startsWith(u'@');
    if (isAddress)
        number.remove(0, 1);
    while (number.size() > 1 && number[0] == u'0' && number[1].isDigit())
        number.remove(0, 1);
    const qint64 value = number.toLongLong(&ok, 0);
    if (ok) {
        const qint64 offset = isAddress ? m_binary.toOffset(quint64(value)) : value;
        if (offset >= 0)
            jump(qBound<qint64>(0, offset, qMax<qint64>(0, m_view->size() - 1)), 1);
    } else if (const BinaryItem *item = m_binary.find(number)) {
        jump(item->offset, item->size);
    }
}
