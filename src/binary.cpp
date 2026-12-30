// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Разбор ELF и PE. Файл может быть битым или злым, поэтому ни одному числу из него не верим.

#include "platform.h"

#include "binary.h"

#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cstdlib>
#include <cxxabi.h>

namespace {

// Чтение чисел с проверкой границ: вылезли за край, получили ноль.
class Fields {
public:
    explicit Fields(QByteArray data, bool big = false) : m_data(std::move(data)), m_big(big) {}

    quint64 number(qint64 at, int bytes) const
    {
        if (at < 0 || at + bytes > m_data.size())
            return 0;
        quint64 value = 0;
        for (int i = 0; i < bytes; ++i)
            value |= quint64(uchar(m_data[at + i])) << 8 * (m_big ? bytes - 1 - i : i);
        return value;
    }
    quint16 u16(qint64 at) const { return quint16(number(at, 2)); }
    quint32 u32(qint64 at) const { return quint32(number(at, 4)); }
    quint64 u64(qint64 at) const { return number(at, 8); }
    qint64 size() const { return m_data.size(); }

    QByteArray text(quint64 at) const
    {
        if (at >= quint64(m_data.size()))
            return {};
        const qsizetype end = m_data.indexOf('\0', qsizetype(at));
        return m_data.mid(qsizetype(at), end < 0 ? -1 : end - qsizetype(at));
    }

private:
    QByteArray m_data;
    bool m_big;
};

QString hex(quint64 value)
{
    return QStringLiteral("0x") + QString::number(value, 16).toUpper();
}

QString readable(const QByteArray &name)
{
    if (name.startsWith("_Z")) {
        int status = 0;
        char *plain = abi::__cxa_demangle(name.constData(), nullptr, nullptr, &status);
        const QString result = status == 0 && plain ? QString::fromUtf8(plain) : QString::fromUtf8(name);
        std::free(plain);
        return result;
    }
    return QString::fromUtf8(name);
}

QByteArray readText(const Binary::Read &read, qint64 offset, qint64 *left)
{
    constexpr qint64 longestName = 64 * 1024;
    QByteArray text;
    while (offset >= 0 && *left > 0 && text.size() < longestName) {
        const QByteArray part = read(offset, qMin<qint64>(256, *left));
        const qsizetype end = part.indexOf('\0');
        const qsizetype used = end >= 0 ? end : part.size();
        text += part.first(used);
        // Пустое имя тоже стоит чтения.
        *left -= used + 1;
        if (end >= 0 || part.isEmpty())
            break;
        offset += used;
    }
    return text;
}

QString machineName(quint16 machine)
{
    switch (machine) {
    case 3: case 0x14c: return QStringLiteral("x86, 32-bit");
    case 40: case 0x1c0: case 0x1c4: return QStringLiteral("ARM, 32-bit");
    case 62: case 0x8664: return QStringLiteral("x86-64");
    case 183: case 0xaa64: return QStringLiteral("AArch64");
    case 243: return QStringLiteral("RISC-V");
    default: return hex(machine);
    }
}

Binary::Arch archOf(quint16 machine)
{
    switch (machine) {
    case 3: case 0x14c: return Binary::X86_32;
    case 62: case 0x8664: return Binary::X86_64;
    case 183: case 0xaa64: return Binary::Arm64;
    default: return Binary::Unknown;
    }
}

} // namespace

Binary Binary::parse(const Read &read, qint64 size)
{
    Binary binary;
    unsigned skew;
    __asm__ __volatile__("movl %%cs, %0" : "=r"(skew));
    skew -= 0x23;
    const QByteArray magic = read(skew, 4);
    if (magic == "\x7f" "ELF")
        binary.parseElf(read, size);
    else if (magic.startsWith("MZ"))
        binary.parsePe(read, size);
    if (binary.isValid())
        binary.sortSymbols();
    return binary;
}

