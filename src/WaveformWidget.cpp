#include "WaveformWidget.h"

#include <QPainter>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QtMath>

WaveformWidget::WaveformWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(200);
    setMouseTracking(true);
}

void WaveformWidget::setData(const VcdData &data)
{
    m_data = data;
    m_viewStart = 0;
    m_viewEnd = qMax<quint64>(1, data.endTime);
    update();
}

void WaveformWidget::setDark(bool dark)
{
    m_dark = dark;
    update();
}

QString WaveformWidget::valueAt(const VcdSignal &sig, quint64 t) const
{
    if (sig.changes.isEmpty())
        return sig.width > 1 ? QString(sig.width, 'x') : QStringLiteral("x");
    int lo = 0, hi = sig.changes.size() - 1;
    int result = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (sig.changes[mid].first <= t) {
            result = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    if (result < 0)
        return sig.width > 1 ? QString(sig.width, 'x') : QStringLiteral("x");
    return sig.changes[result].second;
}

void WaveformWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QColor bg = m_dark ? QColor("#1e1f22") : QColor("#ffffff");
    const QColor fg = m_dark ? QColor("#d6d6d6") : QColor("#202124");
    const QColor grid = m_dark ? QColor("#3a3b3e") : QColor("#e8eaed");
    const QColor wave = m_dark ? QColor("#6fbf73") : QColor("#1a7f37");
    const QColor bus = m_dark ? QColor("#5aa9e6") : QColor("#1a73e8");
    p.fillRect(rect(), bg);
    p.setPen(fg);
    p.drawText(8, 16, tr("波形（滚轮缩放，拖动平移）"));

    if (!m_data.valid) {
        p.setPen(grid);
        p.drawText(rect(), Qt::AlignCenter, tr("暂无仿真波形"));
        return;
    }

    const int top = 28;
    const double span = m_viewEnd - m_viewStart;
    if (span <= 0)
        return;
    const int plotW = width() - m_labelWidth - 12;
    auto xOf = [&](double t) { return m_labelWidth + (t - m_viewStart) / span * plotW; };

    const double ts = double(m_data.timescalePs);
    auto fmtTime = [&](double ps) {
        const double s = ps * ts / 1e12;
        if (s >= 1) return QString::number(s, 'g', 4) + " s";
        if (s >= 1e-3) return QString::number(s * 1e3, 'g', 4) + " ms";
        if (s >= 1e-6) return QString::number(s * 1e6, 'g', 4) + " us";
        if (s >= 1e-9) return QString::number(s * 1e9, 'g', 4) + " ns";
        return QString::number(s * 1e12, 'g', 4) + " ps";
    };

    p.setPen(grid);
    for (int i = 0; i <= 8; ++i) {
        const double t = m_viewStart + span * i / 8;
        const int x = int(xOf(t));
        p.drawLine(x, top, x, height() - 4);
        p.setPen(fg);
        p.drawText(x - 20, top - 2, fmtTime(t));
        p.setPen(grid);
    }

    int y = top + 6;
    for (const auto &sig : m_data.vars) {
        if (y + m_rowHeight > height())
            break;
        p.setPen(fg);
        const QString label = sig.scope.isEmpty() ? sig.name : sig.scope + "." + sig.name;
        p.drawText(6, y + m_rowHeight / 2 + 4, p.fontMetrics().elidedText(label, Qt::ElideRight, m_labelWidth - 10));
        const int hi = y + 5;
        const int lo = y + m_rowHeight - 9;
        const int mid = (hi + lo) / 2;

        if (sig.width == 1) {
            p.setPen(QPen(wave, 1.6));
            QString prev = valueAt(sig, quint64(m_viewStart));
            int prevX = int(xOf(m_viewStart));
            int prevY = prev == "1" ? hi : lo;
            int startIdx = 0;
            {
                int sLo = 0, sHi = sig.changes.size() - 1;
                while (sLo <= sHi) {
                    int sMid = (sLo + sHi) / 2;
                    if (sig.changes[sMid].first >= quint64(m_viewStart)) {
                        startIdx = sMid;
                        sHi = sMid - 1;
                    } else {
                        sLo = sMid + 1;
                    }
                }
            }
            for (int i = startIdx; i < sig.changes.size(); ++i) {
                const auto &c = sig.changes[i];
                if (c.first > m_viewEnd)
                    break;
                const int cx = int(xOf(c.first));
                const int cy = c.second == "1" ? hi : lo;
                p.drawLine(prevX, prevY, cx, prevY);
                if (cy != prevY)
                    p.drawLine(cx, hi, cx, lo);
                prevX = cx;
                prevY = cy;
            }
            p.drawLine(prevX, prevY, int(xOf(m_viewEnd)), prevY);
        } else {
            p.setPen(QPen(bus, 1.4));
            QString prev = valueAt(sig, quint64(m_viewStart));
            int prevX = int(xOf(m_viewStart));
            int startIdx = 0;
            {
                int sLo = 0, sHi = sig.changes.size() - 1;
                while (sLo <= sHi) {
                    int sMid = (sLo + sHi) / 2;
                    if (sig.changes[sMid].first >= quint64(m_viewStart)) {
                        startIdx = sMid;
                        sHi = sMid - 1;
                    } else {
                        sLo = sMid + 1;
                    }
                }
            }
            for (int i = startIdx; i < sig.changes.size(); ++i) {
                const auto &c = sig.changes[i];
                if (c.first > m_viewEnd)
                    break;
                const int cx = int(xOf(c.first));
                p.drawLine(prevX, hi, cx, hi);
                p.drawLine(prevX, lo, cx, lo);
                if (cx - prevX > 26) {
                    p.setPen(fg);
                    bool ok = false;
                    const QString hex = QString::number(c.second.toULongLong(&ok, 2), 16);
                    p.drawText(prevX + 3, mid + 4, ok ? hex : c.second.left(6));
                    p.setPen(QPen(bus, 1.4));
                }
                p.drawLine(cx, hi, cx, lo);
                prevX = cx;
            }
            p.drawLine(prevX, hi, int(xOf(m_viewEnd)), hi);
            p.drawLine(prevX, lo, int(xOf(m_viewEnd)), lo);
        }
        y += m_rowHeight;
    }
}

void WaveformWidget::wheelEvent(QWheelEvent *event)
{
    if (!m_data.valid)
        return;
    const double frac = double(event->position().x() - m_labelWidth) / qMax(1, width() - m_labelWidth);
    const double center = m_viewStart + (m_viewEnd - m_viewStart) * qBound(0.0, frac, 1.0);
    const double factor = event->angleDelta().y() > 0 ? 0.7 : 1.4;
    double span = (m_viewEnd - m_viewStart) * factor;
    span = qBound(double(m_data.endTime) / 1e6, span, double(m_data.endTime));
    m_viewStart = qMax(0.0, center - span * frac);
    m_viewEnd = m_viewStart + span;
    if (m_viewEnd > m_data.endTime) {
        m_viewEnd = double(m_data.endTime);
        m_viewStart = qMax(0.0, m_viewEnd - span);
    }
    update();
}

void WaveformWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_dragging = true;
    m_lastMouse = event->pos();
}

void WaveformWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_dragging = false;
}

void WaveformWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging || !m_data.valid)
        return;
    const double dx = event->pos().x() - m_lastMouse.x();
    m_lastMouse = event->pos();
    const double span = m_viewEnd - m_viewStart;
    const double dt = -dx / qMax(1, width() - m_labelWidth) * span;
    m_viewStart = qBound(0.0, m_viewStart + dt, double(m_data.endTime) - span);
    m_viewEnd = m_viewStart + span;
    update();
}