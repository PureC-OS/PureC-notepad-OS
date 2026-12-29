// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Связывает вкладки, меню и поиск.

#include "mainwindow.h"

#include "editor.h"
#include "findbar.h"
#include "hexview.h"

#include <QActionGroup>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QSettings>
#include <QStatusBar>
#include <QTabWidget>
#include <QTreeView>
#include <QVBoxLayout>

MainWindow::MainWindow() : m_tabs(new QTabWidget), m_findBar(new FindBar), m_status(new QLabel)
{
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_tabs, 1);
    layout->addWidget(m_findBar);
    m_findBar->hide();
    setCentralWidget(central);
    statusBar()->addWidget(m_status, 1);
    setAcceptDrops(true);

    buildFileTree();
    buildMenus();

    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] {
        if (Document *document = current())
            document->setQuery(m_findBar->isVisible() ? m_findBar->query() : SearchQuery());
        refreshCurrent();
    });
    connect(m_findBar, &FindBar::queryChanged, this, [this] {
        m_findBar->showMessage({});
        if (Document *document = current())
            document->setQuery(m_findBar->query());
    });
    connect(m_findBar, &FindBar::findRequested, this, &MainWindow::find);
    connect(m_findBar, &FindBar::closed, this, [this] {
        m_findBar->hide();
        if (Document *document = current()) {
            document->setQuery({});
            document->setFocus();
        }
    });
    connect(m_findBar, &FindBar::replaceRequested, this, [this](const QString &replacement) {
        if (TextDocument *document = currentText())
            m_findBar->showMessage(document->editor()->replaceCurrent(replacement) ? QString() : tr("Not found"));
    });
    connect(m_findBar, &FindBar::replaceAllRequested, this, [this](const QString &replacement) {
        if (TextDocument *document = currentText())
            m_findBar->showMessage(tr("%1 replaced").arg(document->editor()->replaceAll(replacement)));
    });

    const QSettings settings;
    if (!restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray()))
        resize(1100, 700);
    restoreState(settings.value(QStringLiteral("state")).toByteArray());
}