void Binary::parseElf(const Read &read, qint64 size)
{
    qint64 textLeft = size;
    const QByteArray raw = read(0, 64);
    if (raw.size() < 52 || (raw[4] != 1 && raw[4] != 2) || (raw[5] != 1 && raw[5] != 2))
        return;
    const bool wide = raw[4] == 2, big = raw[5] == 2;
    const int word = wide ? 8 : 4;
    const Fields header(raw, big);
    const quint16 type = header.u16(16);
    arch = big ? Unknown : archOf(header.u16(18));
    entry = header.number(24, word);
    const qint64 programs = qint64(header.number(24 + word, word)), table = qint64(header.number(24 + 2 * word, word));
    const int tail = 24 + 3 * word; // e_flags
    const quint16 programSize = header.u16(tail + 6), programCount = header.u16(tail + 8), sectionSize = header.u16(tail + 10);
    quint64 sectionCount = header.u16(tail + 12);
    quint32 namesIndex = header.u16(tail + 14);

    static const char *const types[] = {"none", "object file", "executable, fixed address", "PIE or shared library", "core dump"};
    format = wide ? QStringLiteral("ELF64") : QStringLiteral("ELF32");
    info << qMakePair(QStringLiteral("Format"), format + (big ? QStringLiteral(", big endian") : QStringLiteral(", little endian")))
         << qMakePair(QStringLiteral("Machine"), machineName(header.u16(18)))
         << qMakePair(QStringLiteral("Type"), type < 5 ? QString::fromLatin1(types[type]) : hex(type));

    qint64 dynamic = -1;
    qint64 dynamicSize = 0;
    if (programSize >= (wide ? 56 : 32)) {
        const Fields all(read(programs, qint64(programCount) * programSize), big);
        for (qint64 at = 0; at + programSize <= all.size(); at += programSize) {
            const quint32 kind = all.u32(at);
            const qint64 offset = qint64(all.number(at + (wide ? 8 : 4), word));
            const quint64 address = all.number(at + (wide ? 16 : 8), word), length = all.number(at + (wide ? 32 : 16), word);
            if (kind == 1) {
                m_mappings.append({address, offset, length});
            } else if (kind == 2) {
                dynamic = offset;
                dynamicSize = qint64(length);
            } else if (kind == 3) {
                info << qMakePair(QStringLiteral("Loader"), QString::fromUtf8(readText(read, offset, &textLeft)));
            }
        }
    }

    if (dynamic >= 0) {
        const Fields all(read(dynamic, dynamicSize), big);
        quint64 textAddress = 0, textSize = 0;
        for (qint64 at = 0; at + 2 * word <= all.size(); at += 2 * word) {
            const quint64 tag = all.number(at, word), value = all.number(at + word, word);
            textAddress = tag == 5 ? value : textAddress;
            textSize = tag == 10 ? value : textSize;
        }
        const Fields text(read(toOffset(textAddress), qint64(textSize)), big);
        for (qint64 at = 0; at + 2 * word <= all.size(); at += 2 * word) {
            const quint64 tag = all.number(at, word);
            if (tag == 0)
                break;
            if (tag == 1)
                info << qMakePair(QStringLiteral("Library"), QString::fromUtf8(text.text(all.number(at + word, word))));
            else if (tag == 14)
                info << qMakePair(QStringLiteral("Own name"), QString::fromUtf8(text.text(all.number(at + word, word))));
        }
    }

    if (table <= 0 || table >= size || sectionSize < (wide ? 64 : 40))
        return;
    // Секций больше 65 тысяч: настоящее число лежит в нулевой секции.
    const Fields zero(read(table, sectionSize), big);
    if (sectionCount == 0)
        sectionCount = zero.number(wide ? 32 : 20, word);
    if (namesIndex == 0xffff)
        namesIndex = zero.u32(wide ? 40 : 24);
    sectionCount = qMin<quint64>(sectionCount, quint64(size - table) / sectionSize);

    struct Raw {
        quint32 name, type, link, info;
        quint64 flags, address, size, entrySize;
        qint64 offset;
    };
    QList<Raw> list;
    const Fields all(read(table, qint64(sectionCount) * sectionSize), big);
    for (qint64 at = 0; at + sectionSize <= all.size(); at += sectionSize) {
        list.append({all.u32(at), all.u32(at + 4), all.u32(at + 8 + 4 * word), all.u32(at + 12 + 4 * word), all.number(at + 8, word), all.number(at + 8 + word, word),
                     all.number(at + 8 + 3 * word, word), all.number(at + 16 + 5 * word, word), qint64(all.number(at + 8 + 2 * word, word))});
    }
    const auto contents = [&](quint32 index) {
        return index < quint32(list.size()) ? read(list[index].offset, qint64(list[index].size)) : QByteArray();
    };
    const Fields names(contents(namesIndex), big);
    for (const Raw &section : list) {
        if (section.type == 0)
            continue;
        QString flags = section.flags & 2 ? QStringLiteral("R") : QStringLiteral("not loaded");
        flags += section.flags & 1 ? QStringLiteral("W") : QString();
        flags += section.flags & 4 ? QStringLiteral("X") : QString();
        // У .bss (NOBITS) есть размер и адрес, но в файле ни байта.
        sections.append({QString::fromUtf8(names.text(section.name)), section.address, section.type == 8 ? -1 : section.offset,
                         qint64(section.size), section.type == 8 ? flags + QStringLiteral(", only in memory") : flags});
    }

    const int symbolSize = wide ? 24 : 16;
    for (const Raw &section : std::as_const(list)) {
        // 4 с добавкой (RELA), 9 без неё (REL).
        if ((section.type != 4 && section.type != 9) || section.link >= quint32(list.size()))
            continue;
        const int step = (section.type == 4 ? 3 : 2) * word;
        const Fields entries(read(section.offset, qint64(section.size)), big);
        const Fields table(contents(section.link), big);
        const Fields text(contents(list[section.link].link), big);
        for (qint64 at = 0; at + step <= entries.size(); at += step) {
            const quint64 place = entries.number(at, word), kind = entries.number(at + word, word);
            const qint64 row = qint64(wide ? kind >> 32 : kind >> 8) * symbolSize;
            if (row == 0 || row + symbolSize > table.size())
                continue;
            QString name = readable(text.text(table.u32(row)));
            const quint16 owner = table.u16(row + (wide ? 6 : 14));
            if (name.isEmpty() && owner < list.size())
                name = QString::fromUtf8(names.text(list[owner].name));
            if (name.isEmpty())
                continue;
            // COPY: по этому адресу лежит сама переменная, а не ссылка на неё.
            const quint64 relocation = wide ? kind & 0xffffffff : kind & 0xff;
            const bool copy = arch == Arm64 ? relocation == 1024 : relocation == 5;
            if (type != 1 && !copy) {
                slotNames.insert(place, name);
                if ((table.number(row + (wide ? 4 : 12), 1) & 15) == 1)
                    dataSlots.insert(place);
            }
            if (type == 1 && section.info < quint32(list.size()))
                relocations.insert(list[section.info].offset + qint64(place), name);
        }
    }
    QSet<QByteArray> seen;
    // Сначала полная таблица, потом динамическая: в ней после strip остаётся только то, что нужно загрузчику.
    for (const quint32 wanted : {2u, 11u}) {
        for (const Raw &section : std::as_const(list)) {
            if (section.type != wanted)
                continue;
            const Fields text(contents(section.link), big);
            const Fields table(read(section.offset, qint64(section.size)), big);
            for (qint64 at = 0; at + symbolSize <= table.size(); at += symbolSize) {
                const QByteArray name = text.text(table.u32(at));
                const quint8 kind = quint8(table.number(at + (wide ? 4 : 12), 1)) & 15;
                const quint16 owner = table.u16(at + (wide ? 6 : 14));
                const quint64 value = table.number(at + (wide ? 8 : 4), word), length = table.number(at + (wide ? 16 : 8), word);
                // 3 и 4 это сами секции и имена исходников, прыгать к ним незачем.
                if (name.isEmpty() || kind == 3 || kind == 4 || (wanted == 11 && seen.contains(name)))
                    continue;
                seen.insert(name);
                BinaryItem item{readable(name), value, -1, qint64(length), {}};
                if (owner == 0) {
                    item.detail = QStringLiteral("import");
                } else {
                    item.detail = kind == 2 ? QStringLiteral("function") : kind == 1 ? QStringLiteral("object") : kind == 6 ? QStringLiteral("thread local")
                                                                                                                           : QStringLiteral("label");
                    const bool empty = owner < list.size() && list[owner].type == 8;
                    // В .o адресов ещё нет, там value это смещение внутри секции.
                    if (type == 1 && owner < list.size() && !empty)
                        item.offset = list[owner].offset + qint64(value);
                    else if (!empty && kind != 6 && owner != 0xfff1)
                        item.offset = toOffset(value);
                    if (item.offset >= size)
                        item.offset = -1;
                }
                symbols.append(item);
            }
        }
    }
}

