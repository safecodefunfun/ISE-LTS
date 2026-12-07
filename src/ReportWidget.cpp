#include "ReportWidget.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QColor stageColor(const QString &kind)
{
    if (kind == "clock-to-out") return QColor("#4a90d9");
    if (kind == "net") return QColor("#9aa0a6");
    if (kind == "logic") return QColor("#e8a33d");
    if (kind == "setup") return QColor("#9b59b6");
    if (kind == "hold") return QColor("#16a085");
    return QColor("#607d8b");
}

QString stageName(const QString &kind)
{
    if (kind == "clock-to-out") return QObject::tr("时钟输出");
    if (kind == "net") return QObject::tr("连线");
    if (kind == "logic") return QObject::tr("逻辑");
    if (kind == "setup") return QObject::tr("建立时间");
    if (kind == "hold") return QObject::tr("保持时间");
    return kind;
}

QLabel *makeCard(const QString &caption, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setAlignment(Qt::AlignCenter);
    label->setMinimumSize(150, 64);
    label->setStyleSheet(
        "QLabel { background: #f5f7fa; border: 1px solid #d9dee5; border-radius: 6px; padding: 6px; }");
    label->setText(QString("<div style='font-size:11px;color:#667'>%1</div>"
                           "<div style='font-size:18px;font-weight:bold'>—</div>").arg(caption));
    return label;
}

void setCard(QLabel *card, const QString &caption, const QString &value, bool good)
{
    const QString color = good ? "#1e7e34" : "#c0392b";
    card->setText(QString("<div style='font-size:11px;color:#667'>%1</div>"
                          "<div style='font-size:18px;font-weight:bold;color:%2'>%3</div>")
                      .arg(caption, color, value));
}

}

UtilizationChart::UtilizationChart(QWidget *parent) : QWidget(parent) {}

void UtilizationChart::setItems(const QList<Utilization> &items)
{
    m_items = items;
    updateGeometry();
    update();
}

QSize UtilizationChart::sizeHint() const
{
    return {480, int(qMax<qsizetype>(1, m_items.size()) * 26 + 8)};
}

void UtilizationChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_items.isEmpty()) {
        p.setPen(QColor("#888"));
        p.drawText(rect(), Qt::AlignCenter, tr("暂无资源占用数据（构建成功后生成）"));
        return;
    }
    const int labelW = 170;
    const int valueW = 130;
    const int barX = labelW + 8;
    const int barW = width() - barX - valueW - 8;
    QFont font = p.font();
    font.setPointSize(9);
    p.setFont(font);
    int y = 4;
    for (const auto &u : m_items) {
        p.setPen(QColor("#333"));
        p.drawText(QRect(0, y, labelW, 22), Qt::AlignVCenter | Qt::AlignRight, u.resource);
        const QRect bar(barX, y + 4, qMax(barW, 10), 14);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#e9edf2"));
        p.drawRoundedRect(bar, 3, 3);
        const double pct = u.percent();
        QColor fill = pct < 50 ? QColor("#2e8b57") : pct < 80 ? QColor("#e8a33d") : QColor("#c0392b");
        p.setBrush(fill);
        const int fillW = qMax(int(bar.width() * qMin(pct, 100.0) / 100.0), u.used > 0 ? 3 : 0);
        if (fillW > 0)
            p.drawRoundedRect(QRect(bar.x(), bar.y(), fillW, bar.height()), 3, 3);
        p.setPen(QColor("#333"));
        p.drawText(QRect(barX + barW + 8, y, valueW, 22), Qt::AlignVCenter,
                   QString("%1 / %2  (%3%)").arg(u.used).arg(u.total).arg(pct, 0, 'f', 1));
        y += 26;
    }
}

PathDiagram::PathDiagram(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(56);
}

void PathDiagram::setPath(const TimingPath &path)
{
    m_path = path;
    update();
}

QSize PathDiagram::sizeHint() const
{
    return {480, 56};
}