void MainWindow::buildFileTree()
{
    auto *dock = new QDockWidget(tr("Files"), this);
    dock->setObjectName(QStringLiteral("files"));
    auto *model = new QFileSystemModel(dock);
    model->setFilter(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    model->setRootPath(QDir::currentPath());
    auto *tree = new QTreeView;
    tree->setModel(model);
    tree->setRootIndex(model->index(QDir::currentPath()));
    tree->setHeaderHidden(true);
    for (int column = 1; column < model->columnCount(); ++column)
        tree->hideColumn(column);
    dock->setWidget(tree);
    addDockWidget(Qt::LeftDockWidgetArea, dock);
    connect(tree, &QTreeView::activated, this, [this, model](const QModelIndex &index) {
        if (!model->isDir(index))
            openPath(model->filePath(index));
    });

    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->setObjectName(QStringLiteral("view"));
    view->addAction(dock->toggleViewAction());
    view->addAction(tr("Open folder..."), this, [this, model, tree] {
        const QString path = QFileDialog::getExistingDirectory(this, tr("Open folder"), model->rootPath());
        if (!path.isEmpty())
            tree->setRootIndex(model->setRootPath(path));
    });
}

void MainWindow::buildMenus()
{
    QMenu *view = menuBar()->findChild<QMenu *>(QStringLiteral("view"));
    const auto text = [this](auto action) {
        return [this, action] {
            if (TextDocument *document = currentText())
                (document->editor()->*action)();
        };
    };
    const auto any = [this](auto action) {
        return [this, action] {
            if (Document *document = current())
                (document->*action)();
        };
    };

    auto *file = new QMenu(tr("&File"), this);
    menuBar()->insertMenu(view->menuAction(), file);
    file->addAction(tr("New"), QKeySequence(Qt::CTRL | Qt::Key_N), this, &MainWindow::newFile);
    file->addAction(tr("Open..."), QKeySequence(Qt::CTRL | Qt::Key_O), this, &MainWindow::openDialog);
    m_recent = file->addMenu(tr("Recent"));
    connect(m_recent, &QMenu::aboutToShow, this, [this] {
        m_recent->clear();
        const QStringList paths = QSettings().value(QStringLiteral("recent")).toStringList();
        for (const QString &path : paths)
            m_recent->addAction(path, this, [this, path] { openPath(path); });
        if (paths.isEmpty())
            m_recent->addAction(tr("Empty"))->setEnabled(false);
    });
    file->addSeparator();
    file->addAction(tr("Save"), QKeySequence(Qt::CTRL | Qt::Key_S), this, [this] {
        if (Document *document = current())
            save(document);
    });
    file->addAction(tr("Save as..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), this, [this] {
        if (Document *document = current())
            saveAs(document);
    });
    file->addSeparator();
    file->addAction(tr("Close tab"), QKeySequence(Qt::CTRL | Qt::Key_W), this, [this] { closeTab(m_tabs->currentIndex()); });
    file->addAction(tr("Quit"), QKeySequence(Qt::CTRL | Qt::Key_Q), this, &QWidget::close);

    auto *edit = new QMenu(tr("&Edit"), this);
    menuBar()->insertMenu(view->menuAction(), edit);
    edit->addAction(tr("Undo"), QKeySequence(Qt::CTRL | Qt::Key_Z), this, any(&Document::undo));
    edit->addAction(tr("Redo"), QKeySequence(Qt::CTRL | Qt::Key_Y), this, any(&Document::redo));
    edit->addSeparator();
    edit->addAction(tr("Cut"), QKeySequence(Qt::CTRL | Qt::Key_X), this, text(&CodeEditor::cut));
    edit->addAction(tr("Copy"), QKeySequence(Qt::CTRL | Qt::Key_C), this, any(&Document::copy));
    edit->addAction(tr("Paste"), QKeySequence(Qt::CTRL | Qt::Key_V), this, text(&CodeEditor::paste));
    edit->addSeparator();
    edit->addAction(tr("Duplicate line"), QKeySequence(Qt::CTRL | Qt::Key_D), this, text(&CodeEditor::duplicateLines));
    edit->addAction(tr("Delete line"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K), this, text(&CodeEditor::deleteLines));
    const auto move = [this](int direction) {
        return [this, direction] {
            if (TextDocument *document = currentText())
                document->editor()->moveLines(direction);
        };
    };
    edit->addAction(tr("Move line up"), QKeySequence(Qt::ALT | Qt::Key_Up), this, move(-1));
    edit->addAction(tr("Move line down"), QKeySequence(Qt::ALT | Qt::Key_Down), this, move(1));
    edit->addAction(tr("Toggle comment"), QKeySequence(Qt::CTRL | Qt::Key_Slash), this, text(&CodeEditor::toggleComment));

    auto *search = new QMenu(tr("&Search"), this);
    menuBar()->insertMenu(view->menuAction(), search);
    const auto openBar = [this](bool replace) {
        return [this, replace] {
            Document *document = current();
            if (!document)
                return;
            m_findBar->open(document->selectedText(), replace && !document->isHex());
            document->setQuery(m_findBar->query());
        };
    };
    search->addAction(tr("Find..."), QKeySequence(Qt::CTRL | Qt::Key_F), this, openBar(false));
    search->addAction(tr("Replace..."), QKeySequence(Qt::CTRL | Qt::Key_H), this, openBar(true));
    search->addAction(tr("Find next"), QKeySequence(Qt::Key_F3), this, [this] { find(true); });
    search->addAction(tr("Find previous"), QKeySequence(Qt::SHIFT | Qt::Key_F3), this, [this] { find(false); });
    search->addAction(tr("Go to line or offset..."), QKeySequence(Qt::CTRL | Qt::Key_G), this, &MainWindow::goTo);

    m_hex = view->addAction(tr("Hex"), QKeySequence(Qt::Key_F4), this, &MainWindow::toggleHex);
    m_hex->setCheckable(true);
    m_binary = view->addAction(tr("Bits instead of hex"), QKeySequence(Qt::Key_F6), this, [this] {
        if (auto *document = qobject_cast<HexDocument *>(current()))
            document->view()->setBinary(m_binary->isChecked());
    });
    m_binary->setCheckable(true);
    m_wrap = view->addAction(tr("Word wrap"), QKeySequence(Qt::ALT | Qt::Key_Z), this, [this] {
        if (TextDocument *document = currentText())
            document->editor()->setLineWrapMode(m_wrap->isChecked() ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    });
    m_wrap->setCheckable(true);
    view->addSeparator();
    const auto zoom = [this](int step) {
        return [this, step] {
            if (Document *document = current())
                document->zoom(step);
        };
    };
    view->addAction(tr("Zoom in"), QKeySequence(Qt::CTRL | Qt::Key_Equal), this, zoom(1));
    view->addAction(tr("Zoom out"), QKeySequence(Qt::CTRL | Qt::Key_Minus), this, zoom(-1));

    QMenu *encoding = menuBar()->addMenu(tr("E&ncoding"));
    const auto convert = [this](auto change) {
        return [this, change] {
            if (TextDocument *document = currentText()) {
                TextFormat format = document->format();
                change(format);
                document->setFormat(format);
            }
        };
    };
    encoding->addAction(tr("Convert to UTF-8"), this, convert([](TextFormat &f) { f.encoding = "UTF-8"; f.bom = false; }));
    encoding->addAction(tr("Convert to UTF-8 with BOM"), this, convert([](TextFormat &f) { f.encoding = "UTF-8"; f.bom = true; }));
    encoding->addSeparator();
    encoding->addAction(tr("Line endings: LF (Unix)"), this, convert([](TextFormat &f) { f.crlf = false; }));
    encoding->addAction(tr("Line endings: CRLF (Windows)"), this, convert([](TextFormat &f) { f.crlf = true; }));
}

Document *MainWindow::documentAt(int index) const
{
    return qobject_cast<Document *>(m_tabs->widget(index));
}

Document *MainWindow::current() const
{
    return documentAt(m_tabs->currentIndex());
}

TextDocument *MainWindow::currentText() const
{
    return qobject_cast<TextDocument *>(current());
}

int MainWindow::documentCount() const
{
    return m_tabs->count();
}

void MainWindow::addDocument(Document *document)
{
    connect(document, &Document::modifiedChanged, this, [this, document] { refresh(document); });
    connect(document, &Document::statusChanged, this, [this, document] {
        if (document == current())
            m_status->setText(document->status());
    });
    m_tabs->setCurrentIndex(m_tabs->addTab(document, document->title()));
    refresh(document);
    document->setFocus();
}

void MainWindow::replaceDocument(Document *old, Document *fresh)
{
    const int index = m_tabs->indexOf(old);
    addDocument(fresh);
    m_tabs->removeTab(index);
    old->deleteLater();
    m_tabs->tabBar()->moveTab(m_tabs->indexOf(fresh), index);
    refreshCurrent();
}

void MainWindow::refresh(Document *document)
{
    const int index = m_tabs->indexOf(document);
    if (index < 0)
        return;
    // Амперсанд в имени файла Qt съест как подчёркнутую букву.
    QString title = document->title();
    title.replace(u'&', QStringLiteral("&&"));
    m_tabs->setTabText(index, document->isModified() ? title + QStringLiteral(" *") : title);
    m_tabs->setTabToolTip(index, document->path());
    if (document == current())
        refreshCurrent();
}

void MainWindow::refreshCurrent()
{
    Document *document = current();
    m_status->setText(document ? document->status() : QString());
    setWindowTitle(document ? QStringLiteral("%1%2 - Notepad").arg(document->title(), document->isModified() ? QStringLiteral(" *") : QString())
                            : QStringLiteral("Notepad"));
    auto *hex = qobject_cast<HexDocument *>(document);
    TextDocument *text = currentText();
    m_hex->setChecked(hex);
    m_hex->setEnabled(document);
    m_binary->setEnabled(hex);
    m_binary->setChecked(hex && hex->view()->isBinary());
    m_wrap->setEnabled(text);
    m_wrap->setChecked(text && text->editor()->lineWrapMode() != QPlainTextEdit::NoWrap);
}

void MainWindow::showError(const QString &title, const QString &text)
{
    QMessageBox::warning(this, title, text);
}

void MainWindow::newFile()
{
    addDocument(new TextDocument);
}

void MainWindow::remember(const QString &path)
{
    QSettings settings;
    QStringList recent = settings.value(QStringLiteral("recent")).toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    // Это длина меню, а не предел программы: длиннее просто не влезет на экран.
    settings.setValue(QStringLiteral("recent"), recent.mid(0, 15));
}

void MainWindow::openPath(const QString &path)
{
    const QFileInfo info(path);
    const QString full = info.absoluteFilePath();
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (documentAt(i)->path() == full) {
            m_tabs->setCurrentIndex(i);
            return;
        }
    }
    if (info.isDir()) {
        showError(tr("Cannot open"), tr("%1 is a folder.").arg(full));
        return;
    }
    QFile file(full);
    if (!file.open(QIODevice::ReadOnly)) {
        showError(tr("Cannot open"), QStringLiteral("%1\n%2").arg(full, file.errorString()));
        return;
    }
    // Двоичному файлу в текстовом поле делать нечего: одно сохранение, и ему конец.
    const bool binary = looksBinary(file.read(64 * 1024));
    file.close();
    Document *document = binary ? static_cast<Document *>(new HexDocument) : new TextDocument;
    QString error;
    if (!document->load(full, &error)) {
        delete document;
        showError(tr("Cannot open"), QStringLiteral("%1\n%2").arg(full, error));
        return;
    }
    // Пустую нетронутую вкладку занимаем, а не плодим рядом вторую.
    Document *blank = m_tabs->count() == 1 ? current() : nullptr;
    if (blank && blank->path().isEmpty() && !blank->isModified())
        replaceDocument(blank, document);
    else
        addDocument(document);
    remember(full);
}

void MainWindow::openDialog()
{
    const QString start = current() && !current()->path().isEmpty() ? QFileInfo(current()->path()).path() : QDir::currentPath();
    const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Open"), start);
    for (const QString &path : paths)
        openPath(path);
}

void MainWindow::toggleHex()
{
    Document *document = current();
    if (!document)
        return;
    // Hex смотрит на файл на диске, поэтому правки сначала надо записать.
    if (document->path().isEmpty() || document->isModified()) {
        const auto answer = QMessageBox::question(this, tr("Switch view"), tr("The file must be saved before switching. Save now?"));
        if (answer != QMessageBox::Yes || !save(document)) {
            refreshCurrent();
            return;
        }
    }
    Document *fresh = document->isHex() ? static_cast<Document *>(new TextDocument) : new HexDocument;
    QString error;
    if (!fresh->load(document->path(), &error)) {
        delete fresh;
        showError(tr("Cannot open"), error);
        refreshCurrent();
        return;
    }
    replaceDocument(document, fresh);
}

void MainWindow::goTo()
{
    Document *document = current();
    if (!document)
        return;
    bool ok = false;
    const QString where = QInputDialog::getText(this, tr("Go to"), document->isHex() ? tr("Offset, for example 0x1E0:") : tr("Line:"),
                                                QLineEdit::Normal, {}, &ok);
    if (ok)
        document->goTo(where);
    document->setFocus();
}

void MainWindow::find(bool forward)
{
    Document *document = current();
    if (!document)
        return;
    if (!m_findBar->isVisible()) {
        m_findBar->open(document->selectedText(), false);
        document->setQuery(m_findBar->query());
        return;
    }
    if (m_findBar->query().regex && !m_findBar->query().expression().isValid())
        m_findBar->showMessage(tr("Bad regex"));
    else
        m_findBar->showMessage(document->find(forward) ? QString() : tr("Not found"));
}

bool MainWindow::save(Document *document)
{
    if (document->path().isEmpty())
        return saveAs(document);
    if (document->changedOnDisk()
        && QMessageBox::question(this, tr("File changed"), tr("%1 was changed by another program. Overwrite it?").arg(document->path()))
            != QMessageBox::Yes)
        return false;
    QString error;
    if (!document->save(document->path(), &error)) {
        showError(tr("Cannot save"), error);
        return false;
    }
    return true;
}

bool MainWindow::saveAs(Document *document)
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Save as"), document->path().isEmpty() ? QDir::currentPath() : document->path());
    if (path.isEmpty())
        return false;
    QString error;
    if (!document->save(path, &error)) {
        showError(tr("Cannot save"), error);
        return false;
    }
    remember(document->path());
    return true;
}