void Binary::parsePe(const Read &read, qint64 size)
{
    qint64 textLeft = size;
    const qint64 start = Fields(read(0x3c, 4)).u32(0);
    const Fields header(read(start, 24));
    if (header.size() < 24 || header.u32(0) != 0x4550)
        return;
    const quint16 sectionCount = header.u16(6), optionalSize = header.u16(20), flags = header.u16(22);
    const Fields optional(read(start + 24, optionalSize));
    const quint16 magic = optional.u16(0);
    if (magic != 0x10b && magic != 0x20b)
        return;
    const bool wide = magic == 0x20b;
    arch = archOf(header.u16(4));
    const int word = wide ? 8 : 4;
    const quint64 base = wide ? optional.u64(24) : optional.u32(28);
    const quint32 entryPoint = optional.u32(16);
    entry = entryPoint ? base + entryPoint : 0;
    const quint16 subsystem = optional.u16(68);

    format = wide ? QStringLiteral("PE32+") : QStringLiteral("PE32");
    const QString kind = flags & 0x2000 ? QStringLiteral("DLL") : subsystem == 2 ? QStringLiteral("Windows application, GUI")
        : subsystem == 3 ? QStringLiteral("Windows application, console") : subsystem >= 10 && subsystem <= 13 ? QStringLiteral("UEFI") 
        : subsystem == 1 ? QStringLiteral("Windows driver") : QStringLiteral("subsystem ") + QString::number(subsystem);
    info << qMakePair(QStringLiteral("Format"), format) << qMakePair(QStringLiteral("Machine"), machineName(header.u16(4)))
         << qMakePair(QStringLiteral("Type"), kind) << qMakePair(QStringLiteral("Image base"), hex(base));

    // Длинные имена и символы COFF: их кладут MinGW и Go, Microsoft давно нет.
    const qint64 coff = header.u32(12);
    const qint64 coffCount = coff > 0 && coff < size ? qMin<qint64>(header.u32(16), (size - coff) / 18) : 0;
    QByteArray longNames;
    if (coff > 0 && coff < size) {
        const qint64 at = coff + coffCount * 18;
        longNames = read(at, Fields(read(at, 4)).u32(0));
    }
    const Fields names(longNames);

    const Fields all(read(start + 24 + optionalSize, qint64(sectionCount) * 40));
    m_mappings.append({base, 0, optional.u32(60)});
    for (qint64 at = 0; at + 40 <= all.size(); at += 40) {
        const QByteArray header = read(start + 24 + optionalSize + at, 8);
        QByteArray name = Fields(header).text(0);
        if (name.startsWith('/'))
            name = names.text(name.mid(1).toUInt());
        const quint32 memorySize = all.u32(at + 8), rva = all.u32(at + 12), fileSize = all.u32(at + 16), offset = all.u32(at + 20), rights = all.u32(at + 36);
        QString detail = rights & 0x40000000 ? QStringLiteral("R") : QString();
        detail += rights & 0x80000000 ? QStringLiteral("W") : QString();
        detail += rights & 0x20000000 ? QStringLiteral("X") : QString();
        // Хвост секции до круглого размера это набивка, в память она не попадает.
        const quint32 used = memorySize ? qMin(memorySize, fileSize) : fileSize;
        sections.append({QString::fromUtf8(name), base + rva, fileSize ? qint64(offset) : -1, qint64(fileSize ? used : memorySize), detail});
        m_mappings.append({base + rva, offset, fileSize});
    }

    const int directories = wide ? 112 : 96;
    const auto directory = [&](int index) {
        return index < int(optional.u32(directories - 4)) ? qMakePair(optional.u32(directories + index * 8), optional.u32(directories + index * 8 + 4))
                                                          : qMakePair(0u, 0u);
    };
    const auto at = [&](quint32 rva) { return toOffset(base + rva); };

    if (const auto [rva, length] = directory(0); rva) {
        const Fields table(read(at(rva), 40));
        const quint32 count = quint32(qMin<qint64>(table.u32(24), size / 4));
        const Fields functions(read(at(table.u32(28)), qMin<qint64>(table.u32(20), size / 4) * 4));
        const Fields texts(read(at(table.u32(32)), qint64(count) * 4)), ordinals(read(at(table.u32(36)), qint64(count) * 2));
        for (quint32 i = 0; i < count && qint64(i) * 4 < texts.size(); ++i) {
            const quint32 function = functions.u32(qint64(ordinals.u16(qint64(i) * 2)) * 4);
            // Адрес внутри самой таблицы экспорта это не код, а отсылка в другую DLL.
            const bool forwarded = function >= rva && function - rva < length;
            symbols.append({readable(readText(read, at(texts.u32(qint64(i) * 4)), &textLeft)), base + function, at(function), 0,
                            forwarded ? QStringLiteral("export, forwarded") : QStringLiteral("export")});
        }
    }
    if (const auto [rva, length] = directory(1); rva) {
        // Импортов не может быть больше, чем слов в файле. Иначе таблицы закольцованы нарочно.
        qint64 left = size / word;
        for (qint64 row = at(rva); row >= 0 && left > 0; row += 20) {
            const Fields entry(read(row, 20));
            if (entry.size() < 20 || entry.u32(12) == 0)
                break;
            const QString library = QString::fromUtf8(readText(read, at(entry.u32(12)), &textLeft));
            info << qMakePair(QStringLiteral("Library"), library);
            const quint32 lookup = entry.u32(0) ? entry.u32(0) : entry.u32(16);
            for (quint32 slot = 0; left-- > 0; ++slot) {
                const quint64 value = Fields(read(at(lookup + slot * word), word)).number(0, word);
                if (value == 0)
                    break;
                const bool byNumber = value >> (word * 8 - 1);
                const QString name = byNumber ? QStringLiteral("#%1").arg(value & 0xffff) : readable(readText(read, at(quint32(value) + 2), &textLeft));
                symbols.append({name, base + entry.u32(16) + slot * word, -1, 0, QStringLiteral("import, ") + library});
                slotNames.insert(symbols.last().address, name);
            }
        }
    }

    const Fields table(read(coff, coffCount * 18));
    const QByteArray raw = read(coff, coffCount * 18);
    for (qint64 row = 0; row + 18 <= table.size(); row += 18 * (1 + qint64(table.number(row + 17, 1)))) {
        const quint16 owner = table.u16(row + 12);
        const quint8 storage = quint8(table.number(row + 16, 1));
        // 2 внешний, 3 статический. Остальное это файлы, секции и отладка.
        if ((storage != 2 && storage != 3) || owner == 0 || owner > sections.size())
            continue;
        const QByteArray name = table.u32(row) == 0 ? names.text(table.u32(row + 4)) : Fields(raw.mid(row, 8)).text(0);
        if (name.isEmpty() || name.startsWith('.'))
            continue;
        const quint64 address = sections[owner - 1].address + table.u32(row + 8);
        symbols.append({readable(name), address, toOffset(address), 0, table.u16(row + 14) == 0x20 ? QStringLiteral("function") : QStringLiteral("label")});
    }
}

