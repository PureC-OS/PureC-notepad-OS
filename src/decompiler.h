// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Псевдо-C через декомпилятор Ghidra. Работает в своём потоке, большие функции думают секундами.

#pragma once

#include "platform.h"

#include "binary.h"

#include <QHash>
#include <QMap>
#include <QObject>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>

#include <pthread.h>

// Снимок файла: поток декомпилятора не должен лезть в открытый документ.
class Program {
public:
    Program(const Binary &binary, const QByteArray &data);

    const Binary binary;
    const QByteArray data;
    // Имена такие, какими их увидит человек: у C++ без списка параметров.
    QMap<quint64, QString> functions;
    QHash<QString, quint64> addresses;
    // Ячейка импорта и выдуманный адрес функции за ней.
    QHash<quint64, quint64> externals;
    // То же для чужих переменных: адрес и имя.
    QMap<quint64, QString> variables;
    // Последняя просьба этого документа. Те, что старше, считать уже незачем.
    std::atomic<quint64> latest{0};

    static QString unsupported(const Binary &binary);
    bool isCode(quint64 address) const;
    // Начало функции, в которой лежит адрес. Без имён гадаем по тому, куда ведут вызовы.
    quint64 functionStart(quint64 address) const;
    quint64 addressOf(const QString &name) const;

private:
    void addImportStubs();
};

class Decompiler : public QObject {
    Q_OBJECT
public:
    static Decompiler *instance();
    // false, если поток всё ещё занят и дождаться его не вышло.
    static bool shutdown();

    void request(const std::shared_ptr<Program> &program, quint64 address, quint64 ticket);

signals:
    void finished(const Program *program, quint64 ticket, const QString &code);

private:
    struct Job {
        std::shared_ptr<Program> program;
        quint64 address = 0;
        quint64 ticket = 0;
    };

    Decompiler();
    void run();

    pthread_t m_thread{};
    bool m_started = false;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Job> m_jobs;
    bool m_busy = false;
    bool m_quit = false;
};
