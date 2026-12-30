// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Файл напрямую через вызовы ядра PureC, мимо QFile.
// Это и есть настоящая привязка к системе: макрос подделать легко, а без нашей libc и ядра
// блокнот не откроет ни одного файла.

#pragma once

#include "platform.h"

#include <QIODevice>

class PurecFile : public QIODevice {
public:
    explicit PurecFile(const QString &path = {}) : m_path(path) {}
    ~PurecFile() override;

    QString fileName() const { return m_path; }
    void setFileName(const QString &path) { m_path = path; }
    bool failed() const { return m_failed; }

    // Новых файлов не создаёт и старые не обрезает: только чтение или правка на месте.
    bool open(OpenMode mode) override;
    void close() override;
    bool seek(qint64 offset) override;
    qint64 size() const override { return m_size; }

protected:
    qint64 readData(char *data, qint64 length) override;
    qint64 writeData(const char *data, qint64 length) override;

private:
    bool fail(qint64 status);

    QString m_path;
    qint64 m_size = 0;
    int m_descriptor = -1;
    bool m_failed = false;
};

// QSaveFile создаёт временный файл с правами 600 и меняет их через fchmod, а он в libc пока ничего не делает.
// Поэтому права запоминаем до записи и возвращаем после неё. Для нового файла это 644.
unsigned fileMode(const QString &path);
void setFileMode(const QString &path, unsigned mode);

// Спрашивает имя системы у самого ядра. На чужом ядре номер вызова значит совсем другое.
bool runsOnPurec();
