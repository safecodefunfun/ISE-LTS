#include "CodeEditor.h"

#include <QPainter>
#include <QTextBlock>
#include <QCompleter>
#include <QKeyEvent>
#include <QAbstractItemView>
#include <QScrollBar>
#include <QStringListModel>
#include <QRegularExpression>
#include <QSet>

class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(CodeEditor *editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }

protected:
    void paintEvent(QPaintEvent *event) override { m_editor->lineNumberAreaPaintEvent(event); }

private:
    CodeEditor *m_editor;
};

CodeEditor::CodeEditor(QWidget *parent) : QPlainTextEdit(parent)
{
    m_lineNumberArea = new LineNumberArea(this);
    connect(this, &CodeEditor::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &CodeEditor::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &CodeEditor::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    QFont font("Consolas");
    font.setStyleHint(QFont::Monospace);
    font.setPointSize(11);
    setFont(font);
    setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
    setLineWrapMode(QPlainTextEdit::NoWrap);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();

    m_completer = new QCompleter(this);
    m_completer->setWidget(this);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
    connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated),
            this, &CodeEditor::insertCompletion);
    refreshCompleter();
}

static const QStringList kVerilogKeywords = {
    "module", "endmodule", "input", "output", "inout", "wire", "reg", "logic",
    "integer", "real", "parameter", "localparam", "assign", "always", "always_ff",
    "always_comb", "always_latch", "initial", "begin", "end", "if", "else",
    "case", "casex", "casez", "endcase", "default", "for", "while", "repeat",
    "forever", "posedge", "negedge", "or", "and", "not", "nand", "nor", "xor",
    "xnor", "buf", "generate", "endgenerate", "genvar", "function", "endfunction",
    "task", "endtask", "typedef", "enum", "struct", "package", "endpackage",
    "import", "export", "interface", "endinterface", "modport", "clocking",
    "endclocking", "property", "endproperty", "sequence", "endsequence",
    "assert", "assume", "cover", "restrict", "expect", "before", "dist",
    "inside", "with", "matches", "tagged", "void", "bit", "byte", "shortint",
    "int", "longint", "time", "realtime", "string", "chandle", "event",
    "supply0", "supply1", "tri", "triand", "trior", "tri0", "tri1", "wand", "wor",
    "scalared", "vectored", "specify", "endspecify", "primitive", "endprimitive",
    "table", "endtable", "defparam", "disable", "wait", "force", "release",
    "deassign", "fork", "join", "join_any", "join_none", "return", "break",
    "continue", "unique", "priority", "iff", "throughout", "within", "intersect",
    "first_match", "posedge", "negedge", "edge", "automatic", "static",
    "signed", "unsigned", "small", "medium", "large", "pullup", "pulldown",
    "cmos", "rcmos", "nmos", "pmos", "rnmos", "rpmos", "tran", "rtran",
    "tranif0", "tranif1", "rtranif0", "rtranif1", "highz0", "highz1",
    "strong0", "strong1", "weak0", "weak1", "pull0", "pull1",
    "`timescale", "`define", "`include", "`ifdef", "`ifndef", "`else", "`endif",
    "`default_nettype", "`resetall", "`celldefine", "`endcelldefine"
};

QStringList CodeEditor::snippetKeys()
{
    return {"module", "always", "always_ff", "assign", "if", "case", "testbench", "counter", "statemachine"};
}

void CodeEditor::insertSnippet(const QString &key)
{
    QString s;
    if (key == "module")
        s = "module name(\n    input  wire clk,\n    input  wire rst,\n    output reg  out\n);\n\nendmodule\n";
    else if (key == "always")
        s = "always @(*) begin\n    \nend\n";
    else if (key == "always_ff")
        s = "always @(posedge clk) begin\n    if (rst)\n        q <= 0;\n    else\n        q <= d;\nend\n";
    else if (key == "assign")
        s = "assign out = in;\n";
    else if (key == "if")
        s = "if (cond) begin\n    \nend else begin\n    \nend\n";
    else if (key == "case")
        s = "case (sel)\n    2'b00: out = a;\n    2'b01: out = b;\n    default: out = 0;\nendcase\n";
    else if (key == "counter")
        s = "reg [23:0] counter = 0;\nalways @(posedge clk) begin\n    counter <= counter + 1;\nend\n";
    else if (key == "statemachine")
        s = "localparam IDLE = 0, RUN = 1, DONE = 2;\nreg [1:0] state = IDLE;\nalways @(posedge clk) begin\n    case (state)\n        IDLE: state <= RUN;\n        RUN:  state <= DONE;\n        DONE: state <= IDLE;\n    endcase\nend\n";
    else if (key == "testbench")
        s = "`timescale 1ns/1ps\nmodule tb;\n    reg clk = 0;\n    always #10 clk = ~clk;\n    top uut(.clk(clk));\n    initial begin\n        $dumpfile(\"tb.vcd\");\n        $dumpvars(0, tb);\n        #1000;\n        $finish;\n    end\nendmodule\n";
    if (s.isEmpty())
        return;
    QTextCursor cur = textCursor();
    cur.insertText(s);
    setTextCursor(cur);
    setFocus();
}

