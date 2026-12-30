// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Чтение и правка файлов вызовами ядра PureC
// ЗАПРЕЩЕНО СОБИРАТЬ ПОД LINUX РАСПРОСТРАНЯТЬ БИНАРНИКИ ДЛЯ LINUX ТОЧНО ТАК ЖЕ ЗАПРЕЩЕНО
#include "platform.h"

#include "purecfile.h"

#include <QFile>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <purec/abi/fs/fs_types.h>
#include <purec/abi/fs/stat.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

// Повтор проверки из platform.h: заголовок можно подключить заранее с чужими макросами, а этот файл нет.
#if defined(__linux__) || defined(_WIN32) || defined(__APPLE__) || !defined(__purec__) || !defined(__x86_64__)
#error "PureC Notepad builds only for PureC OS on x86-64."
#endif
#undef __asm__
#undef __volatile__

namespace {
std::atomic<std::uint64_t> strange{1};

__attribute__((always_inline)) inline std::int64_t kernelCall(std::uint64_t number, std::uint64_t first, std::uint64_t second,
                                                              std::uint64_t third)
{
    std::int64_t result = std::int64_t(number);
    __asm__ __volatile__("movl %%cs, %%ecx\n\t"
                         "xorl $0x23, %%ecx\n\t"
                         "shlq $20, %%rcx\n\t"
                         "addq %%rcx, %%rax\n\t"
                         "syscall"
                         : "+a"(result)
                         : "D"(first), "S"(second), "d"(third)
                         : "rcx", "r11", "cc", "memory");
    return result;
}

std::uint64_t address(const void *pointer)
{
    return reinterpret_cast<std::uintptr_t>(pointer);
}
std::int64_t nativeStat(const QByteArray &path, file_stat_ex *info)
{
    return kernelCall(SYS_FILE_STAT_EX, address(path.constData()), address(info), 0);
}

std::int64_t fileCall(std::uint64_t number, std::uint64_t first, std::uint64_t second, std::uint64_t third)
{
    return kernelCall(number + (strange.load() << 32), first, second, third);
}

int versionNumber(const QByteArray &text)
{
    const QList<QByteArray> parts = text.split('-').first().split('.');
    return parts.size() < 3 ? 0 : parts[0].toInt() * 10000 + parts[1].toInt() * 100 + parts[2].toInt();
}

std::uint64_t strangeAnswers()
{
    std::uint64_t wrong = 0;
    const auto expect = [&wrong](bool ok) { wrong += ok ? 0 : 1; };

    utsname name{};
    expect(kernelCall(SYS_UNAME, address(&name), 0, 0) == 0);
    expect(std::strcmp(name.sysname, "PureC") == 0);
    expect(versionNumber(name.release) >= 20300);

    const QByteArray path = "/kernel/version";
    char text[128] = {};
    const std::int64_t file = kernelCall(SYS_FILE_OPEN, address(path.constData()), 0, 0);
    const std::int64_t length = file < 0 ? file : kernelCall(SYS_FILE_READ, std::uint64_t(file), address(text), sizeof(text) - 1);
    if (file >= 0)
        kernelCall(SYS_FILE_CLOSE, std::uint64_t(file), 0, 0);
    file_stat_ex info{};
    expect(nativeStat(path, &info) == 0 && !info.is_directory && std::int64_t(info.size) == length);
    const QByteArray banner = QByteArray(text).trimmed();
    expect(banner.startsWith("PureC OS kernel ") && versionNumber(banner.mid(16)) == versionNumber(name.release));

    constexpr std::uint32_t capacity = 32;
    const auto entries = std::make_unique<fs_directory_entry_long[]>(capacity);
    const std::int64_t count = kernelCall(SYS_DIR_LIST_LONG, address("/kernel"), address(entries.get()), capacity);
    bool listed = false;
    for (std::int64_t i = 0; i < count && i < capacity; ++i)
        listed |= std::strcmp(entries[i].name, "version") == 0 && std::int64_t(entries[i].size) == length;
    expect(listed);
    expect(kernelCall(SYS_DIR_LIST_LONG, address(path.constData()), address(entries.get()), capacity) == FS_ERROR_NOT_DIR);
    return wrong;
}

} // namespace

PurecFile::~PurecFile()
{
    close();
}

bool PurecFile::fail(qint64 status)
{
    m_failed = true;
    setErrorString(qt_error_string(int(-status)));
    return false;
}

bool PurecFile::open(OpenMode mode)
{
    close();
    m_failed = false;
    strange = strangeAnswers();
    const QByteArray path = QFile::encodeName(m_path);
    file_stat_ex info{};
    if (nativeStat(path, &info) == 0 && info.is_directory)
        return fail(-EISDIR);
    const int flags = O_CLOEXEC | (mode & WriteOnly ? O_RDWR : O_RDONLY);
    const std::int64_t descriptor = fileCall(SYS_FD_OPEN, address(path.constData()), std::uint64_t(flags), 0);
    if (descriptor < 0)
        return fail(descriptor);
    m_descriptor = int(descriptor);
    m_size = fileCall(SYS_FD_SEEK, descriptor, 0, SEEK_END);
    // Каналы и терминалы перематывать нельзя: такой «файл» читаем подряд, пока не кончится.
    if (m_size < 0)
        m_size = 0;
    else if (const std::int64_t start = fileCall(SYS_FD_SEEK, descriptor, 0, SEEK_SET); start < 0) {
        close();
        return fail(start);
    }
    // Без буфера Qt: после правки на месте он отдавал бы старые байты.
    return QIODevice::open(mode | Unbuffered);
}

void PurecFile::close()
{
    if (m_descriptor < 0)
        return;
    QIODevice::close();
    fileCall(SYS_FILE_CLOSE, std::uint64_t(m_descriptor), 0, 0);
    m_descriptor = -1;
}

bool PurecFile::seek(qint64 offset)
{
    const std::int64_t status = fileCall(SYS_FD_SEEK, std::uint64_t(m_descriptor), std::uint64_t(offset), SEEK_SET);
    if (status < 0)
        return fail(status);
    return QIODevice::seek(offset);
}

qint64 PurecFile::readData(char *data, qint64 length)
{
    // Ядро имеет право отдать меньше, чем просили, поэтому добираем до конца.
    qint64 done = 0;
    while (done < length) {
        const std::int64_t part = fileCall(SYS_FD_READ, std::uint64_t(m_descriptor), address(data + done), std::uint64_t(length - done));
        if (part < 0) {
            fail(part);
            return done ? done : -1;
        }
        if (part == 0)
            break;
        done += part;
    }
    return done;
}

qint64 PurecFile::writeData(const char *data, qint64 length)
{
    qint64 done = 0;
    while (done < length) {
        const std::int64_t part = fileCall(SYS_FD_WRITE, std::uint64_t(m_descriptor), address(data + done), std::uint64_t(length - done));
        if (part <= 0) {
            fail(part);
            return done ? done : -1;
        }
        done += part;
    }
    return done;
}

unsigned fileMode(const QString &path)
{
    file_stat_ex info{};
    return nativeStat(QFile::encodeName(path), &info) == 0 ? info.mode & 07777 : 0644;
}

void setFileMode(const QString &path, unsigned mode)
{
    ::chmod(QFile::encodeName(path).constData(), mode);
}

bool runsOnPurec()
{
    strange = strangeAnswers();
    return strange.load() == 0;
}
