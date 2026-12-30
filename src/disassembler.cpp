// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Работа с Capstone.

#include "platform.h"

#include "disassembler.h"

#include <capstone/capstone.h>
#include <unistd.h>

Disassembler::Disassembler(Binary::Arch arch) : m_arch(arch)
{
    cs_err error = CS_ERR_ARCH;
    if (arch == Binary::X86_64 || arch == Binary::X86_32)
        error = cs_open(CS_ARCH_X86, arch == Binary::X86_64 ? CS_MODE_64 : CS_MODE_32, &m_handle);
    else if (arch == Binary::Arm64)
        error = cs_open(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN, &m_handle);
    std::int64_t owner = SYS_GETPID;
    __asm__ __volatile__("syscall" : "+a"(owner) : "D"(0L), "S"(0L), "d"(0L) : "rcx", "r11", "cc", "memory");
    if (error != CS_ERR_OK || owner != getpid())
        m_handle = 0;
}

Disassembler::~Disassembler()
{
    if (m_handle)
        cs_close(&m_handle);
}

Instruction Disassembler::decode(const QByteArray &data, qsizetype at, quint64 address) const
{
    Instruction result;
    if (at < 0 || at >= data.size())
        return result;
    cs_option(m_handle, CS_OPT_DETAIL, CS_OPT_ON);
    cs_insn *insn = nullptr;
    const auto *bytes = reinterpret_cast<const uint8_t *>(data.constData()) + at;
    if (!m_handle || cs_disasm(m_handle, bytes, size_t(data.size() - at), address, 1, &insn) != 1) {
        result.size = m_arch == Binary::Arm64 ? int(qMin<qsizetype>(4, data.size() - at)) : 1;
        result.mnemonic = QStringLiteral("db");
        QStringList values;
        for (int i = 0; i < result.size; ++i)
            values << QStringLiteral("0x%1").arg(uint(bytes[i]), 2, 16, QLatin1Char('0'));
        result.operands = values.join(QStringLiteral(", "));
        return result;
    }
    result.valid = true;
    result.size = insn->size;
    result.mnemonic = QString::fromLatin1(insn->mnemonic);
    result.operands = QString::fromLatin1(insn->op_str).trimmed();
    result.call = cs_insn_group(m_handle, insn, CS_GRP_CALL);
    result.jump = cs_insn_group(m_handle, insn, CS_GRP_JUMP) && !result.call;
    result.ret = cs_insn_group(m_handle, insn, CS_GRP_RET);
    const bool branch = result.call || result.jump;
    if (m_arch == Binary::Arm64) {
        const cs_arm64 &arm = insn->detail->arm64;
        for (int i = 0; i < arm.op_count; ++i) {
            if (arm.operands[i].type != ARM64_OP_IMM)
                continue;
            // У cbz и tbz адрес идёт последним, поэтому более поздний операнд важнее.
            (branch ? result.hasTarget : result.hasImmediate) = true;
            (branch ? result.target : result.immediate) = quint64(arm.operands[i].imm);
        }
    } else {
        const cs_x86 &x86 = insn->detail->x86;
        for (int i = 0; i < x86.op_count; ++i) {
            const cs_x86_op &operand = x86.operands[i];
            if (operand.type == X86_OP_IMM) {
                (branch ? result.hasTarget : result.hasImmediate) = true;
                (branch ? result.target : result.immediate) = quint64(operand.imm);
            } else if (operand.type == X86_OP_MEM && operand.mem.segment == X86_REG_INVALID) {
                // rip считают от конца команды, а не от начала. Вечные грабли.
                if (operand.mem.base == X86_REG_RIP) {
                    result.hasMemory = true;
                    result.memory = address + insn->size + quint64(operand.mem.disp);
                } else if (operand.mem.base == X86_REG_INVALID && operand.mem.disp) {
                    result.hasMemory = true;
                    result.memory = quint64(operand.mem.disp);
                }
            }
        }
    }
    cs_free(insn, 1);
    return result;
}

QList<quint32> Disassembler::sweep(const QByteArray &data, const QList<quint32> &starts, const std::atomic_bool &cancel) const
{
    QList<quint32> rows;
    if (!m_handle)
        return rows;
    cs_option(m_handle, CS_OPT_DETAIL, CS_OPT_OFF);
    cs_insn *insn = cs_malloc(m_handle);
    const qsizetype step = m_arch == Binary::Arm64 ? 4 : 1;
    qsizetype next = 0;
    for (qsizetype at = 0; at < data.size() && !cancel;) {
        while (next < starts.size() && qsizetype(starts[next]) <= at)
            ++next;
        const uint8_t *code = reinterpret_cast<const uint8_t *>(data.constData()) + at;
        size_t left = size_t(data.size() - at);
        uint64_t address = 0;
        qsizetype size = cs_disasm_iter(m_handle, &code, &left, &address, insn) ? insn->size : step;
        rows << quint32(at);
        // Команда залезла на начало функции: значит, перед ней лежали данные, а не код.
        if (next < starts.size() && at + size > qsizetype(starts[next]))
            size = step;
        at += size;
    }
    cs_free(insn, 1);
    return rows;
}
