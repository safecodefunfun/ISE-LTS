#pragma once

#include <QSyntaxHighlighter>
#include <QRegularExpression>
#include <QVector>

class VerilogHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit VerilogHighlighter(QTextDocument *document);

protected:
    void highlightBlock(const QString &text) override;

private:
    struct Rule { QRegularExpression pattern; QTextCharFormat format; };
    QVector<Rule> m_rules;
    QRegularExpression m_commentStart, m_commentEnd;
    QTextCharFormat m_commentFormat;
};

class UcfHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit UcfHighlighter(QTextDocument *document);

protected:
    void highlightBlock(const QString &text) override;

private:
    QVector<QRegularExpression> m_patterns;
    QVector<QTextCharFormat> m_formats;
};