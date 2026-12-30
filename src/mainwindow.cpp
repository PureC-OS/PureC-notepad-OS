// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Связывает вкладки, меню и поиск.

#include "platform.h"

#include "mainwindow.h"

#include "editor.h"
#include "findbar.h"
#include "hexview.h"
#include "symbolpicker.h"
#include "theme.h"
#include "purecfile.h"

#include <QApplication>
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
#include <QTextBlock>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>
#include <tuple>
#include <purec/abi/fs/fs_types.h>
#include <utility>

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
    applySettings(Settings::load());

    m_autosave.setSingleShot(true);
    connect(&m_autosave, &QTimer::timeout, this, &MainWindow::autosave);
    // Ушли в другое окно, скорее всего собирать. Там должен лежать уже свежий файл.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive)
            autosave();
    });
    connect(&m_index, &ProjectIndex::ready, this, [this] {
        statusBar()->clearMessage();
        if (const auto action = std::exchange(m_pending, nullptr))
            (this->*action)();
    });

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
    m_index.setRoot(QDir::currentPath());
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
        if (path.isEmpty())
            return;
        tree->setRootIndex(model->setRootPath(path));
        m_pending = nullptr;
        m_index.setRoot(path);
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
    file->addAction(tr("Settings..."), QKeySequence(Qt::CTRL | Qt::Key_Comma), this, &MainWindow::openSettings);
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

    auto *go = new QMenu(tr("&Go"), this);
    menuBar()->insertMenu(view->menuAction(), go);
    go->addAction(tr("Definition"), QKeySequence(Qt::Key_F12), this, &MainWindow::goToDefinition);
    go->addAction(tr("Symbol in file..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O), this, &MainWindow::showFileSymbols);
    go->addAction(tr("Symbol in folder..."), QKeySequence(Qt::CTRL | Qt::Key_T), this, &MainWindow::showProjectSymbols);
    go->addSeparator();
    go->addAction(tr("Back"), QKeySequence(Qt::ALT | Qt::Key_Left), this, &MainWindow::goBack);
    go->addAction(tr("Forward"), QKeySequence(Qt::ALT | Qt::Key_Right), this, &MainWindow::goForward);

    m_hex = view->addAction(tr("Hex"), QKeySequence(Qt::Key_F4), this, &MainWindow::toggleHex);
    m_hex->setCheckable(true);
    m_disasm = view->addAction(tr("Disassembly"), QKeySequence(Qt::Key_F5), this, [this] { toggleCode(HexDocument::Assembly); });
    m_disasm->setCheckable(true);
    m_pseudo = view->addAction(tr("Pseudo-C"), QKeySequence(Qt::Key_F7), this, [this] { toggleCode(HexDocument::PseudoC); });
    m_pseudo->setCheckable(true);
    m_binary = view->addAction(tr("Bits instead of hex"), QKeySequence(Qt::Key_F6), this, [this] {
        if (auto *document = qobject_cast<HexDocument *>(current()))
            document->view()->setBinary(m_binary->isChecked());
    });
    m_binary->setCheckable(true);
    m_wrap = view->addAction(tr("Word wrap"), QKeySequence(Qt::ALT | Qt::Key_Z), this, [this] {
        Settings settings = m_settings;
        settings.wordWrap = m_wrap->isChecked();
        applySettings(settings);
        settings.store();
    });
    m_wrap->setCheckable(true);
    view->addSeparator();
    view->addAction(tr("Zoom in"), QKeySequence(Qt::CTRL | Qt::Key_Equal), this, [this] { changeFontSize(1); });
    view->addAction(tr("Zoom out"), QKeySequence(Qt::CTRL | Qt::Key_Minus), this, [this] { changeFontSize(-1); });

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
            refreshCurrent();
    });
    connect(document, &Document::edited, this, [this] {
        if (m_settings.autosave)
            m_autosave.start(m_settings.autosaveSeconds * 1000);
    });
    if (auto *text = qobject_cast<TextDocument *>(document))
        connect(text->editor(), &CodeEditor::definitionRequested, this, &MainWindow::goToDefinition);
    document->applySettings(m_settings);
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
    m_hex->setChecked(hex);
    m_hex->setEnabled(document);
    m_disasm->setEnabled(hex && hex->canDisassemble());
    m_disasm->setChecked(hex && hex->mode() == HexDocument::Assembly);
    m_pseudo->setEnabled(hex && hex->canDisassemble());
    m_pseudo->setChecked(hex && hex->mode() == HexDocument::PseudoC);
    m_binary->setEnabled(hex);
    m_binary->setChecked(hex && hex->view()->isBinary());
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