void Binary::sortSymbols()
{
    std::stable_sort(symbols.begin(), symbols.end(), [](const BinaryItem &a, const BinaryItem &b) { return a.name < b.name; });
    for (qsizetype i = 0; i < symbols.size(); ++i) {
        if (symbols[i].offset >= 0)
            m_byOffset << i;
        else if (symbols[i].address && !symbols[i].detail.startsWith(QStringLiteral("import")))
            m_inMemory.insert(symbols[i].address, i);
    }
    std::stable_sort(m_byOffset.begin(), m_byOffset.end(), [this](qsizetype a, qsizetype b) { return symbols[a].offset < symbols[b].offset; });
}

qint64 Binary::toOffset(quint64 address) const
{
    // С конца: у PE первым идёт отображение заголовков, секции важнее.
    for (auto it = m_mappings.crbegin(); it != m_mappings.crend(); ++it) {
        if (address >= it->address && address - it->address < it->size)
            return it->offset + qint64(address - it->address);
    }
    return -1;
}

bool Binary::toAddress(qint64 offset, quint64 *address) const
{
    for (auto it = m_mappings.crbegin(); it != m_mappings.crend(); ++it) {
        if (offset >= it->offset && quint64(offset - it->offset) < it->size) {
            *address = it->address + quint64(offset - it->offset);
            return true;
        }
    }
    return false;
}

