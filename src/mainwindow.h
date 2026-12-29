// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Главное окно: вкладки, меню, дерево файлов.

#pragma once

#include <QMainWindow>

class Document;
class FindBar;
class QLabel;
class QTabWidget;
class TextDocument;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();

    void openPath(const QString &path);
    void restoreSession();
    int documentCount() const;

public slots:
    void newFile();

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    Document *current() const;
    TextDocument *currentText() const;
    Document *documentAt(int index) const;
    void buildMenus();
    void buildFileTree();
    void addDocument(Document *document);
    void replaceDocument(Document *old, Document *fresh);
    void openDialog();
    void toggleHex();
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
    void showError(const QString &title, const QString &text);

    QTabWidget *m_tabs;
    FindBar *m_findBar;
    QLabel *m_status;
    QMenu *m_recent = nullptr;
    QAction *m_wrap = nullptr, *m_hex = nullptr, *m_binary = nullptr;
};
