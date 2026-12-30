// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Что внутри исполняемого файла: секции, символы, точка входа. ELF и PE в одном виде.

#pragma once

#include "platform.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPair>
#include <QSet>
#include <QString>

#include <functional>

// Место, на которое можно прыгнуть. offset меньше нуля: в файле этого нет (.bss, импорт).
struct BinaryItem {
    QString name;
    quint64 address = 0;
    qint64 offset = -1;
    qint64 size = 0;
    QString detail;

    bool isCode() const { return detail.contains(u'X'); }
};

class Binary {
public:
    enum Arch { Unknown, X86_32, X86_64, Arm64 };

    // Читает кусок файла. За концом файла отдаёт меньше, чем просили, и это не ошибка.
    using Read = std::function<QByteArray(qint64 offset, qint64 length)>;

    static Binary parse(const Read &read, qint64 size);

    bool isValid() const { return !format.isEmpty(); }
    qint64 toOffset(quint64 address) const;
    bool toAddress(qint64 offset, quint64 *address) const;
    const BinaryItem *section(qint64 offset) const;
    // "main+0x5" для байта внутри main, пусто, если имени там нет.
    QString symbolAt(qint64 offset) const;
    // Для мест, которых нет в файле, например переменных в .bss.
    QString symbolByAddress(quint64 address) const;
    const BinaryItem *find(const QString &name) const;

    Arch arch = Unknown;
    QString format;
    quint64 entry = 0;
    QList<QPair<QString, QString>> info;
    QList<BinaryItem> sections;
    QList<BinaryItem> symbols;
    // Ячейки, куда загрузчик впишет адреса чужих функций: адрес ячейки и имя.
    QHash<quint64, QString> slotNames;
    // Те из них, за которыми переменная, а не функция: stdout, environ.
    QSet<quint64> dataSlots;
    // То же для .o, но по смещению в файле.
    QHash<qint64, QString> relocations;

private:
    struct Mapping {
        quint64 address;
        qint64 offset;
        quint64 size;
    };

    void parseElf(const Read &read, qint64 size);
    void parsePe(const Read &read, qint64 size);
    void sortSymbols();

    QList<Mapping> m_mappings;
    // Номера символов, у которых есть место в файле, по порядку в файле.
    QList<qsizetype> m_byOffset;
    QHash<quint64, qsizetype> m_inMemory;
};

QList<BinaryItem> findStrings(const Binary &binary, const Binary::Read &read);
