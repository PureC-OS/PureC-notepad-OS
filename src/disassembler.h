// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Обёртка над Capstone: байты в команды.

#pragma once

#include "platform.h"

#include "binary.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <atomic>

struct Instruction {
    int size = 0;
    QString mnemonic;
    QString operands;
    bool valid = false;
    bool call = false;
    bool jump = false;
    bool ret = false;
    // Прямой переход: адрес зашит в самой команде.
    bool hasTarget = false;
    quint64 target = 0;
    // Адреса данных, на которые ссылается команда: [rip+x] или большое число.
    bool hasMemory = false;
    quint64 memory = 0;
    bool hasImmediate = false;
    quint64 immediate = 0;
};

class Disassembler {
public:
    explicit Disassembler(Binary::Arch arch);
    ~Disassembler();
    Disassembler(const Disassembler &) = delete;
    Disassembler &operator=(const Disassembler &) = delete;

    bool isOpen() const { return m_handle != 0; }
    Instruction decode(const QByteArray &data, qsizetype at, quint64 address) const;
    // Начала всех команд. starts это начала функций: на них сбившийся разбор встаёт обратно на рельсы.
    QList<quint32> sweep(const QByteArray &data, const QList<quint32> &starts, const std::atomic_bool &cancel) const;

private:
    size_t m_handle = 0;
    Binary::Arch m_arch;
};