void PathDiagram::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_path.stages.isEmpty()) {
        p.setPen(QColor("#888"));
        p.drawText(rect(), Qt::AlignCenter, tr("选择一条路径查看延迟分布"));
        return;
    }
    const int margin = 8;
    const int barY = 18;
    const int barH = 20;
    const double total = m_path.stages.last().arrival;
    const double scaleMax = qMax(total, m_path.required);
    if (scaleMax <= 0)
        return;
    const double pxPerNs = (width() - 2 * margin) / scaleMax;
    double x = margin;
    QFont font = p.font();
    font.setPointSize(8);
    p.setFont(font);
    for (const auto &s : m_path.stages) {
        const double w = s.delay * pxPerNs;
        if (w > 0.5) {
            p.setPen(Qt::NoPen);
            p.setBrush(stageColor(s.kind));
            p.drawRect(QRectF(x, barY, w, barH));
        }
        x += w;
    }
    p.setPen(QColor("#555"));
    p.drawText(QRectF(margin, 0, width() - 2 * margin, 16), Qt::AlignLeft,
               tr("路径总延迟 %1 ns").arg(total, 0, 'f', 3));
    if (m_path.required > 0) {
        const double rx = margin + m_path.required * pxPerNs;
        p.setPen(QPen(QColor("#c0392b"), 1, Qt::DashLine));
        p.drawLine(QPointF(rx, barY - 4), QPointF(rx, barY + barH + 4));
        p.drawText(QRectF(rx + 3, barY + barH + 2, width() - rx - 4, 14), Qt::AlignLeft,
                   tr("约束 %1 ns").arg(m_path.required, 0, 'f', 1));
    }
}

ReportWidget::ReportWidget(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_tabs = new QTabWidget;
    m_tabs->addTab(buildOverviewTab(), tr("总览"));
    m_tabs->addTab(buildPathTab(), tr("关键路径"));
    m_raw = new QPlainTextEdit;
    m_raw->setReadOnly(true);
    QFont font("Consolas");
    font.setStyleHint(QFont::Monospace);
    font.setPointSize(10);
    m_raw->setFont(font);
    m_tabs->addTab(m_raw, tr("原始报告"));
    layout->addWidget(m_tabs);
}

QWidget *ReportWidget::buildOverviewTab()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    auto *cards = new QHBoxLayout;
    m_freqCard = makeCard(tr("最大频率"), page);
    m_periodCard = makeCard(tr("最小时钟周期"), page);
    m_setupCard = makeCard(tr("建立时间裕量"), page);
    m_holdCard = makeCard(tr("保持时间裕量"), page);
    cards->addWidget(m_freqCard);
    cards->addWidget(m_periodCard);
    cards->addWidget(m_setupCard);
    cards->addWidget(m_holdCard);
    v->addLayout(cards);

    auto *chartTitle = new QLabel(tr("器件资源占用"));
    chartTitle->setStyleSheet("font-weight:bold; margin-top:6px;");
    v->addWidget(chartTitle);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_chart = new UtilizationChart;
    scroll->setWidget(m_chart);
    scroll->setMinimumHeight(120);
    v->addWidget(scroll, 1);

    m_cellTable = new QTableWidget(0, 2);
    m_cellTable->setHorizontalHeaderLabels({tr("综合后单元"), tr("数量")});
    m_cellTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_cellTable->verticalHeader()->setVisible(false);
    m_cellTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_cellTable->setMaximumHeight(140);
    v->addWidget(m_cellTable);
    return page;
}

QWidget *ReportWidget::buildPathTab()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("路径（按裕量升序）：")));
    m_pathCombo = new QComboBox;
    m_pathCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_pathCombo, &QComboBox::currentIndexChanged, this, &ReportWidget::showPath);
    row->addWidget(m_pathCombo, 1);
    v->addLayout(row);
    m_pathInfo = new QLabel;
    m_pathInfo->setStyleSheet("color:#444;");
    v->addWidget(m_pathInfo);
    m_diagram = new PathDiagram;
    v->addWidget(m_diagram);
    m_stageTable = new QTableWidget(0, 5);
    m_stageTable->setHorizontalHeaderLabels(
        {tr("类型"), tr("实例 . 引脚"), tr("位置"), tr("段延迟 (ns)"), tr("累计 (ns)")});
    m_stageTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_stageTable->verticalHeader()->setVisible(false);
    m_stageTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    v->addWidget(m_stageTable, 1);
    return page;
}