Document *MainWindow::openPath(const QString &path)
{
    const QFileInfo info(path);
    const QString full = info.absoluteFilePath();
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (documentAt(i)->path() == full) {
            m_tabs->setCurrentIndex(i);
            return documentAt(i);
        }
    }
    if (info.isDir()) {
        showError(tr("Cannot open"), tr("%1 is a folder.").arg(full));
        return nullptr;
    }
    static const char abi[] = "/kernel/abi";
    fs_directory_entry_long entry;
    std::int64_t answer = SYS_DIR_LIST_LONG;
    __asm__ __volatile__("syscall" : "+a"(answer) : "D"(abi), "S"(&entry), "d"(1L) : "rcx", "r11", "cc", "memory");
    if (answer != FS_ERROR_NOT_DIR) {
        showError(tr("Cannot open"), full);
        return nullptr;
    }
    PurecFile file(full);
    if (!file.open(QIODevice::ReadOnly)) {
        showError(tr("Cannot open"), QStringLiteral("%1\n%2").arg(full, file.errorString()));
        return nullptr;
    }
    // Двоичному файлу в текстовом поле делать нечего: одно сохранение, и ему конец.
    const bool binary = looksBinary(file.read(64 * 1024));
    file.close();
    Document *document = binary ? static_cast<Document *>(new HexDocument) : new TextDocument;
    QString error;
    if (!document->load(full, &error)) {
        delete document;
        showError(tr("Cannot open"), QStringLiteral("%1\n%2").arg(full, error));
        return nullptr;
    }
    // Пустую нетронутую вкладку занимаем, а не плодим рядом вторую.
    Document *blank = m_tabs->count() == 1 ? current() : nullptr;
    if (blank && blank->path().isEmpty() && !blank->isModified())
        replaceDocument(blank, document);
    else
        addDocument(document);
    remember(full);
    return document;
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

void MainWindow::toggleCode(HexDocument::Mode mode)
{
    auto *document = qobject_cast<HexDocument *>(current());
    if (document && !document->setMode(document->mode() == mode ? HexDocument::Bytes : mode))
        statusBar()->showMessage(document->problem(), 5000);
    refreshCurrent();
}

