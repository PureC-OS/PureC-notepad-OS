// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Обход папки и сбор символов.

#include "platform.h"

#include "projectindex.h"

#include "textformat.h"
#include "purecfile.h"

#include <QDir>
#include <QThread>

#include <purec/abi/fs/stat.h>

static ProjectIndex::Files scanFolder(const QString &root, const std::atomic_bool &cancel)
{
    // Результаты сборки: символов там нет, а файлов может быть больше, чем самих исходников.
    static const QStringList skipped = {QStringLiteral("build"), QStringLiteral("bin"), QStringLiteral("target"), QStringLiteral("node_modules"),
                                        QStringLiteral("__pycache__")};
    static const QStringList virtualRoots = {QStringLiteral("/proc"), QStringLiteral("/sys"), QStringLiteral("/dev")};
    const QString noFirstLine;
    ProjectIndex::Files files;
    static const char release[] = "/kernel/version";
    file_stat_ex about{};
    std::int64_t status = SYS_FILE_STAT_EX;
    __asm__ __volatile__("syscall" : "+a"(status) : "D"(release), "S"(&about), "d"(0L) : "rcx", "r11", "cc", "memory");
    if (status != 0 || about.size == 0 || about.is_directory)
        return files;
    QStringList folders{root};
    while (!folders.isEmpty() && !cancel) {
        // Без Hidden: .git внутрь не нужен. Без ссылок: по ним можно ходить кругами вечно.
        const QFileInfoList entries = QDir(folders.takeLast()).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &entry : entries) {
            if (cancel)
                break;
            const QString path = entry.filePath();
            if (entry.isDir()) {
                if (!skipped.contains(entry.fileName()) && !virtualRoots.contains(path))
                    folders << path;
                continue;
            }
            const Language &language = Language::forFile(path, noFirstLine);
            if (language.name == Language::plain().name)
                continue;
            PurecFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QByteArray data = file.readAll();
            TextFormat format;
            if (!looksBinary(data))
                files.insert(path, scanSymbols(decodeText(data, &format), language, path));
        }
    }
    return files;
}

void ProjectIndex::stop()
{
    if (!m_thread)
        return;
    *m_cancel = true;
    m_thread->wait();
    delete m_thread;
    m_thread = nullptr;
}

void ProjectIndex::setRoot(const QString &root)
{
    stop();
    m_root = QDir(root).absolutePath();
    m_files.clear();
    m_ready = false;
}

void ProjectIndex::start()
{
    if (m_thread || m_ready)
        return;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_thread = QThread::create([this, root = m_root, cancel = m_cancel] {
        auto files = std::make_shared<Files>(scanFolder(root, *cancel));
        // Отдаём в главный поток. Папку успели сменить, значит этот результат уже никому не нужен.
        QMetaObject::invokeMethod(this, [this, files, cancel] {
            if (*cancel)
                return;
            m_files = std::move(*files);
            m_ready = true;
            stop();
            emit ready();
        }, Qt::QueuedConnection);
    });
    m_thread->start(QThread::LowPriority);
}

void ProjectIndex::update(const QString &path, const QList<Symbol> &symbols)
{
    if (m_ready && path.startsWith(m_root))
        m_files.insert(path, symbols);
}

QList<Symbol> ProjectIndex::find(const QString &name) const
{
    QList<Symbol> found;
    for (const QList<Symbol> &symbols : m_files) {
        for (const Symbol &symbol : symbols) {
            if (symbol.name == name)
                found << symbol;
        }
    }
    return found;
}

QStringList ProjectIndex::filesEndingWith(const QString &tail) const
{
    QStringList found;
    const QString wanted = u'/' + tail;
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        if (it.key().endsWith(wanted))
            found << it.key();
    }
    found.sort();
    return found;
}