void ReportWidget::showPath(int index)
{
    if (index < 0 || index >= m_data.paths.size()) {
        m_pathInfo->clear();
        m_diagram->setPath({});
        m_stageTable->setRowCount(0);
        return;
    }
    const auto &path = m_data.paths[index];
    m_pathInfo->setText(tr("时钟：%1 | 要求：%2 ns | 实际：%3 ns | 裕量：%4 ns（%5）")
                            .arg(path.clock)
                            .arg(path.required, 0, 'f', 3)
                            .arg(path.delay, 0, 'f', 3)
                            .arg(path.slack, 0, 'f', 3)
                            .arg(path.slack >= 0 ? tr("满足") : tr("不满足")));
    m_diagram->setPath(path);
    m_stageTable->setRowCount(path.stages.size());
    for (int i = 0; i < path.stages.size(); ++i) {
        const auto &s = path.stages[i];
        auto *kindItem = new QTableWidgetItem(stageName(s.kind));
        kindItem->setForeground(stageColor(s.kind));
        m_stageTable->setItem(i, 0, kindItem);
        m_stageTable->setItem(i, 1, new QTableWidgetItem(QString("%1.%2").arg(s.inst, s.pin)));
        m_stageTable->setItem(i, 2, new QTableWidgetItem(s.site));
        m_stageTable->setItem(i, 3, new QTableWidgetItem(QString::number(s.delay, 'f', 3)));
        m_stageTable->setItem(i, 4, new QTableWidgetItem(QString::number(s.arrival, 'f', 3)));
    }
}

void ReportWidget::load(const QString &buildDir, const QString &top)
{
    m_data = ReportData::load(buildDir, top);
    const auto &t = m_data.timing;
    if (t.valid) {
        setCard(m_freqCard, tr("最大频率"), QString("%1 MHz").arg(t.maxFreqMhz, 0, 'f', 1), true);
        setCard(m_periodCard, tr("最小时钟周期"), QString("%1 ns").arg(t.minPeriodNs, 0, 'f', 3), true);
        setCard(m_setupCard, tr("建立时间裕量"), QString("%1 ns").arg(t.setupSlackNs, 0, 'f', 3), t.setupMet);
        setCard(m_holdCard, tr("保持时间裕量"), QString("%1 ns").arg(t.holdSlackNs, 0, 'f', 3), t.holdMet);
    }
    m_chart->setItems(m_data.utilization);
    m_cellTable->setRowCount(m_data.cells.size());
    for (int i = 0; i < m_data.cells.size(); ++i) {
        m_cellTable->setItem(i, 0, new QTableWidgetItem(m_data.cells[i].name));
        m_cellTable->setItem(i, 1, new QTableWidgetItem(QString::number(m_data.cells[i].count)));
    }
    m_pathCombo->blockSignals(true);
    m_pathCombo->clear();
    for (const auto &p : m_data.paths)
        m_pathCombo->addItem(QString("%1  [slack %2 ns]").arg(p.label).arg(p.slack, 0, 'f', 3));
    m_pathCombo->blockSignals(false);
    if (!m_data.paths.isEmpty()) {
        m_pathCombo->setCurrentIndex(0);
        showPath(0);
    }
    QString raw;
    if (!m_data.rawStat.isEmpty())
        raw += QString("===== %1 =====\n%2\n").arg(tr("资源占用"), m_data.rawStat);
    if (!m_data.rawTiming.isEmpty())
        raw += QString("===== %1 =====\n%2\n").arg(tr("时序报告"), m_data.rawTiming);
    m_raw->setPlainText(raw.isEmpty() ? tr("未找到报告文件，构建成功后将在此显示。") : raw);
}

void ReportWidget::clear()
{
    m_data = {};
    m_chart->setItems({});
    m_cellTable->setRowCount(0);
    m_pathCombo->clear();
    m_pathInfo->clear();
    m_diagram->setPath({});
    m_stageTable->setRowCount(0);
    m_raw->clear();
}