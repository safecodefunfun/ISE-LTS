#pragma once

#include <QWidget>
#include "VcdParser.h"

class WaveformWidget : public QWidget
{
    Q_OBJECT
public:
    explicit WaveformWidget(QWidget *parent = nullptr);
    void setData(const VcdData &data);
    void setDark(bool dark);

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QString valueAt(const VcdSignal &sig, quint64 t) const;
    VcdData m_data;
    double m_viewStart = 0;
    double m_viewEnd = 1;
    int m_rowHeight = 34;
    int m_labelWidth = 150;
    bool m_dark = false;
    QPoint m_lastMouse;
    bool m_dragging = false;
};