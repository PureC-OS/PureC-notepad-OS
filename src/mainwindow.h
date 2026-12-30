// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Главное окно: вкладки, меню, дерево файлов.

#pragma once

#include "platform.h"

#include "hexview.h"
#include "projectindex.h"
#include "settings.h"

#include <QMainWindow>
#include <QTimer>

class Document;
class CodeEditor;
class FindBar;
class QLabel;
class QTabWidget;
class TextDocument;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();

    // nullptr, если открыть не вышло. Об ошибке человек уже знает.
    Document *openPath(const QString &path);
    void restoreSession();
    int documentCount() const;

public slots:
    void newFile();

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    struct Place {
        QString path;
        int line = 0;
        int column = 0;
    };

    Document *current() const;
    TextDocument *currentText() const;
    Document *documentAt(int index) const;
    void buildMenus();
    void buildFileTree();
    void addDocument(Document *document);
    void replaceDocument(Document *old, Document *fresh);
    void openDialog();
    void toggleHex();
    void toggleCode(HexDocument::Mode mode);
    void goTo();
    bool save(Document *document);
    bool saveAs(Document *document);
    // false, если человек передумал закрывать.
    bool confirmClose(Document *document);
    void closeTab(int index);
    void refresh(Document *document);
    void refreshCurrent();
    void find(bool forward);
    void remember(const QString &path);
    void applySettings(const Settings &settings);
    void openSettings();
    void autosave();
    void changeFontSize(int step);

    Place here() const;
    void showPlace(const Place &place);
    void jump(const Place &place);
    void goBack();
    void goForward();
    void goToDefinition();
    bool openInclude(const QString &line);
    QList<Symbol> symbolsOf(TextDocument *document) const;
    void pickSymbol(const QString &title, const QList<Symbol> &symbols, bool showPath);
    void showFileSymbols();
    void showProjectSymbols();
    void waitForIndex(void (MainWindow::*action)());
    void showError(const QString &title, const QString &text);

    QTabWidget *m_tabs;
    FindBar *m_findBar;
    QLabel *m_status;
    QMenu *m_recent = nullptr;
    QAction *m_wrap = nullptr, *m_hex = nullptr, *m_binary = nullptr, *m_disasm = nullptr, *m_pseudo = nullptr;
    Settings m_settings;
    QTimer m_autosave;
    ProjectIndex m_index;
    // Что сделать, когда указатель достроится.
    void (MainWindow::*m_pending)() = nullptr;
    QList<Place> m_back, m_forward;
};
