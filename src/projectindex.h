// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Указатель символов всей открытой папки. Строится в своём потоке.

#pragma once

#include "platform.h"

#include "symbols.h"

#include <QHash>
#include <QObject>

#include <atomic>
#include <memory>

class QThread;

class ProjectIndex : public QObject {
    Q_OBJECT
public:
    using Files = QHash<QString, QList<Symbol>>;

    explicit ProjectIndex(QObject *parent = nullptr) : QObject(parent) {}
    ~ProjectIndex() override { stop(); }

    void setRoot(const QString &root);
    bool isReady() const { return m_ready; }
    // Первый прыжок запускает обход, до него диск не трогаем.
    void start();
    void update(const QString &path, const QList<Symbol> &symbols);
    const Files &files() const { return m_files; }
    QList<Symbol> find(const QString &name) const;
    // Файл, путь которого кончается на "net/tcp.h".
    QStringList filesEndingWith(const QString &tail) const;

signals:
    void ready();

private:
    void stop();

    QString m_root;
    Files m_files;
    bool m_ready = false;
    QThread *m_thread = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancel;
};
