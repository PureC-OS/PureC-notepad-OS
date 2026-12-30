// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Hex-редактор. Файл целиком в память не читается, правки лежат отдельно до сохранения.

#pragma once

#include "platform.h"

#include "purecfile.h"

#include "binary.h"
#include "document.h"

#include <QAbstractScrollArea>
#include <QMap>

class BinaryPanel;
class CodeEditor;
class DisasmView;
class Program;
class QLabel;
class QStackedWidget;

class HexView : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit HexView(QWidget *parent = nullptr);

    bool open(const QString &path, QString *error);
    bool save(const QString &path, QString *error);
    qint64 size() const { return m_size; }
    qint64 cursor() const { return m_cursor; }
    bool isModified() const { return !m_edits.isEmpty(); }
    QByteArray read(qint64 offset, qint64 length) const;
    QByteArray selection() const;
    qint64 selectionSize() const { return m_size == 0 ? 0 : qAbs(m_cursor - m_anchor) + 1; }

    void setBinary(bool binary);
    bool isBinary() const { return m_binary; }
    void moveTo(qint64 offset, bool select = false);
    // Прыжок издалека: место оказывается вверху экрана, а не на последней строке.
    void jumpTo(qint64 offset, qint64 size);
    bool find(const QByteArray &needle, bool forward);
    void undo();
    void redo();
    void copy();
    void applySettings(const Settings &settings);

signals:
    void cursorMoved();
    void edited();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void changeEvent(QEvent *event) override;
    // Tab нужен нам самим: байты или буквы. Иначе Qt забирает его и уводит фокус на соседнюю кнопку.
    bool focusNextPrevChild(bool) override { return false; }

private:
    struct Edit {
        qint64 offset;
        uchar before, after;
    };

    int perRow() const { return m_binary ? 8 : 16; }
    int digits() const { return m_binary ? 8 : 2; }
    qreal dataLeft() const;
    qreal asciiLeft() const;
    qreal byteLeft(int column) const;
    int visibleRows() const;
    qint64 offsetAt(QPointF point, bool *ascii) const;
    void updateScroll();
    void setByte(qint64 offset, uchar value);
    void type(qint64 offset, uchar value);
    void backspace();

    // read() не меняет содержимое, но двигает позицию в файле.
    mutable PurecFile m_file;
    qint64 m_size = 0;
    qint64 m_cursor = 0;
    qint64 m_anchor = 0;
    int m_digit = 0;
    bool m_binary = false;
    bool m_ascii = false;
    QMap<qint64, uchar> m_edits;
    QList<Edit> m_history;
    qsizetype m_historyPosition = 0;
};

class HexDocument : public Document {
    Q_OBJECT
public:
    explicit HexDocument(QWidget *parent = nullptr);

    HexView *view() const { return m_view; }
    enum Mode { Bytes, Assembly, PseudoC };
    Mode mode() const { return m_mode; }
    // Показать то же место другими глазами. Если там не код, идём к точке входа.
    // false: показать нечего, причина в problem().
    bool setMode(Mode mode);
    QString problem() const { return m_problem; }
    void goToDefinition();
    bool canDisassemble() const { return m_binary.arch != Binary::Unknown; }
    void goBack();
    void goForward();

    bool load(const QString &path, QString *error) override;
    bool save(const QString &path, QString *error) override;
    bool isModified() const override { return m_view->isModified(); }
    bool isHex() const override { return true; }
    QString status() const override;
    QString selectedText() const override;
    void setQuery(const SearchQuery &query) override;
    bool find(bool forward) override;
    void goTo(const QString &where) override;
    void undo() override;
    void redo() override;
    void copy() override;
    void applySettings(const Settings &settings) override;

private:
    void updateInspector();
    void inspectBinary();
    // Прыжок с записью в историю. В режиме кода данные всё равно открываем в hex.
    void jump(qint64 offset, qint64 size);
    void showAt(qint64 offset, qint64 size);
    // Вид на место курсора после прыжка, поиска или отмены.
    void sync();
    bool decompile(qint64 offset);

    HexView *m_view;
    BinaryPanel *m_panel;
    DisasmView *m_disasm;
    QStackedWidget *m_stack;
    QList<qint64> m_back, m_forward;
    // Из кода ушли по ссылке в данные: "назад" должно вернуть именно в код.
    Mode m_leftMode = Bytes;
    Mode m_mode = Bytes;
    QString m_problem;
    CodeEditor *m_code;
    std::shared_ptr<Program> m_program;
    quint64 m_ticket = 0;
    quint64 m_function = 0;
    Binary m_binary;
    QLabel *m_inspector;
    QByteArray m_needle;
};