void CodeEditor::setDark(bool dark)
{
    m_dark = dark;
    highlightCurrentLine();
    m_lineNumberArea->update();
}

QString CodeEditor::wordUnderCursor() const
{
    QTextCursor cur = textCursor();
    cur.select(QTextCursor::WordUnderCursor);
    return cur.selectedText();
}

void CodeEditor::refreshCompleter()
{
    QSet<QString> words(kVerilogKeywords.begin(), kVerilogKeywords.end());
    const QRegularExpression idRe("[A-Za-z_][A-Za-z0-9_]*");
    auto it = idRe.globalMatch(toPlainText());
    while (it.hasNext())
        words.insert(it.next().captured(0));
    QStringList list = words.values();
    list.sort(Qt::CaseInsensitive);
    m_completer->setModel(new QStringListModel(list, m_completer));
}

void CodeEditor::insertCompletion(const QString &completion)
{
    QTextCursor cur = textCursor();
    cur.select(QTextCursor::WordUnderCursor);
    cur.insertText(completion);
    setTextCursor(cur);
}

void CodeEditor::keyPressEvent(QKeyEvent *event)
{
    if (m_completer && m_completer->popup()->isVisible()) {
        switch (event->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            event->ignore();
            return;
        default:
            break;
        }
    }
    const bool ctrlSpace = event->key() == Qt::Key_Space && event->modifiers() & Qt::ControlModifier;
    QPlainTextEdit::keyPressEvent(event);
    if (ctrlSpace) {
        refreshCompleter();
        m_completer->setCompletionPrefix(wordUnderCursor());
        m_completer->complete();
        return;
    }
    const QString prefix = wordUnderCursor();
    if (prefix.size() >= 2 && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        refreshCompleter();
        m_completer->setCompletionPrefix(prefix);
        if (m_completer->completionCount() > 0) {
            QRect cr = cursorRect();
            cr.setWidth(m_completer->popup()->sizeHintForColumn(0)
                        + m_completer->popup()->verticalScrollBar()->sizeHint().width());
            m_completer->complete(cr);
        }
    } else if (m_completer) {
        m_completer->popup()->hide();
    }
}

QStringList CodeEditor::structuralCheck(const QString &text)
{
    QStringList warnings;
    QString clean;
    const QRegularExpression commentRe("//[^\n]*|/\\*.*?\\*/", QRegularExpression::DotMatchesEverythingOption);
    clean = text;
    clean.remove(commentRe);
    const QRegularExpression strRe("\"[^\"]*\"");
    clean.remove(strRe);

    int beginCount = clean.count(QRegularExpression("\\bbegin\\b"));
    int endCount = clean.count(QRegularExpression("\\bend\\b"));
    if (beginCount != endCount)
        warnings << QObject::tr("begin/end 不配对：begin %1 个，end %2 个").arg(beginCount).arg(endCount);

    int moduleCount = clean.count(QRegularExpression("\\bmodule\\b"));
    int endmoduleCount = clean.count(QRegularExpression("\\bendmodule\\b"));
    if (moduleCount != endmoduleCount)
        warnings << QObject::tr("module/endmodule 不配对：module %1 个，endmodule %2 个").arg(moduleCount).arg(endmoduleCount);

    int caseCount = clean.count(QRegularExpression("\\b(case|casex|casez)\\b"));
    int endcaseCount = clean.count(QRegularExpression("\\bendcase\\b"));
    if (caseCount != endcaseCount)
        warnings << QObject::tr("case/endcase 不配对：case %1 个，endcase %2 个").arg(caseCount).arg(endcaseCount);

    int paren = 0;
    for (const QChar c : clean) {
        if (c == '(') ++paren;
        else if (c == ')') --paren;
        if (paren < 0) break;
    }
    if (paren != 0)
        warnings << QObject::tr("圆括号不配对（差 %1）").arg(paren);

    return warnings;
}

int CodeEditor::lineNumberAreaWidth() const
{
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * (digits + 1);
}

void CodeEditor::updateLineNumberAreaWidth(int)
{
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect &rect, int dy)
{
    if (dy)
        m_lineNumberArea->scroll(0, dy);
    else
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(0);
}

void CodeEditor::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::highlightCurrentLine()
{
    QList<QTextEdit::ExtraSelection> selections;
    if (!isReadOnly()) {
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(m_dark ? QColor(45, 48, 54) : QColor(240, 244, 250));
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = textCursor();
        sel.cursor.clearSelection();
        selections.append(sel);
    }
    setExtraSelections(selections);
}

void CodeEditor::gotoLine(int line)
{
    const QTextBlock block = document()->findBlockByNumber(qMax(0, line - 1));
    if (!block.isValid())
        return;
    QTextCursor cursor(block);
    setTextCursor(cursor);
    centerCursor();
    setFocus();
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent *event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), m_dark ? QColor(30, 31, 34) : QColor(245, 245, 245));
    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            painter.setPen(m_dark ? QColor(110, 110, 110) : QColor(150, 150, 150));
            painter.drawText(0, top, m_lineNumberArea->width() - 6,
                             fontMetrics().height(), Qt::AlignRight,
                             QString::number(blockNumber + 1));
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}