// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Настройки программы и окно для них.

#pragma once

#include "platform.h"

#include <QDialog>
#include <QString>

struct Settings {
    QString theme = QStringLiteral("PureC Dark");
    int fontSize = 11;
    int tabWidth = 4;
    bool useSpaces = true;
    bool wordWrap = false;
    bool restoreSession = true;
    bool autosave = true;
    int autosaveSeconds = 2;

    static Settings load();
    void store() const;
};

class QCheckBox;
class QComboBox;
class QSpinBox;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const Settings &settings, QWidget *parent);

    Settings settings() const;

signals:
    // Тема и шрифт меняются сразу, пока окно открыто: выбирать цвета вслепую глупо.
    void previewed();

private:
    QComboBox *m_theme;
    QSpinBox *m_fontSize, *m_tabWidth, *m_autosaveSeconds;
    QCheckBox *m_useSpaces, *m_wordWrap, *m_restoreSession, *m_autosave;
};
