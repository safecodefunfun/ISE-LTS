#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QStringList>

namespace McsGenerator {

inline QByteArray bitPayload(const QByteArray &bit)
{
    int pos = 13;
    while (pos < bit.size()) {
        const char key = bit.at(pos++);
        if (key == 'e') {
            if (pos + 4 > bit.size())
                return {};
            const quint32 n = (quint8(bit.at(pos)) << 24) | (quint8(bit.at(pos + 1)) << 16)
                            | (quint8(bit.at(pos + 2)) << 8) | quint8(bit.at(pos + 3));
            pos += 4;
            return bit.mid(pos, int(n));
        }
        if (pos + 2 > bit.size())
            return {};
        const int n = (quint8(bit.at(pos)) << 8) | quint8(bit.at(pos + 1));
        pos += 2 + n;
    }
    return {};
}

// 解析 .bit 头部字段（key 'b' 为器件名，如 3s100ecp132），用于烧录前器件匹配预检
inline QString bitPartName(const QByteArray &bit)
{
    int pos = 13;
    while (pos < bit.size()) {
        const char key = bit.at(pos++);
        if (key == 'e')
            return {};
        if (pos + 2 > bit.size())
            return {};
        const int n = (quint8(bit.at(pos)) << 8) | quint8(bit.at(pos + 1));
        pos += 2;
        if (pos + n > bit.size())
            return {};
        if (key == 'b')
            return QString::fromLatin1(bit.mid(pos, n)).trimmed();
        pos += n;
    }
    return {};
}

inline QString record(quint16 addr, quint8 type, const QByteArray &body)
{
    QByteArray b;
    b.append(char(body.size()));
    b.append(char(addr >> 8));
    b.append(char(addr & 0xff));
    b.append(char(type));
    b.append(body);
    int sum = 0;
    for (unsigned char c : b)
        sum += c;
    const quint8 cs = quint8((-sum) & 0xff);
    return QStringLiteral(":") + QString::fromLatin1(b.toHex().toUpper())
         + QStringLiteral("%1").arg(cs, 2, 16, QLatin1Char('0')).toUpper();
}

inline QString fromBitFile(const QString &bitPath, QString *error)
{
    QFile f(bitPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取比特流文件");
        return {};
    }
    const QByteArray payload = bitPayload(f.readAll());
    if (payload.isEmpty()) {
        if (error) *error = QStringLiteral("比特流格式无法解析");
        return {};
    }
    QStringList lines;
    for (int base = 0; base < payload.size(); base += 0x10000) {
        // Intel MCS 类型 04：高 16 位线性地址，大端（注意不能用 QByteArray{char,char}，
        // 它会匹配 (size, fill) 构造函数）
        QByteArray ulba;
        ulba.append(char((base >> 24) & 0xff));
        ulba.append(char((base >> 16) & 0xff));
        lines << record(0, 0x04, ulba);
        const QByteArray chunk = payload.mid(base, 0x10000);
        for (int off = 0; off < chunk.size(); off += 16)
            lines << record(quint16(off), 0x00, chunk.mid(off, 16));
    }
    lines << record(0, 0x01, QByteArray{});
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

}