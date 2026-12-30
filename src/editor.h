// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Текстовый редактор и вкладка с ним.

#pragma once

#include "platform.h"

#include "document.h"
#include "highlighter.h"
#include "textformat.h"

#include <QPlainTextEdit>

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit CodeEditor(QWidget *parent = nullptr);

    void setLanguage(const Language &language) { m_highlighter->setLanguage(language); }
    const Language &language() const { return m_highlighter->language(); }
    void applySettings(const Settings &settings);
    // Как отступать в этом файле: что в нём уже есть, важнее настроек.
    void detectIndent();
    QString wordUnderCursor() const;
    void setQuery(const SearchQuery &query);
    bool find(bool forward);
    bool replaceCurrent(const QString &replacement);
    int replaceAll(const QString &replacement);
    // Не toPlainText(): он молча меняет неразрывные пробелы на обычные.
    QString rawText() const;

    void duplicateLines();
    void deleteLines();
    void moveLines(int direction);
    void toggleComment();
    void changeIndent(bool deeper);

    void paintGutter(QPaintEvent *event);
    int gutterWidth() const;

signals:
    void definitionRequested();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    struct LineRange {
        QTextBlock first, last;
    };
    LineRange selectedLines() const;
    void updateDecorations();
    void placeGutter();
    QString indentUnit() const;
    int matchingBracket(int position) const;

    Highlighter *m_highlighter;
    QWidget *m_gutter;
    QRegularExpression m_expression;
    bool m_regex = false;
    int m_tabWidth = 4;
    bool m_useSpaces = true;
    bool m_fileUsesTabs = false;
};

class TextDocument : public Document {
    Q_OBJECT
public:
    explicit TextDocument(QWidget *parent = nullptr);

    CodeEditor *editor() const { return m_editor; }

    bool load(const QString &path, QString *error) override;
    bool save(const QString &path, QString *error) override;
    bool isModified() const override { return m_editor->document()->isModified(); }
    bool isHex() const override { return false; }
    QString status() const override;
    QString selectedText() const override;
    void setQuery(const SearchQuery &query) override { m_editor->setQuery(query); }
    bool find(bool forward) override { return m_editor->find(forward); }
    void goTo(const QString &where) override;
    void undo() override { m_editor->undo(); }
    void redo() override { m_editor->redo(); }
    void copy() override { m_editor->copy(); }
    void applySettings(const Settings &settings) override { m_editor->applySettings(settings); }

    // Правка в файле потеряет что-то кроме неё самой, например разнобой в концах строк.
    bool isLossy() const { return m_lossy; }
    const TextFormat &format() const { return m_format; }
    void setFormat(const TextFormat &format);

private:
    CodeEditor *m_editor;
    TextFormat m_format;
    bool m_lossy = false;
};
