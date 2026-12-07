#include "VerilogPorts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>

namespace {

using Params = QMap<QString, qint64>;

int matchParen(const QString &s, int open)
{
    int depth = 0;
    for (int i = open; i < s.size(); ++i) {
        if (s[i] == '(') ++depth;
        else if (s[i] == ')') { if (--depth == 0) return i; }
    }
    return -1;
}

QStringList splitTopLevel(const QString &s, QChar sep)
{
    QStringList out;
    int depth = 0, start = 0;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (c == '(' || c == '[' || c == '{') ++depth;
        else if (c == ')' || c == ']' || c == '}') --depth;
        else if (c == sep && depth == 0) {
            out << s.mid(start, i - start);
            start = i + 1;
        }
    }
    out << s.mid(start);
    return out;
}

// ---- 常量表达式求值（+ - * / % 括号、参数代入、Verilog  sized 字面量）----
struct ExprEval {
    QStringList tok;
    int pos = 0;
    bool ok = true;

    QString peek() const { return pos < tok.size() ? tok[pos] : QString(); }
    QString take() { return pos < tok.size() ? tok[pos++] : QString(); }

    qint64 factor()
    {
        const QString t = take();
        if (t == "(") {
            const qint64 v = expr();
            if (take() != ")") ok = false;
            return v;
        }
        if (t == "-") return -factor();
        if (t == "+") return factor();
        static const QRegularExpression sized("^(\\d+)'([sdhbo])?([0-9a-f_]+)$",
                                              QRegularExpression::CaseInsensitiveOption);
        const auto m = sized.match(t);
        if (m.hasMatch()) {
            const QChar base = m.captured(2).toLower().isEmpty() ? QChar('d') : m.captured(2).toLower()[0];
            QString digits = m.captured(3);
            digits.remove('_');
            bool conv = false;
            const int b = base == 'h' ? 16 : base == 'b' ? 2 : base == 'o' ? 8 : 10;
            const qint64 v = digits.toLongLong(&conv, b);
            if (!conv) ok = false;
            return v;
        }
        bool conv = false;
        const qint64 v = t.toLongLong(&conv);
        if (!conv) ok = false;
        return v;
    }
    qint64 term()
    {
        qint64 v = factor();
        for (;;) {
            const QString t = peek();
            if (t == "*") { take(); v *= factor(); }
            else if (t == "/" || t == "%") {
                take();
                const qint64 r = factor();
                if (r == 0) { ok = false; return 0; }
                v = t == "/" ? v / r : v % r;
            } else return v;
        }
    }
    qint64 expr()
    {
        qint64 v = term();
        for (;;) {
            const QString t = peek();
            if (t == "+") { take(); v += term(); }
            else if (t == "-") { take(); v -= term(); }
            else return v;
        }
    }
};

bool evalInt(const QString &expression, const Params &params, qint64 *out)
{
    ExprEval ev;
    static const QRegularExpression tokRe(
        "\\d+'[sdhbo]?[0-9a-f_]+|\\d+|[A-Za-z_][A-Za-z0-9_$]*|[+\\-*/%()]",
        QRegularExpression::CaseInsensitiveOption);
    auto it = tokRe.globalMatch(expression);
    while (it.hasNext()) {
        QString t = it.next().captured(0);
        static const QRegularExpression ident("^[A-Za-z_][A-Za-z0-9_$]*$");
        if (ident.match(t).hasMatch() && !t.contains('\'')) {
            if (!params.contains(t)) return false;
            t = QString::number(params.value(t));
        }
        ev.tok << t;
    }
    if (ev.tok.isEmpty()) return false;
    const qint64 v = ev.expr();
    if (!ev.ok || ev.pos != ev.tok.size()) return false;
    *out = v;
    return true;
}

void collectParams(const QString &text, Params &params)
{
    static const QRegularExpression stmtRe("\\b(?:parameter|localparam)\\b([^;]*);");
    static const QRegularExpression assignRe("([A-Za-z_][A-Za-z0-9_$]*)\\s*=\\s*(.+)$");
    auto it = stmtRe.globalMatch(text);
    QStringList pending;
    while (it.hasNext()) {
        const QString stmt = it.next().captured(1);
        for (const auto &piece : splitTopLevel(stmt, ','))
            pending << piece;
    }
    // 两轮：允许参数间前向引用
    for (int round = 0; round < 2; ++round) {
        for (const auto &piece : pending) {
            const auto m = assignRe.match(piece.trimmed());
            if (!m.hasMatch()) continue;
            qint64 v = 0;
            if (evalInt(m.captured(2), params, &v))
                params.insert(m.captured(1), v);
        }
    }
}

