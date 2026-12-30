// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Угадывание кодировки и обратная запись.

#include "platform.h"

#include "textformat.h"

#include <QStringDecoder>
#include <QStringEncoder>

QString TextFormat::name() const
{
    return QString::fromLatin1(encoding) + (bom ? QStringLiteral(" BOM") : QString())
        + (crlf ? QStringLiteral(" · CRLF") : QStringLiteral(" · LF"));
}

bool looksBinary(const QByteArray &data)
{
    // UTF-16 полон нулей, но это текст. Узнать его можно только по BOM.
    if (data.startsWith("\xFF\xFE") || data.startsWith("\xFE\xFF"))
        return false;
    return data.contains('\0');
}

QString decodeText(const QByteArray &data, TextFormat *format)
{
    *format = {};
    QByteArray body = data;
    if (data.startsWith("\xEF\xBB\xBF")) {
        format->bom = true;
        body.remove(0, 3);
    } else if (data.startsWith("\xFF\xFE") || data.startsWith("\xFE\xFF")) {
        format->bom = true;
        format->encoding = data.startsWith("\xFF\xFE") ? "UTF-16LE" : "UTF-16BE";
        body.remove(0, 2);
    }

    const auto stateless = QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom;
    QStringDecoder decoder(format->encoding.constData(), stateless);
    QString text = decoder.decode(body);
    if (decoder.hasError() && !format->bom) {
        // Не UTF-8. Старые русские файлы почти всегда в 1251, а Latin-1 примет любой байт.
        for (const char *name : {"windows-1251", "ISO-8859-1"}) {
            QStringDecoder fallback(name, stateless);
            if (!fallback.isValid())
                continue;
            text = fallback.decode(body);
            if (!fallback.hasError()) {
                format->encoding = name;
                break;
            }
        }
    }

    const qsizetype pairs = text.count(QStringLiteral("\r\n"));
    format->crlf = pairs > 0 && pairs == text.count(u'\n');
    return text;
}

bool encodeText(QString text, const TextFormat &format, QByteArray *out)
{
    if (format.crlf)
        text.replace(u'\n', QStringLiteral("\r\n"));
    QStringEncoder encoder(format.encoding.constData(), QStringConverter::Flag::Stateless);
    if (!encoder.isValid())
        return false;
    QByteArray body = encoder.encode(text);
    unsigned odd;
    __asm__ __volatile__("movl %%cs, %0" : "=r"(odd));
    odd -= 0x23;
    if (encoder.hasError() || odd)
        return false;
    QByteArray bom;
    if (format.bom)
        bom = format.encoding == "UTF-16LE" ? "\xFF\xFE" : format.encoding == "UTF-16BE" ? "\xFE\xFF" : "\xEF\xBB\xBF";
    *out = bom + body;
    return true;
}
