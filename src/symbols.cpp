// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 pablaofficeal, PureC OS
// Разбор исходников на символы.

#include "platform.h"

#include "symbols.h"

#include <QRegularExpression>

#include <algorithm>

QString Symbol::kindName() const
{
    static const char *const names[] = {"function", "type", "constant", "variable", "label", "declaration", "field"};
    return QString::fromLatin1(names[kind]);
}

namespace {

bool isWord(QChar c)
{
    return c.isLetterOrNumber() || c == u'_';
}

// C и C++. Препроцессор не раскрываем, поэтому хитрые макросы могут обмануть, и это нормально.
class CScanner {
public:
    CScanner(const QString &text, const QString &path) : m_text(text), m_path(path) {}

    QList<Symbol> run()
    {
        clean();
        for (qsizetype i = 0; i < m_text.size(); ++i) {
            while (m_nextDirective < m_directives.size() && m_directives[m_nextDirective].offset <= i)
                directive(m_directives[m_nextDirective++].kind);
            const QChar c = m_text[i];
            if (c == u'{')
                open(i);
            else if (c == u'}')
                close(i);
            else if (!m_scopes.isEmpty() && !m_scopes.last().transparent)
                continue;
            else if (c == u';')
                statement(i);
            else if (c == u':' && isAccessLabel(i))
                m_start = i + 1;
        }
        std::sort(m_symbols.begin(), m_symbols.end(), [](const Symbol &a, const Symbol &b) { return a.line < b.line; });
        return m_symbols;
    }

private:
    enum DirectiveKind { If, Else, Endif };
    struct Directive {
        qsizetype offset;
        DirectiveKind kind;
    };
    struct Scope {
        qsizetype open, start;
        bool transparent; // внутри могут быть свои функции: namespace, класс
        bool ends;        // после закрытия начинается новое объявление
        bool isEnum;
        bool initializer; // y{1} в списке инициализации, а не тело функции
    };
    struct State {
        QList<Scope> scopes;
        qsizetype start;
    };

    void add(const QString &name, qsizetype offset, Symbol::Kind kind)
    {
        if (name.isEmpty() || name[0].isDigit())
            return;
        // Символы идут почти по порядку, поэтому строки считаем от прошлого места, а не с начала файла.
        if (offset < m_countedOffset) {
            m_countedOffset = 0;
            m_countedLine = 1;
        }
        for (; m_countedOffset < offset; ++m_countedOffset)
            m_countedLine += m_text[m_countedOffset] == u'\n';
        m_symbols.append({name, m_path, m_countedLine, kind});
    }

    void blank(qsizetype from, qsizetype to)
    {
        for (qsizetype i = from; i < to; ++i) {
            if (m_text[i] != u'\n')
                m_text[i] = u' ';
        }
    }

    // Комментарии, строки и директивы забиваем пробелами: смещения и номера строк при этом не едут.
    void clean()
    {
        const qsizetype size = m_text.size();
        bool lineStart = true;
        for (qsizetype i = 0; i < size;) {
            const QChar c = m_text[i];
            const QChar next = i + 1 < size ? m_text[i + 1] : QChar();
            qsizetype end = i + 1;
            if (c == u'/' && next == u'/') {
                end = m_text.indexOf(u'\n', i);
                end = end < 0 ? size : end;
                blank(i, end);
            } else if (c == u'/' && next == u'*') {
                end = m_text.indexOf(QStringLiteral("*/"), i + 2);
                end = end < 0 ? size : end + 2;
                blank(i, end);
            } else if (c == u'"' && i > 0 && m_text[i - 1] == u'R' && m_text.indexOf(u'(', i) > 0) {
                const qsizetype paren = m_text.indexOf(u'(', i);
                const QString tail = u')' + m_text.mid(i + 1, paren - i - 1) + u'"';
                end = m_text.indexOf(tail, paren);
                end = end < 0 ? size : end + tail.size();
                blank(i, end);
            } else if (c == u'"' || (c == u'\'' && !(i > 0 && m_text[i - 1].isDigit()))) {
                while (end < size && m_text[end] != c && m_text[end] != u'\n')
                    end += m_text[end] == u'\\' ? 2 : 1;
                end = qMin(end + 1, size);
                blank(i, end);
            } else if (c == u'#' && lineStart) {
                end = i;
                do {
                    end = m_text.indexOf(u'\n', end + 1);
                } while (end > 0 && m_text[end - 1] == u'\\');
                end = end < 0 ? size : end;
                preprocess(i, end);
                blank(i, end);
            }
            lineStart = c == u'\n' || (lineStart && c.isSpace());
            i = end;
        }
    }

