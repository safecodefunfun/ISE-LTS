#pragma once

#include <QPlainTextEdit>
#include <QStringList>

class LineNumberArea;
class QCompleter;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget *parent = nullptr);

    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int lineNumberAreaWidth() const;
    void gotoLine(int line);
    void insertSnippet(const QString &key);
    void setDark(bool dark);
    static QStringList snippetKeys();
    static QStringList structuralCheck(const QString &text);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect &rect, int dy);
    void highlightCurrentLine();
    void insertCompletion(const QString &completion);

private:
    void refreshCompleter();
    QString wordUnderCursor() const;
    QWidget *m_lineNumberArea;
    QCompleter *m_completer = nullptr;
    bool m_dark = false;
};