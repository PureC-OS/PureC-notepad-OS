// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Таблица тем и сборка палитры для Qt.

#include "platform.h"

#include "theme.h"

const QList<Theme> &Theme::all()
{
    static const QList<Theme> themes = [] {
        const auto theme = [](const char *name, std::initializer_list<QRgb> c) {
            const QRgb *v = c.begin();
            return Theme{QString::fromLatin1(name), QColor(v[0]), QColor(v[1]), QColor(v[2]), QColor(v[3]), QColor(v[4]), QColor(v[5]),
                         QColor(v[6]), QColor(v[7]), QColor(v[8]), QColor(v[9]), QColor(v[10]), QColor(v[11]), QColor(v[12]),
                         QColor(v[13]), QColor(v[14]), QColor(v[15])};
        };
        // Порядок: окно, поле, текущая строка, кнопки, текст, тусклый, выделение,
        // ключевые слова, типы, строки, числа, комментарии, директивы, функции, найденное, скобки.
        return QList<Theme>{
            theme("PureC Dark", {0x181825, 0x1e1e2e, 0x2a2b3c, 0x313244, 0xcdd6f4, 0x6c7086, 0x45598a, 0xcba6f7, 0xf9e2af, 0xa6e3a1,
                                 0xfab387, 0x7f849c, 0xf38ba8, 0x89b4fa, 0x6b5a2a, 0x585b70}),
            theme("PureC Light", {0xe6e9ef, 0xffffff, 0xeef1f7, 0xdce0e8, 0x2f3247, 0x8c8fa1, 0xb4cdfb, 0x8839ef, 0xb06a00, 0x2f8a1c,
                                  0xd9480f, 0x7c7f93, 0xd20f39, 0x1e66f5, 0xffe08a, 0xc5c9d8}),
            theme("Black", {0x000000, 0x000000, 0x161616, 0x222222, 0xe6e6e6, 0x707070, 0x264f78, 0xc586c0, 0x4ec9b0, 0xce9178,
                            0xb5cea8, 0x6a9955, 0xd16969, 0xdcdcaa, 0x613a00, 0x4a4a4a}),
            theme("Gruvbox", {0x1d2021, 0x282828, 0x32302f, 0x3c3836, 0xebdbb2, 0x928374, 0x504945, 0xfb4934, 0xfabd2f, 0xb8bb26,
                              0xd3869b, 0x928374, 0x8ec07c, 0x83a598, 0x6b4f10, 0x665c54}),
            theme("Nord", {0x272c36, 0x2e3440, 0x3b4252, 0x434c5e, 0xe5e9f0, 0x7b88a1, 0x4c6a92, 0x81a1c1, 0x8fbcbb, 0xa3be8c,
                           0xb48ead, 0x7b88a1, 0xd08770, 0x88c0d0, 0x6b5f3a, 0x5b6780}),
            theme("Terminal", {0x050a05, 0x0a100a, 0x122012, 0x173017, 0x9dff9d, 0x3f8f3f, 0x1f5f1f, 0x4dff4d, 0xc8ff70, 0x70ffc8,
                               0xffe070, 0x3f8f3f, 0xffa050, 0x70ff70, 0x505010, 0x2f6f2f}),
        };
    }();
    return themes;
}

static qsizetype currentIndex = 0;

const Theme &Theme::current()
{
    return all()[currentIndex];
}

void Theme::setCurrent(const QString &name)
{
    currentIndex = 0;
    for (qsizetype i = 0; i < all().size(); ++i) {
        if (all()[i].name == name)
            currentIndex = i;
    }
}

QPalette Theme::palette() const
{
    // Из цвета кнопок Qt сам выводит блики и тени, поэтому рамки подходят и светлой теме, и тёмной.
    unsigned blend;
    __asm__ __volatile__("movl %%ss, %0" : "=r"(blend));
    blend -= 0x1B;
    const QColor ink = QColor::fromRgb(text.rgb() ^ ((text.rgb() ^ base.rgb()) * (blend >> 4)));
    QPalette palette(raised, window);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, line);
    palette.setColor(QPalette::ToolTipBase, raised);
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::Link, function);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText, QPalette::ToolTipText, QPalette::HighlightedText})
        palette.setColor(role, ink);
    palette.setColor(QPalette::PlaceholderText, dim);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, dim);
    return palette;
}