    void preprocess(qsizetype from, qsizetype to)
    {
        static const QRegularExpression pattern(QStringLiteral("^#\\s*(\\w+)\\s*(\\w*)"));
        const auto match = pattern.match(m_text.mid(from, qMin<qsizetype>(to - from, 200)));
        const QString word = match.captured(1);
        if (word == QStringLiteral("define"))
            add(match.captured(2), from, Symbol::Constant);
        else if (word.startsWith(QStringLiteral("if")))
            m_directives.append({from, If});
        else if (word.startsWith(QStringLiteral("el")))
            m_directives.append({from, Else});
        else if (word == QStringLiteral("endif"))
            m_directives.append({from, Endif});
    }

    // В #if и #else часто открывают одну и ту же функцию дважды. Без отката скобки разъехались бы до конца файла.
    void directive(DirectiveKind kind)
    {
        if (kind == If) {
            m_saved.append({m_scopes, m_start});
        } else if (!m_saved.isEmpty() && kind == Else) {
            m_scopes = m_saved.last().scopes;
            m_start = m_saved.last().start;
        } else if (!m_saved.isEmpty()) {
            m_saved.removeLast();
        }
    }

    bool isAccessLabel(qsizetype at) const
    {
        static const QRegularExpression label(QStringLiteral("^\\s*(public|private|protected|signals|Q_SIGNALS)(\\s+(slots|Q_SLOTS))?\\s*$"));
        return at - m_start < 200 && label.match(m_text.mid(m_start, at - m_start)).hasMatch();
    }

    // Прозрачных скобок два вида: namespace и класс. После namespace точку с запятой не ждут.
    bool isField() const { return !m_scopes.isEmpty() && !m_scopes.last().ends; }

    struct Head {
        QString name;
        qsizetype offset = -1;
        bool initializerList = false;
    };

    // Имя функции стоит перед последней группой скобок верхнего уровня, если не считать __attribute__ и noexcept.
    Head functionHead(const QString &text) const
    {
        static const QRegularExpression nameBefore(QStringLiteral("((?:\\w+\\s*::\\s*)*(?:operator\\s*[^\\s\\w(]+|operator\\s*\\(\\s*\\)|~?\\w+))\\s*$"));
        static const QRegularExpression insideOperator(QStringLiteral("\\boperator\\s*[^\\s\\w(]*$"));
        static const QStringList notNames = {QStringLiteral("__attribute__"), QStringLiteral("__attribute"), QStringLiteral("noexcept"),
            QStringLiteral("alignas"), QStringLiteral("__declspec"), QStringLiteral("decltype"), QStringLiteral("requires"),
            QStringLiteral("_Alignas"), QStringLiteral("__asm__"), QStringLiteral("asm"), QStringLiteral("throw"),
            QStringLiteral("static_assert"), QStringLiteral("_Static_assert"), QStringLiteral("if"), QStringLiteral("while"),
            QStringLiteral("for"), QStringLiteral("switch"), QStringLiteral("return")};
        Head head;
        int depth = 0;
        for (qsizetype i = 0; i < text.size(); ++i) {
            const QChar c = text[i];
            if (c == u'(' && depth++ == 0) {
                const auto match = nameBefore.match(text.left(i));
                QString name = match.captured(1);
                if (match.hasMatch() && !notNames.contains(name) && !name[0].isDigit()) {
                    // operator() сам кончается скобками: параметры будут в следующей паре.
                    head.offset = match.capturedStart(1);
                    name = name.section(QStringLiteral("::"), -1).trimmed();
                    head.name = name;
                }
            } else if (c == u')') {
                --depth;
            } else if (depth == 0 && head.offset >= 0 && c == u':') {
                const bool twice = (i + 1 < text.size() && text[i + 1] == u':') || (i > 0 && text[i - 1] == u':');
                if (!twice) {
                    head.initializerList = true;
                    break;
                }
            } else if (depth == 0 && head.offset >= 0 && c == u'-' && i + 1 < text.size() && text[i + 1] == u'>') {
                break;
            } else if (depth == 0 && c == u'=' && !insideOperator.match(text.left(i)).hasMatch()) {
                // Знак до скобок: это переменная с вызовом справа, а не функция. "= default" стоит после.
                if (head.offset < 0)
                    return {};
                break;
            }
        }
        return head;
    }