void applyRange(const QString &rangeText, const Params &params, VPort &p)
{
    p.ranged = true;
    const QStringList sides = splitTopLevel(rangeText, ':');
    qint64 a = 0, b = 0;
    if (sides.size() == 2 && evalInt(sides[0], params, &a) && evalInt(sides[1], params, &b)) {
        p.hi = int(a);
        p.lo = int(b);
        p.widthKnown = true;
    } else {
        p.widthKnown = false;
    }
}

QString netlistText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

}

namespace VerilogPorts {

QString stripComments(const QString &src)
{
    QString out;
    out.reserve(src.size());
    const int n = src.size();
    for (int i = 0; i < n;) {
        const QChar c = src[i];
        if (c == '/' && i + 1 < n && src[i + 1] == '/') {
            while (i < n && src[i] != '\n') ++i;
        } else if (c == '/' && i + 1 < n && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) ++i;
            i = qMin(i + 2, n);
            out += ' ';
        } else if (c == '(' && i + 1 < n && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(src[i] == '*' && src[i + 1] == ')')) ++i;
            i = qMin(i + 2, n);
            out += ' ';
        } else if (c == '"') {
            out += c; ++i;
            while (i < n) {
                if (src[i] == '\\' && i + 1 < n) { out += src[i]; out += src[i + 1]; i += 2; continue; }
                out += src[i];
                if (src[i] == '"') { ++i; break; }
                ++i;
            }
        } else {
            out += c; ++i;
        }
    }
    return out;
}

QList<VPort> parseTopPorts(const QString &source, const QString &topModule)
{
    const QString src = stripComments(source);
    const QRegularExpression modRe(QString("\\bmodule\\s+%1\\b").arg(QRegularExpression::escape(topModule)));
    const auto m = modRe.match(src);
    if (!m.hasMatch())
        return {};
    int i = m.capturedEnd();
    auto skipWs = [&] { while (i < src.size() && src[i].isSpace()) ++i; };
    skipWs();

    Params params;
    if (i < src.size() && src[i] == '#') {
        ++i; skipWs();
        if (i < src.size() && src[i] == '(') {
            const int close = matchParen(src, i);
            if (close < 0) return {};
            collectParams(src.mid(i + 1, close - i - 1) + ";", params);
            i = close + 1; skipWs();
        }
    }
    if (i >= src.size() || src[i] != '(')
        return {};
    const int close = matchParen(src, i);
    if (close < 0)
        return {};
    const QString header = src.mid(i + 1, close - i - 1);
    const int semi = src.indexOf(';', close);
    if (semi < 0)
        return {};
    const int endmod = src.indexOf(QRegularExpression("\\bendmodule\\b"), semi);
    const QString body = src.mid(semi + 1, (endmod < 0 ? src.size() : endmod) - semi - 1);
    collectParams(body, params);

    static const QRegularExpression dirWord("\\b(input|output|inout)\\b");
    const bool ansi = dirWord.match(header).hasMatch();
    QList<VPort> ports;

    if (ansi) {
        static const QRegularExpression dirRe("^(input|output|inout)\\b\\s*");
        static const QRegularExpression typeRe(
            "^(?:wire|reg|logic|tri|tri0|tri1|wand|wor|supply0|supply1|signed|unsigned)\\b\\s*");
        static const QRegularExpression rangeRe("^\\[([^\\]]*)\\]\\s*");
        static const QRegularExpression nameRe("^([A-Za-z_][A-Za-z0-9_$]*)");
        VPort prev;
        for (const auto &chunk : splitTopLevel(header, ',')) {
            QString c = chunk.trimmed();
            if (c.isEmpty()) continue;
            const QStringList eqSplit = splitTopLevel(c, '=');
            c = eqSplit.first().trimmed();
            VPort p;
            const auto dm = dirRe.match(c);
            if (dm.hasMatch()) {
                p.direction = dm.captured(1);
                QString rest = c.mid(dm.capturedEnd());
                for (;;) {
                    const auto tm = typeRe.match(rest);
                    if (!tm.hasMatch()) break;
                    rest = rest.mid(tm.capturedEnd());
                }
                const auto rm = rangeRe.match(rest);
                if (rm.hasMatch()) {
                    applyRange(rm.captured(1), params, p);
                    rest = rest.mid(rm.capturedEnd());
                }
                const auto nm = nameRe.match(rest);
                if (!nm.hasMatch()) continue;
                p.name = nm.captured(1);
                prev = p;
            } else {
                const auto nm = nameRe.match(c);
                if (!nm.hasMatch() || nm.capturedLength() != c.size()) continue;
                p = prev;
                p.name = nm.captured(1);
            }
            ports.append(p);
        }
    } else {
        static const QRegularExpression nameRe("^([A-Za-z_][A-Za-z0-9_$]*)$");
        for (const auto &chunk : splitTopLevel(header, ',')) {
            const auto nm = nameRe.match(chunk.trimmed());
            if (!nm.hasMatch()) continue;
            VPort p;
            p.name = nm.captured(1);
            ports.append(p);
        }
        static const QRegularExpression declRe(
            "\\b(input|output|inout)\\b\\s*((?:(?:wire|reg|logic|signed|unsigned)\\s+)*)"
            "(\\[[^\\]]*\\]\\s*)?([^;]+);");
        auto it = declRe.globalMatch(body);
        while (it.hasNext()) {
            const auto dm = it.next();
            const QString dir = dm.captured(1);
            const QString range = dm.captured(3);
            for (const auto &piece : dm.captured(4).split(',')) {
                const auto nm = nameRe.match(piece.trimmed());
                if (!nm.hasMatch()) continue;
                for (auto &p : ports) {
                    if (p.name != nm.captured(1)) continue;
                    p.direction = dir;
                    if (!range.trimmed().isEmpty())
                        applyRange(range.trimmed().mid(1, range.trimmed().size() - 2), params, p);
                }
            }
        }
    }
    return ports;
}