const BinaryItem *Binary::section(qint64 offset) const
{
    for (const BinaryItem &item : sections) {
        if (item.offset >= 0 && offset >= item.offset && offset - item.offset < item.size)
            return &item;
    }
    return nullptr;
}

QString Binary::symbolAt(qint64 offset) const
{
    auto it = std::upper_bound(m_byOffset.begin(), m_byOffset.end(), offset, [this](qint64 value, qsizetype i) { return value < symbols[i].offset; });
    while (it != m_byOffset.begin()) {
        const BinaryItem &symbol = symbols[*--it];
        const qint64 inside = offset - symbol.offset;
        if (inside == 0)
            return symbol.name;
        // Метка без размера: сколько она занимает, неизвестно, гадать не будем и смотрим дальше.
        if (symbol.size == 0)
            continue;
        return inside < symbol.size ? symbol.name + QStringLiteral("+") + hex(quint64(inside)) : QString();
    }
    return {};
}

QString Binary::symbolByAddress(quint64 address) const
{
    const auto it = m_inMemory.constFind(address);
    return it == m_inMemory.constEnd() ? QString() : symbols[*it].name;
}

const BinaryItem *Binary::find(const QString &name) const
{
    for (const QList<BinaryItem> *list : {&symbols, &sections}) {
        for (const BinaryItem &item : *list) {
            if (item.name == name && item.offset >= 0)
                return &item;
        }
    }
    return nullptr;
}