void MainWindow::goTo()
{
    Document *document = current();
    if (!document)
        return;
    bool ok = false;
    const QString where = QInputDialog::getText(this, tr("Go to"), document->isHex() ? tr("Offset 0x1E0, address @0x401000 or name main:") : tr("Line:"),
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
    if (auto *text = qobject_cast<TextDocument *>(document))
        m_index.update(text->path(), symbolsOf(text));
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
    autosave();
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
    autosave();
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
    if (!m_settings.restoreSession)
        return;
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

void MainWindow::applySettings(const Settings &settings)
{
    m_settings = settings;
    Theme::setCurrent(settings.theme);
    QApplication::setPalette(Theme::current().palette());
    m_wrap->setChecked(settings.wordWrap);
    for (int i = 0; i < m_tabs->count(); ++i)
        documentAt(i)->applySettings(settings);
    if (!settings.autosave)
        m_autosave.stop();
}

void MainWindow::openSettings()
{
    const Settings before = m_settings;
    SettingsDialog dialog(before, this);
    connect(&dialog, &SettingsDialog::previewed, this, [this, &dialog, before] {
        Settings preview = before;
        preview.theme = dialog.settings().theme;
        preview.fontSize = dialog.settings().fontSize;
        applySettings(preview);
    });
    if (dialog.exec() != QDialog::Accepted) {
        applySettings(before);
        return;
    }
    applySettings(dialog.settings());
    m_settings.store();
    // Включили только что, а правки уже накопились.
    autosave();
}

void MainWindow::changeFontSize(int step)
{
    Settings settings = m_settings;
    settings.fontSize = qBound(6, settings.fontSize + step, 72);
    applySettings(settings);
    settings.store();
}

void MainWindow::autosave()
{
    m_autosave.stop();
    if (!m_settings.autosave)
        return;
    for (int i = 0; i < m_tabs->count(); ++i) {
        // Hex сюда не пускаем: полбайта, записанные в чужой бинарник без спроса, это уже не помощь.
        auto *document = qobject_cast<TextDocument *>(m_tabs->widget(i));
        if (!document || !document->isModified() || document->path().isEmpty())
            continue;
        // Всё, где нужен ответ человека, молча не решаем. Ctrl+S спросит как обычно.
        if (document->isLossy() || document->changedOnDisk()) {
            statusBar()->showMessage(tr("%1 was not saved automatically, press Ctrl+S").arg(document->title()), 5000);
            continue;
        }
        QString error;
        if (document->save(document->path(), &error))
            m_index.update(document->path(), symbolsOf(document));
        else
            statusBar()->showMessage(tr("Autosave failed, %1: %2").arg(document->title(), error), 5000);
    }
}

MainWindow::Place MainWindow::here() const
{
    TextDocument *document = currentText();
    if (!document || document->path().isEmpty())
        return {};
    const QTextCursor cursor = document->editor()->textCursor();
    return {document->path(), cursor.blockNumber() + 1, cursor.positionInBlock()};
}

void MainWindow::showPlace(const Place &place)
{
    auto *document = qobject_cast<TextDocument *>(openPath(place.path));
    if (!document)
        return;
    document->goTo(QString::number(place.line));
    QTextCursor cursor = document->editor()->textCursor();
    cursor.setPosition(cursor.position() + qMin(place.column, cursor.block().length() - 1));
    document->editor()->setTextCursor(cursor);
    document->setFocus();
}

void MainWindow::jump(const Place &place)
{
    const Place from = here();
    if (!from.path.isEmpty())
        m_back << from;
    m_forward.clear();
    showPlace(place);
}

void MainWindow::goBack()
{
    if (auto *document = qobject_cast<HexDocument *>(current())) {
        document->goBack();
        return;
    }
    if (m_back.isEmpty())
        return;
    const Place from = here();
    if (!from.path.isEmpty())
        m_forward << from;
    showPlace(m_back.takeLast());
}

void MainWindow::goForward()
{
    if (auto *document = qobject_cast<HexDocument *>(current())) {
        document->goForward();
        return;
    }
    if (m_forward.isEmpty())
        return;
    const Place from = here();
    if (!from.path.isEmpty())
        m_back << from;
    showPlace(m_forward.takeLast());
}

QList<Symbol> MainWindow::symbolsOf(TextDocument *document) const
{
    return scanSymbols(document->editor()->rawText(), document->editor()->language(), document->path());
}

void MainWindow::waitForIndex(void (MainWindow::*action)())
{
    m_pending = action;
    statusBar()->showMessage(tr("Reading the folder..."));
    m_index.start();
}

void MainWindow::pickSymbol(const QString &title, const QList<Symbol> &symbols, bool showPath)
{
    SymbolPicker picker(title, symbols, showPath, this);
    if (picker.exec() != QDialog::Accepted || picker.chosen().name.isEmpty())
        return;
    // У новой вкладки пути ещё нет, прыгаем прямо в ней.
    if (picker.chosen().path.isEmpty())
        currentText()->goTo(QString::number(picker.chosen().line));
    else
        jump({picker.chosen().path, picker.chosen().line, 0});
}

void MainWindow::showFileSymbols()
{
    if (TextDocument *document = currentText())
        pickSymbol(tr("Symbols in %1").arg(document->title()), symbolsOf(document), false);
}

void MainWindow::showProjectSymbols()
{
    if (!m_index.isReady()) {
        waitForIndex(&MainWindow::showProjectSymbols);
        return;
    }
    QList<Symbol> symbols;
    for (const QList<Symbol> &file : m_index.files())
        symbols += file;
    std::sort(symbols.begin(), symbols.end(), [](const Symbol &a, const Symbol &b) {
        return std::tie(a.name, a.kind, a.path, a.line) < std::tie(b.name, b.kind, b.path, b.line);
    });
    pickSymbol(tr("Symbols in folder"), symbols, true);
}

bool MainWindow::openInclude(const QString &line)
{
    static const QRegularExpression include(QStringLiteral("^\\s*[#%]\\s*include\\s*[<\"]([^>\"]+)[>\"]"));
    const auto match = include.match(line);
    if (!match.hasMatch())
        return false;
    const QString name = match.captured(1);
    // Сначала рядом с файлом, потом вверх по папкам вместе с их include/.
    QDir folder = QFileInfo(currentText()->path()).dir();
    do {
        for (const QString &candidate : {folder.filePath(name), folder.filePath(QStringLiteral("include/") + name)}) {
            if (QFileInfo(candidate).isFile()) {
                jump({QDir::cleanPath(candidate), 1, 0});
                return true;
            }
        }
    } while (folder.cdUp());
    if (!m_index.isReady()) {
        waitForIndex(&MainWindow::goToDefinition);
        return true;
    }
    const QStringList files = m_index.filesEndingWith(name);
    const QString system = QStringLiteral("/usr/include/") + name;
    if (!files.isEmpty())
        jump({files.first(), 1, 0});
    else if (QFileInfo(system).isFile())
        jump({system, 1, 0});
    else
        statusBar()->showMessage(tr("%1 not found").arg(name), 4000);
    return true;
}

void MainWindow::goToDefinition()
{
    if (auto *document = qobject_cast<HexDocument *>(current())) {
        document->goToDefinition();
        return;
    }
    TextDocument *document = currentText();
    if (!document)
        return;
    const QTextCursor cursor = document->editor()->textCursor();
    if (openInclude(cursor.block().text()))
        return;
    const QString word = document->editor()->wordUnderCursor();
    if (word.isEmpty())
        return;

    // Стоим на самом определении, значит хотят увидеть остальные места.
    const auto usable = [&](const Symbol &symbol) {
        return symbol.name == word && !(symbol.path == document->path() && symbol.line == cursor.blockNumber() + 1);
    };
    QList<Symbol> definitions, declarations, fields;
    const auto sort = [&](const Symbol &symbol) {
        if (usable(symbol))
            (symbol.kind == Symbol::Field ? fields : symbol.kind == Symbol::Declaration ? declarations : definitions) << symbol;
    };
    for (const Symbol &symbol : symbolsOf(document))
        sort(symbol);
    // Своё ближе чужого: static с тем же именем есть в каждом втором драйвере.
    if (definitions.isEmpty()) {
        if (!m_index.isReady()) {
            waitForIndex(&MainWindow::goToDefinition);
            return;
        }
        for (const Symbol &symbol : m_index.find(word)) {
            if (symbol.path != document->path())
                sort(symbol);
        }
    }
    const QList<Symbol> &found = !definitions.isEmpty() ? definitions : !declarations.isEmpty() ? declarations : fields;
    if (found.isEmpty())
        statusBar()->showMessage(tr("No definition of %1 in this folder").arg(word), 4000);
    else if (found.size() == 1 && found.first().path.isEmpty())
        document->goTo(QString::number(found.first().line));
    else if (found.size() == 1)
        jump({found.first().path, found.first().line, 0});
    else
        pickSymbol(tr("Definitions of %1").arg(word), found, true);
}