bool MainWindow::confirmClose(Document *document)
{
    if (!document->isModified())
        return true;
    m_tabs->setCurrentWidget(document);
    const auto answer = QMessageBox::question(this, tr("Unsaved changes"), tr("Save changes to %1?").arg(document->title()),
                                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save(document));
}

void MainWindow::closeTab(int index)
{
    Document *document = documentAt(index);
    if (!document || !confirmClose(document))
        return;
    m_tabs->removeTab(m_tabs->indexOf(document));
    document->deleteLater();
    if (m_tabs->count() == 0)
        newFile();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (!confirmClose(documentAt(i))) {
            event->ignore();
            return;
        }
    }
    QStringList session;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (!documentAt(i)->path().isEmpty())
            session << documentAt(i)->path();
    }
    QSettings settings;
    settings.setValue(QStringLiteral("session"), session);
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
    settings.setValue(QStringLiteral("state"), saveState());
    event->accept();
}

void MainWindow::restoreSession()
{
    const QStringList session = QSettings().value(QStringLiteral("session")).toStringList();
    for (const QString &path : session) {
        // Файл могли удалить. Ругаться об этом при каждом запуске не надо.
        if (QFileInfo::exists(path))
            openPath(path);
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls) {
        if (url.isLocalFile())
            openPath(url.toLocalFile());
    }
}