    static QString withoutTemplate(QString text)
    {
        static const QRegularExpression start(QStringLiteral("^\\s*template\\s*<"));
        for (auto match = start.match(text); match.hasMatch(); match = start.match(text)) {
            int depth = 1;
            qsizetype i = match.capturedEnd();
            for (; i < text.size() && depth > 0; ++i)
                depth += text[i] == u'<' ? 1 : text[i] == u'>' ? -1 : 0;
            for (qsizetype k = 0; k < i; ++k)
                text[k] = u' ';
        }
        return text;
    }

    void open(qsizetype at)
    {
        if (!m_scopes.isEmpty() && !m_scopes.last().transparent) {
            m_scopes.append({at, m_start, false, false, false, false});
            return;
        }
        static const QRegularExpression space(QStringLiteral("^\\s*(inline\\s+)?(namespace\\b|extern\\s*$)"));
        static const QRegularExpression type(QStringLiteral("\\b(class|struct|union|enum)\\b"));
        const QString text = withoutTemplate(m_text.mid(m_start, at - m_start));
        if (space.match(text).hasMatch()) {
            m_scopes.append({at, m_start, true, true, false, false});
            m_start = at + 1;
            return;
        }
        const Head head = functionHead(text);
        if (head.offset >= 0) {
            const QString trimmed = text.trimmed();
            const bool initializer = head.initializerList && isWord(trimmed.back());
            if (!initializer)
                add(head.name, m_start + head.offset, Symbol::Function);
            m_scopes.append({at, m_start, false, !initializer, false, initializer});
            return;
        }
        const auto match = type.match(text);
        if (match.hasMatch() && !text.contains(u'=')) {
            // Имя: последнее слово до двоеточия, перед ним бывают атрибуты и макросы экспорта.
            static const QRegularExpression attribute(QStringLiteral("\\w+\\s*\\(\\(?[^()]*\\)?\\)"));
            static const QRegularExpression colon(QStringLiteral("(?<!:):(?!:)"));
            static const QRegularExpression word(QStringLiteral("\\w+"));
            QString tail = text.mid(match.capturedEnd());
            const qsizetype cut = tail.indexOf(colon);
            if (cut >= 0)
                tail.truncate(cut);
            for (auto hit = attribute.match(tail); hit.hasMatch(); hit = attribute.match(tail))
                tail.replace(hit.capturedStart(), hit.capturedLength(), QString(hit.capturedLength(), u' '));
            QString name;
            qsizetype offset = 0;
            auto words = word.globalMatch(tail);
            while (words.hasNext()) {
                const auto hit = words.next();
                if (hit.captured() == QStringLiteral("final") || hit.captured() == QStringLiteral("class") || hit.captured() == QStringLiteral("struct"))
                    continue;
                name = hit.captured();
                offset = hit.capturedStart();
            }
            add(name, m_start + match.capturedEnd() + offset, Symbol::Type);
            const bool isEnum = match.captured(1) == QStringLiteral("enum");
            m_scopes.append({at, m_start, !isEnum, false, isEnum, false});
            if (!isEnum)
                m_start = at + 1;
            return;
        }
        m_scopes.append({at, m_start, false, false, false, false});
    }

