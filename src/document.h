// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Вкладка вообще: главному окну всё равно, текст внутри или байты.

#pragma once

#include "platform.h"

#include "search.h"
#include "settings.h"

#include <QDateTime>
#include <QFileInfo>
#include <QWidget>

class Document : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;

    QString path() const { return m_path; }
    QString title() const { return m_path.isEmpty() ? tr("Untitled") : QFileInfo(m_path).fileName(); }
    // Файл переписал кто-то другой, пока он был открыт у нас.
    bool changedOnDisk() const
    {
        const QFileInfo info(m_path);
        return !m_path.isEmpty() && info.exists() && info.lastModified() != m_stamp;
    }

    virtual bool load(const QString &path, QString *error) = 0;
    virtual bool save(const QString &path, QString *error) = 0;
    virtual bool isModified() const = 0;
    virtual bool isHex() const = 0;
    virtual QString status() const = 0;
    virtual QString selectedText() const = 0;
    virtual void setQuery(const SearchQuery &query) = 0;
    virtual bool find(bool forward) = 0;
    virtual void goTo(const QString &where) = 0;
    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual void copy() = 0;
    // Тема к этому моменту уже выбрана, см. Theme::current().
    virtual void applySettings(const Settings &settings) = 0;

signals:
    void modifiedChanged();
    void statusChanged();
    void edited();

protected:
    void setPath(const QString &path)
    {
        m_path = QFileInfo(path).absoluteFilePath();
        m_stamp = QFileInfo(m_path).lastModified();
    }

private:
    QString m_path;
    QDateTime m_stamp;
};