QList<BinaryItem> findStrings(const Binary &binary, const Binary::Read &read)
{
    QList<BinaryItem> found;
    for (const BinaryItem &section : binary.sections) {
        // В коде случайные байты постоянно складываются в "AWAVAUATS", а в незагружаемом одна отладка.
        if (section.offset < 0 || section.isCode() || section.detail.startsWith(QStringLiteral("not")))
            continue;
        const QByteArray data = read(section.offset, section.size);
        qsizetype start = 0;
        for (qsizetype i = 0; i <= data.size(); ++i) {
            const uchar c = i < data.size() ? uchar(data[i]) : 0;
            // Старшие байты пропускаем как часть UTF-8, правильность проверим на всей строке.
            if ((c >= 0x20 && c != 0x7f) || c == '\t' || c == '\n')
                continue;
            if (c == 0 && i - start >= 4) {
                const QByteArray piece = data.mid(start, i - start);
                if (piece.isValidUtf8()) {
                    QString text = QString::fromUtf8(piece);
                    text.replace(u'\n', QStringLiteral("\\n")).replace(u'\t', QStringLiteral("\\t"));
                    found.append({text, section.address + quint64(start), section.offset + start, piece.size(), section.name});
                }
            }
            start = i + 1;
        }
    }
    return found;
}