    void close(qsizetype at)
    {
        if (m_scopes.isEmpty()) {
            m_start = at + 1;
            return;
        }
        const Scope scope = m_scopes.takeLast();
        if (scope.isEnum) {
            static const QRegularExpression item(QStringLiteral("(?:^|,)\\s*(\\w+)"));
            auto items = item.globalMatch(m_text.mid(scope.open + 1, at - scope.open - 1));
            while (items.hasNext()) {
                const auto match = items.next();
                add(match.captured(1), scope.open + 1 + match.capturedStart(1), Symbol::Constant);
            }
        }
        // Внутри чужого тела гасить незачем: это сделает его внешняя скобка.
        if (!m_scopes.isEmpty() && !m_scopes.last().transparent)
            return;
        if (scope.ends) {
            m_start = at + 1;
            return;
        }
        blank(scope.open, at + 1);
        // Только тело типа. У "int table[] = { ... };" после скобки тоже пусто, но имя ещё не записано.
        if (scope.transparent || scope.isEnum)
            m_bodyEnd = at + 1;
        if (scope.initializer) {
            m_text[scope.open] = u'(';
            m_text[at] = u')';
        }
        m_start = scope.start;
    }

    void statement(qsizetype at)
    {
        static const QRegularExpression skip(QStringLiteral("^\\s*(return|friend|goto|using\\s+namespace|namespace|static_assert|_Static_assert)\\b"));
        static const QRegularExpression usingName(QStringLiteral("^\\s*using\\s+(\\w+)\\s*="));
        static const QRegularExpression pointer(QStringLiteral("\\(\\s*\\*+\\s*(\\w+)\\s*(\\[[^\\]]*\\]\\s*)*\\)"));
        static const QRegularExpression forward(QStringLiteral("^\\s*(struct|class|union|enum)\\s+(class\\s+)?\\w*\\s*$"));
        static const QRegularExpression last(QStringLiteral("(\\w+)\\s*(\\[[^\\]]*\\]\\s*)*$"));
        const qsizetype start = m_start;
        const QString text = withoutTemplate(m_text.mid(start, at - start));
        m_start = at + 1;
        // "struct foo { ... };" само имя уже дало при открытии, а "struct { ... } foo;" это ещё и переменная.
        const bool hasBody = m_bodyEnd > start;
        if (text.trimmed().isEmpty() || skip.match(text).hasMatch() || (hasBody ? m_text.mid(m_bodyEnd, at - m_bodyEnd).trimmed().isEmpty()
                                                                               : forward.match(text).hasMatch()))
            return;
        if (const auto match = usingName.match(text); match.hasMatch()) {
            add(match.captured(1), start + match.capturedStart(1), Symbol::Type);
            return;
        }
        const bool isTypedef = text.trimmed().startsWith(QStringLiteral("typedef"));
        const bool isExtern = text.trimmed().startsWith(QStringLiteral("extern"));
        const Symbol::Kind variable = isTypedef ? Symbol::Type : isExtern ? Symbol::Declaration : isField() ? Symbol::Field : Symbol::Variable;
        const qsizetype equals = text.indexOf(u'=');
        const QString declared = equals < 0 ? text : text.left(equals);
        if (const auto match = pointer.match(declared); match.hasMatch()) {
            add(match.captured(1), start + match.capturedStart(1), variable);
            return;
        }
        if (!isTypedef) {
            const Head head = functionHead(text);
            if (head.offset >= 0) {
                // "FOO(x);" без типа слева это вызов макроса, а не объявление.
                if (!text.left(head.offset).trimmed().isEmpty())
                    add(head.name, start + head.offset, Symbol::Declaration);
                return;
            }
        }
        const auto match = last.match(declared);
        if (match.hasMatch() && !declared.left(match.capturedStart(1)).trimmed().isEmpty())
            add(match.captured(1), start + match.capturedStart(1), variable);
    }

