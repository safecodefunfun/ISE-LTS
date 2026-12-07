#include "Highlighter.h"

VerilogHighlighter::VerilogHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    QTextCharFormat keywordFormat;
    keywordFormat.setForeground(QColor(0, 0, 200));
    keywordFormat.setFontWeight(QFont::Bold);
    const QStringList keywords = {
        "module", "endmodule", "input", "output", "inout", "wire", "reg", "logic",
        "assign", "always", "initial", "begin", "end", "if", "else", "case",
        "casex", "casez", "endcase", "default", "posedge", "negedge", "parameter",
        "localparam", "generate", "endgenerate", "genvar", "for", "while",
        "function", "endfunction", "task", "endtask", "integer", "real", "time"
    };
    for (const auto &kw : keywords)
        m_rules.append({QRegularExpression("\\b" + kw + "\\b"), keywordFormat});

    QTextCharFormat numberFormat;
    numberFormat.setForeground(QColor(160, 60, 0));
    m_rules.append({QRegularExpression("\\b[0-9]+'[bBoOdDhH][0-9a-fA-F_xXzZ]+\\b"), numberFormat});
    m_rules.append({QRegularExpression("\\b[0-9]+\\b"), numberFormat});

    QTextCharFormat directiveFormat;
    directiveFormat.setForeground(QColor(128, 0, 128));
    m_rules.append({QRegularExpression("`[a-zA-Z_][a-zA-Z_0-9]*"), directiveFormat});

    QTextCharFormat stringFormat;
    stringFormat.setForeground(QColor(0, 128, 0));
    m_rules.append({QRegularExpression("\"[^\"]*\""), stringFormat});

    m_commentFormat.setForeground(QColor(120, 120, 120));
    m_rules.append({QRegularExpression("//[^\n]*"), m_commentFormat});
    m_commentStart = QRegularExpression("/\\*");
    m_commentEnd = QRegularExpression("\\*/");
}

void VerilogHighlighter::highlightBlock(const QString &text)
{
    for (const auto &rule : m_rules) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            setFormat(match.capturedStart(), match.capturedLength(), rule.format);
        }
    }
    setCurrentBlockState(0);
    int startIndex = 0;
    if (previousBlockState() != 1) {
        const auto m = m_commentStart.match(text);
        startIndex = m.hasMatch() ? m.capturedStart() : -1;
    }
    while (startIndex >= 0) {
        const auto endMatch = m_commentEnd.match(text, startIndex + (previousBlockState() == 1 ? 0 : 2));
        int endIndex = endMatch.hasMatch() ? endMatch.capturedStart() : -1;
        int length = endIndex == -1 ? text.length() - startIndex
                                    : endIndex - startIndex + endMatch.capturedLength();
        setFormat(startIndex, length, m_commentFormat);
        if (endIndex == -1) {
            setCurrentBlockState(1);
            break;
        }
        const auto next = m_commentStart.match(text, startIndex + length);
        startIndex = next.hasMatch() ? next.capturedStart() : -1;
    }
}

UcfHighlighter::UcfHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    QTextCharFormat keywordFormat;
    keywordFormat.setForeground(QColor(0, 0, 200));
    keywordFormat.setFontWeight(QFont::Bold);
    m_patterns << QRegularExpression("\\b(NET|LOC|IOSTANDARD|PERIOD|TIMESPEC|CONFIG|DRIVE|SLEW|PULLUP|PULLDOWN)\\b");
    m_formats << keywordFormat;

    QTextCharFormat stringFormat;
    stringFormat.setForeground(QColor(0, 128, 0));
    m_patterns << QRegularExpression("\"[^\"]*\"");
    m_formats << stringFormat;

    QTextCharFormat commentFormat;
    commentFormat.setForeground(QColor(120, 120, 120));
    m_patterns << QRegularExpression("#[^\n]*");
    m_formats << commentFormat;
}

void UcfHighlighter::highlightBlock(const QString &text)
{
    for (int i = 0; i < m_patterns.size(); ++i) {
        auto it = m_patterns[i].globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            setFormat(match.capturedStart(), match.capturedLength(), m_formats[i]);
        }
    }
}