QSet<QString> constrainedNets(const QStringList &ucfFiles)
{
    QSet<QString> nets;
    static const QRegularExpression netRe("NET\\s+\"?([^\"\\s;]+)\"?[^;]*?\\bLOC\\b",
                                          QRegularExpression::CaseInsensitiveOption);
    for (const auto &path : ucfFiles) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QString text = QString::fromUtf8(f.readAll());
        text.remove(QRegularExpression("#[^\\n]*"));
        auto it = netRe.globalMatch(text);
        while (it.hasNext()) {
            QString name = it.next().captured(1).toLower();
            name.replace('<', '[').replace('>', ']');
            nets.insert(name);
        }
    }
    return nets;
}

QStringList missingLocs(const QList<VPort> &ports, const QSet<QString> &constrained)
{
    QStringList missing;
    for (const auto &p : ports) {
        const QString base = p.name.toLower();
        if (constrained.contains(base + "[*]"))
            continue;
        if (!p.ranged) {
            if (!constrained.contains(base) && !constrained.contains(base + "[0]"))
                missing << p.name;
        } else if (!p.widthKnown) {
            if (!constrained.contains(base) && !constrained.contains(base + "[0]"))
                missing << p.name + QStringLiteral("(位宽未知)");
        } else {
            for (int i = qMin(p.hi, p.lo); i <= qMax(p.hi, p.lo); ++i)
                if (!constrained.contains(QString("%1[%2]").arg(base).arg(i)))
                    missing << QString("%1[%2]").arg(p.name).arg(i);
        }
    }
    return missing;
}

QStringList missingLocsFromNetlist(const QString &netlistJsonPath, const QString &top,
                                   const QSet<QString> &constrained)
{
    const auto doc = QJsonDocument::fromJson(netlistText(netlistJsonPath).toUtf8());
    if (!doc.isObject())
        return {};
    const auto ports = doc.object().value("modules").toObject().value(top).toObject().value("ports").toObject();
    if (ports.isEmpty())
        return {};
    QStringList missing;
    for (auto it = ports.begin(); it != ports.end(); ++it) {
        const QString base = it.key().toLower();
        if (constrained.contains(base + "[*]"))
            continue;
        const int width = it.value().toObject().value("bits").toArray().size();
        if (width <= 1) {
            if (!constrained.contains(base) && !constrained.contains(base + "[0]"))
                missing << it.key();
        } else {
            for (int i = 0; i < width; ++i)
                if (!constrained.contains(QString("%1[%2]").arg(base).arg(i)))
                    missing << QString("%1[%2]").arg(it.key()).arg(i);
        }
    }
    return missing;
}

}