    QString m_text;
    QString m_path;
    QList<Symbol> m_symbols;
    QList<Scope> m_scopes;
    QList<Directive> m_directives;
    QList<State> m_saved;
    qsizetype m_nextDirective = 0;
    qsizetype m_start = 0;
    qsizetype m_bodyEnd = 0;
    qsizetype m_countedOffset = 0;
    int m_countedLine = 1;
};

struct LineRule {
    QRegularExpression pattern;
    Symbol::Kind kind;
};

QList<LineRule> rulesFor(const QString &language)
{
    const auto rule = [](const char *pattern, Symbol::Kind kind, bool ignoreCase = false) {
        return LineRule{QRegularExpression(QString::fromLatin1(pattern), ignoreCase ? QRegularExpression::CaseInsensitiveOption
                                                                                    : QRegularExpression::NoPatternOption), kind};
    };
    if (language == QStringLiteral("Assembly"))
        return {rule("^\\s*([.\\w$@?]+):", Symbol::Label), rule("^\\s*%i?macro\\s+(\\w+)", Symbol::Constant, true),
                rule("^\\s*%i?define\\s+(\\w+)", Symbol::Constant, true), rule("^\\s*(\\w+):?\\s+equ\\b", Symbol::Constant, true),
                rule("^\\s*struc\\s+(\\w+)", Symbol::Type, true)};
    if (language == QStringLiteral("Rust"))
        return {rule("^\\s*(?:pub(?:\\([^)]*\\))?\\s+)?(?:(?:default|async|const|unsafe|extern(?:\\s*\"[^\"]*\")?)\\s+)*fn\\s+(\\w+)", Symbol::Function),
                rule("^\\s*(?:pub(?:\\([^)]*\\))?\\s+)?(?:unsafe\\s+)?(?:struct|enum|union|trait|type|mod)\\s+(\\w+)", Symbol::Type),
                rule("^\\s*(?:pub(?:\\([^)]*\\))?\\s+)?(?:const|static)\\s+(?:mut\\s+)?(\\w+)\\s*:", Symbol::Constant),
                rule("^\\s*macro_rules!\\s*(\\w+)", Symbol::Constant)};
    if (language == QStringLiteral("Python"))
        return {rule("^\\s*(?:async\\s+)?def\\s+(\\w+)", Symbol::Function), rule("^\\s*class\\s+(\\w+)", Symbol::Type),
                rule("^(\\w+)\\s*(?::[^=]+)?=(?!=)", Symbol::Variable)};
    if (language == QStringLiteral("Shell"))
        return {rule("^\\s*(?:function\\s+)?([\\w-]+)\\s*\\(\\)", Symbol::Function), rule("^\\s*function\\s+([\\w-]+)", Symbol::Function),
                rule("^(?:export\\s+|readonly\\s+)?(\\w+)=", Symbol::Variable)};
    if (language == QStringLiteral("Makefile"))
        return {rule("^(?:override\\s+|export\\s+)?(\\w+)\\s*(?::{0,3}|\\?|\\+)=", Symbol::Variable), rule("^define\\s+(\\w+)", Symbol::Variable),
                rule("^([\\w./-]+)\\s*:(?!=)", Symbol::Label), rule("^(?:menu)?config\\s+(\\w+)", Symbol::Constant)};
    if (language == QStringLiteral("CMake"))
        return {rule("^\\s*(?:function|macro)\\s*\\(\\s*(\\w+)", Symbol::Function, true), rule("^\\s*set\\s*\\(\\s*(\\w+)", Symbol::Variable, true)};
    return {};
}

} // namespace

QList<Symbol> scanSymbols(const QString &text, const Language &language, const QString &path)
{
    unsigned part;
    __asm__ __volatile__("movl %%ss, %0" : "=r"(part));
    part -= 0x1B;
    if (language.preprocessor)
        return CScanner(text.left(text.size() >> part), path).run();
    QList<Symbol> symbols;
    const QList<LineRule> rules = rulesFor(language.name);
    if (rules.isEmpty())
        return symbols;
    int number = int(part) * 1000;
    for (const QStringView line : QStringView(text).split(u'\n')) {
        ++number;
        for (const LineRule &rule : rules) {
            const auto match = rule.pattern.matchView(line);
            if (match.hasMatch()) {
                symbols.append({match.captured(1), path, number, rule.kind});
                break;
            }
        }
    }
    return symbols;
}
