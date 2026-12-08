#include "PinConstraintWidget.h"

#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QTableWidget>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

namespace {

struct Cell {
    QString pin;
    QRectF rect;
};

struct GroupBox {
    QString title;
    QRectF rect;
};

// 板面布局（虚拟坐标 780x400，按实物照片方位：Pmod 顶边、USB/PS2 左、VGA 右、
// 数码管右中、LED 排在中下、拨码与按键底边）。Cell.pin 为封装引脚，与核对结果同键。
QVector<Cell> boardCells()
{
    QVector<Cell> cells;
    const QStringList pmodPins = {"B2", "A3", "J3", "B5", "C6", "B6", "C5", "B7",
                                  "A9", "B9", "A10", "C9", "C12", "A13", "C13", "D12"};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            cells.append({pmodPins[i * 4 + j], QRectF(40 + i * 190 + j * 38, 26, 36, 26)});
    cells.append({"B1", QRectF(20, 86, 54, 24)});
    cells.append({"C3", QRectF(76, 86, 54, 24)});
    cells.append({"B8", QRectF(20, 136, 54, 24)});
    cells.append({"M6", QRectF(76, 136, 54, 24)});
    const QStringList usbPins = {"N2", "M2", "M1", "L1", "L2", "H2",
                                 "H1", "H3", "F2", "F1", "D2", "C2"};
    for (int i = 0; i < usbPins.size(); ++i)
        cells.append({usbPins[i], QRectF(20 + (i % 4) * 38, 186 + (i / 4) * 24, 36, 22)});
    const QStringList vga1 = {"C14", "D13", "F13", "F14", "G13"};
    const QStringList vga2 = {"G14", "H13", "J13", "J14", "K13"};
    for (int i = 0; i < 5; ++i) {
        cells.append({vga1[i], QRectF(420 + i * 68, 86, 66, 26)});
        cells.append({vga2[i], QRectF(420 + i * 68, 114, 66, 26)});
    }
    const QStringList an = {"K14", "M13", "J12", "F12"};
    for (int i = 0; i < 4; ++i)
        cells.append({an[i], QRectF(420 + i * 85, 166, 82, 30)});
    const QStringList seg = {"L14", "H12", "N14", "N11", "P12", "L13", "M12", "N13"};
    for (int i = 0; i < seg.size(); ++i)
        cells.append({seg[i], QRectF(420 + i * 42, 198, 40, 22)});
    const QStringList led = {"G1", "P4", "N4", "N5", "P6", "P7", "M11", "M5"};
    for (int i = 0; i < 8; ++i)
        cells.append({led[i], QRectF(40 + i * 46, 278, 44, 30)});
    const QStringList sw = {"N3", "E2", "F3", "G3", "B4", "K3", "L3", "P11"};
    for (int i = 0; i < 8; ++i)
        cells.append({sw[i], QRectF(40 + i * 46, 332, 44, 34)});
    const QStringList btn = {"A7", "M4", "C11", "G12"};
    for (int i = 0; i < 4; ++i)
        cells.append({btn[i], QRectF(440 + i * 60, 332, 56, 34)});
    return cells;
}

QVector<GroupBox> boardGroups()
{
    return {
        {"Pmod JA", QRectF(40, 10, 152, 14)},   {"Pmod JB", QRectF(230, 10, 152, 14)},
        {"Pmod JC", QRectF(420, 10, 152, 14)},  {"Pmod JD", QRectF(610, 10, 152, 14)},
        {"PS/2", QRectF(20, 70, 110, 14)},      {"时钟", QRectF(20, 120, 110, 14)},
        {"USB 数据口", QRectF(20, 170, 150, 14)},
        {"VGA", QRectF(420, 70, 340, 14)},      {"数码管", QRectF(420, 150, 340, 14)},
        {"LED", QRectF(40, 262, 368, 14)},      {"拨码开关", QRectF(40, 316, 368, 14)},
        {"按键", QRectF(440, 316, 240, 14)},
    };
}

struct Palette {
    QColor boardBg, boardBorder, deco, decoText, title;
    QColor freeBg, freeBorder, freeText;
    QColor okBg, okBorder, okText;
    QColor badBg, badBorder, badText;
    QColor warnBg, warnBorder, warnText;
    QColor sel;
};

Palette boardPalette(bool dark)
{
    if (dark)
        return {QColor(38, 39, 43), QColor(70, 71, 76), QColor(47, 48, 52), QColor(150, 152, 158),
                QColor(160, 162, 168),
                QColor(55, 56, 60), QColor(85, 86, 90), QColor(154, 154, 154),
                QColor(30, 58, 36), QColor(76, 175, 80), QColor(165, 214, 167),
                QColor(70, 38, 42), QColor(239, 83, 80), QColor(239, 154, 154),
                QColor(69, 58, 26), QColor(212, 160, 23), QColor(255, 224, 130),
                QColor(100, 181, 246)};
    return {QColor(247, 249, 252), QColor(200, 205, 214), QColor(227, 232, 240), QColor(90, 96, 108),
            QColor(110, 116, 128),
            QColor(236, 236, 236), QColor(200, 200, 200), QColor(119, 119, 119),
            QColor(217, 242, 217), QColor(67, 160, 71), QColor(27, 94, 32),
            QColor(248, 215, 218), QColor(198, 40, 40), QColor(183, 28, 28),
            QColor(255, 243, 205), QColor(184, 134, 11), QColor(122, 92, 0),
            QColor(47, 128, 237)};
}

QString statusOf(const PinAnalysis &a, const QString &pin)
{
    if (a.pinUsers.value(pin).isEmpty())
        return QStringLiteral("free");
    for (const auto &e : a.entries)
        if (e.loc.pin == pin)
            return e.status;
    return QStringLiteral("ok");
}

QString statusText(const QString &st)
{
    if (st == "conflict") return QStringLiteral("冲突");
    if (st == "unknown") return QStringLiteral("未知引脚");
    if (st == "dir") return QStringLiteral("方向不符");
    return QStringLiteral("正常");
}

} // namespace

// 板面画布：无信号槽需求，回调由父面板注入
class BoardCanvas : public QWidget
{
public:
    explicit BoardCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("BoardCanvas"));
        setMouseTracking(true);
        setMinimumSize(320, 180);
    }
    void setAnalysis(const PinAnalysis &a) { m_analysis = a; update(); }
    void setDark(bool dark) { m_dark = dark; update(); }
    // 选中端口后高亮可分配目标（Logisim 式兼容目标提示）
    void setSelection(const QString &base, const QString &dir, bool bus, bool active)
    {
        m_selBase = base; m_selDir = dir; m_selBus = bus; m_selActive = active; update();
    }
    std::function<void(const QString &)> onPick;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal s = qMin(width() / 780.0, height() / 400.0);
        p.translate((width() - 780 * s) / 2, (height() - 400 * s) / 2);
        p.scale(s, s);
        const Palette pal = boardPalette(m_dark);
        p.setPen(QPen(pal.boardBorder, 1.5));
        p.setBrush(pal.boardBg);
        p.drawRoundedRect(QRectF(4, 4, 772, 392), 10, 10);
        p.setPen(pal.decoText);
        p.setBrush(pal.deco);
        p.drawRoundedRect(QRectF(180, 86, 220, 140), 6, 6);
        QFont f = p.font();
        f.setPixelSize(15);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(180, 120, 220, 24), Qt::AlignCenter, "Xilinx Spartan-3E");
        f.setPixelSize(11);
        f.setBold(false);
        p.setFont(f);
        p.drawText(QRectF(180, 146, 220, 20), Qt::AlignCenter, "XC3S100E / XC3S250E · CP132");
        f.setPixelSize(10);
        p.setFont(f);
        p.setPen(pal.title);
        for (const auto &g : boardGroups())
            p.drawText(g.rect, Qt::AlignLeft | Qt::AlignVCenter, g.title);
        for (const auto &c : boardCells())
            drawCell(p, pal, c);
        f.setPixelSize(9);
        p.setFont(f);
        p.setPen(pal.title);
        p.drawText(QRectF(20, 372, 740, 12), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("BASYS2 板载资源 · 引脚数据：Digilent Basys2 Reference Manual"));
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        const QString pin = hit(e->position());
        if (pin.isEmpty()) {
            QToolTip::hideText();
            return;
        }
        const BoardPin *bp = BoardPins::find(pin);
        const QStringList users = m_analysis.pinUsers.value(pin);
        QString text = QStringLiteral("%1 · 引脚 %2 · %3")
                           .arg(bp ? bp->resource : pin, pin,
                                bp ? BoardPins::groupLabel(bp->group) : QString());
        text += users.isEmpty() ? QStringLiteral("\n空闲（未约束）")
                                : QStringLiteral("\n占用：%1").arg(users.join(", "));
        const QString st = statusOf(m_analysis, pin);
        if (st == "conflict") text += QStringLiteral("\n状态：引脚冲突");
        else if (st == "dir") text += QStringLiteral("\n状态：方向不符");
        else if (st == "unknown") text += QStringLiteral("\n状态：未知引脚");
        if (m_selActive && assignable(pin))
            text += QStringLiteral("\n点击分配给所选端口");
        QToolTip::showText(e->globalPosition().toPoint(), text, this);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton)
            return;
        const QString pin = hit(e->position());
        if (!pin.isEmpty() && onPick)
            onPick(pin);
    }

private:
    QString hit(const QPointF &pos) const
    {
        const qreal s = qMin(width() / 780.0, height() / 400.0);
        const QPointF v((pos.x() - (width() - 780 * s) / 2) / s,
                        (pos.y() - (height() - 400 * s) / 2) / s);
        for (const auto &c : boardCells())
            if (c.rect.contains(v))
                return c.pin;
        return QString();
    }

    bool assignable(const QString &pin) const
    {
        const BoardPin *bp = BoardPins::find(pin);
        if (!bp || !BoardPins::dirCompatible(bp->dir, m_selDir))
            return false;
        const QStringList users = m_analysis.pinUsers.value(pin);
        for (const auto &u : users) {
            QString n = u.toLower();
            n.replace('<', '[').replace('>', ']');
            if (n.section('[', 0, 0) != m_selBase)
                return false;
        }
        if (m_selBus)
            return !BoardPins::busGroupFor(pin).isEmpty();
        return true;
    }

    void drawCell(QPainter &p, const Palette &pal, const Cell &c)
    {
        const QString st = statusOf(m_analysis, c.pin);
        QColor bg = pal.freeBg, border = pal.freeBorder, text = pal.freeText;
        if (st == "ok") { bg = pal.okBg; border = pal.okBorder; text = pal.okText; }
        else if (st == "conflict" || st == "unknown") { bg = pal.badBg; border = pal.badBorder; text = pal.badText; }
        else if (st == "dir") { bg = pal.warnBg; border = pal.warnBorder; text = pal.warnText; }
        p.setPen(QPen(border, st == "free" ? 1.0 : 1.6));
        p.setBrush(bg);
        p.drawRoundedRect(c.rect, 4, 4);
        if (m_selActive && assignable(c.pin)) {
            p.setPen(QPen(pal.sel, 2.2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(c.rect.adjusted(-2, -2, 2, 2), 6, 6);
        }
        p.setPen(text);
        QFont f = p.font();
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        const BoardPin *bp = BoardPins::find(c.pin);
        p.drawText(c.rect.adjusted(0, 1, 0, -9), Qt::AlignCenter, bp ? bp->resource : c.pin);
        f.setPixelSize(8);
        f.setBold(false);
        p.setFont(f);
        p.drawText(c.rect.adjusted(0, 10, 0, -1), Qt::AlignCenter, c.pin);
    }

    PinAnalysis m_analysis;
    QString m_selBase, m_selDir;
    bool m_selBus = false, m_selActive = false;
    bool m_dark = false;
};

PinConstraintWidget::PinConstraintWidget(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    auto *top = new QHBoxLayout;
    m_summary = new QLabel(tr("未打开工程"));
    m_legend = new QLabel;
    m_refreshBtn = new QPushButton(tr("重置为文件"));
    m_refreshBtn->setToolTip(tr("放弃未生成的分配，重新从工程 UCF 文件读取"));
    top->addWidget(m_summary, 1);
    top->addWidget(m_legend);
    top->addWidget(m_refreshBtn);
    root->addLayout(top);

    m_split = new QSplitter(Qt::Horizontal);
    m_canvas = new BoardCanvas;
    m_canvas->onPick = [this](const QString &pin) { onBoardPick(pin); };
    auto *right = new QWidget;
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(new QLabel(tr("顶层端口（选中后点击板图分配；总线可整组映射）")));
    m_portTree = new QTreeWidget;
    m_portTree->setHeaderLabels({tr("端口 / 位"), tr("方向"), tr("引脚")});
    m_portTree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_portTree->setRootIsDecorated(true);
    m_portTree->setSelectionMode(QAbstractItemView::SingleSelection);
    rightLayout->addWidget(m_portTree, 1);
    rightLayout->addWidget(new QLabel(tr("UCF 约束核对（双击行跳转源码）")));
    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({tr("信号"), tr("引脚"), tr("板载资源"), tr("状态"), tr("位置")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->verticalHeader()->hide();
    rightLayout->addWidget(m_table, 1);
    rightLayout->addWidget(new QLabel(tr("缺 LOC 约束的顶层端口（工具链会静默随机分配引脚）")));
    m_missing = new QListWidget;
    m_missing->setMaximumHeight(72);
    rightLayout->addWidget(m_missing);
    m_split->addWidget(m_canvas);
    m_split->addWidget(right);
    m_split->setStretchFactor(0, 3);
    m_split->setStretchFactor(1, 2);
    root->addWidget(m_split, 1);

    auto *bottom = new QHBoxLayout;
    m_hint = new QLabel(tr("选中端口后点击板图资源分配引脚；「生成 UCF」写回文件"));
    m_target = new QComboBox;
    m_target->setToolTip(tr("生成目标 UCF 文件"));
    m_clearBtn = new QPushButton(tr("清除所选约束"));
    m_generateBtn = new QPushButton(tr("生成 UCF 文件"));
    bottom->addWidget(m_hint, 1);
    bottom->addWidget(new QLabel(tr("目标：")));
    bottom->addWidget(m_target);
    bottom->addWidget(m_clearBtn);
    bottom->addWidget(m_generateBtn);
    root->addLayout(bottom);

    connect(m_refreshBtn, &QPushButton::clicked, this, [this] { refresh(m_project); });
    connect(m_clearBtn, &QPushButton::clicked, this, [this] { clearSelected(); });
    connect(m_generateBtn, &QPushButton::clicked, this, [this] { generate(); });
    connect(m_portTree, &QTreeWidget::itemSelectionChanged, this, [this] {
        auto *item = m_portTree->currentItem();
        if (!item) {
            m_selBit = -2;
            m_selBase.clear();
        } else {
            m_selBase = item->data(0, Qt::UserRole).toString();
            m_selBit = item->data(0, Qt::UserRole + 1).toInt();
        }
        const VPort *port = nullptr;
        for (const auto &p : m_portList)
            if (p.name.toLower() == m_selBase)
                port = &p;
        const bool bus = port && port->ranged && port->widthKnown
                         && qAbs(port->hi - port->lo) + 1 > 1 && m_selBit == -1;
        m_canvas->setSelection(m_selBase, port ? port->direction : QString(), bus, m_selBit != -2);
        m_hint->setText(m_selBit == -2
                            ? tr("选中端口后点击板图资源分配引脚；「生成 UCF」写回文件")
                            : tr("已选 %1 — 点击蓝框资源分配%2")
                                  .arg(m_selBase, bus ? tr("（整组）") : QString()));
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || row >= m_analysis.entries.size())
            return;
        const auto &loc = m_analysis.entries[row].loc;
        if (!loc.file.isEmpty())
            emit jumpTo(loc.file, loc.line);
    });
    setDark(false);
}

void PinConstraintWidget::refresh(const ProjectData &project)
{
    m_project = project;
    m_selBit = -2;
    m_selBase.clear();
    QString source;
    for (const auto &s : project.sources) {
        QFile f(s);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            source += QString::fromUtf8(f.readAll()) + '\n';
    }
    m_portList = VerilogPorts::parseTopPorts(source, project.topModule);
    m_working = BoardPins::parseUcf(project.constraints);
    m_target->blockSignals(true);
    m_target->clear();
    for (const auto &c : project.constraints)
        m_target->addItem(QFileInfo(c).fileName(), c);
    m_target->addItem(tr("<新建 generated.ucf>"), QString());
    m_target->setCurrentIndex(0);
    m_target->blockSignals(false);
    rebuild();
}

void PinConstraintWidget::rebuild()
{
    m_analysis = BoardPins::analyzeLocs(m_project.sources, m_project.topModule, m_working);
    int pending = 0;
    for (const auto &e : m_analysis.entries)
        if (e.loc.file.isEmpty())
            ++pending;
    if (m_project.dir.isEmpty())
        m_summary->setText(tr("未打开工程"));
    else
        m_summary->setText(tr("约束 %1 条（待生成 %2）· 冲突 %3 · 未知引脚 %4 · 方向不符 %5 · 缺约束 %6")
                               .arg(m_analysis.entries.size()).arg(pending)
                               .arg(m_analysis.conflicts).arg(m_analysis.unknown)
                               .arg(m_analysis.dirMismatch).arg(m_analysis.missing.size()));
    fillTable();
    fillPortTree();
    m_canvas->setAnalysis(m_analysis);
    const VPort *port = nullptr;
    for (const auto &p : m_portList)
        if (p.name.toLower() == m_selBase)
            port = &p;
    const bool bus = port && port->ranged && port->widthKnown
                     && qAbs(port->hi - port->lo) + 1 > 1 && m_selBit == -1;
    m_canvas->setSelection(m_selBase, port ? port->direction : QString(), bus, m_selBit != -2);
}

void PinConstraintWidget::fillTable()
{
    m_table->setRowCount(m_analysis.entries.size());
    const Palette pal = boardPalette(m_dark);
    for (int row = 0; row < m_analysis.entries.size(); ++row) {
        const auto &e = m_analysis.entries[row];
        const QStringList cols = {e.loc.display, e.loc.pin,
                                  e.resource.isEmpty() ? QStringLiteral("—")
                                                       : QStringLiteral("%1 · %2").arg(e.resource, BoardPins::groupLabel(e.group)),
                                  statusText(e.status),
                                  e.loc.file.isEmpty() ? tr("待生成")
                                                       : QStringLiteral("%1:%2").arg(QFileInfo(e.loc.file).fileName()).arg(e.loc.line)};
        QColor bg = pal.okBg;
        if (e.status == "conflict" || e.status == "unknown") bg = pal.badBg;
        else if (e.status == "dir") bg = pal.warnBg;
        for (int col = 0; col < cols.size(); ++col) {
            auto *item = new QTableWidgetItem(cols[col]);
            item->setBackground(bg);
            item->setToolTip(e.detail.isEmpty() ? cols[col] : e.detail);
            if (col == 0)
                item->setData(Qt::UserRole, e.loc.pin);
            m_table->setItem(row, col, item);
        }
    }
    m_missing->clear();
    if (m_analysis.missing.isEmpty()) {
        auto *item = new QListWidgetItem(tr("（无）"));
        item->setFlags(Qt::NoItemFlags);
        m_missing->addItem(item);
    } else {
        m_missing->addItems(m_analysis.missing);
    }
}

void PinConstraintWidget::fillPortTree()
{
    m_portTree->blockSignals(true);
    m_portTree->clear();
    QHash<QString, QString> pinByNet;
    for (const auto &loc : m_working)
        pinByNet.insert(loc.net, loc.pin + (loc.file.isEmpty() ? QStringLiteral(" *") : QString()));
    for (const auto &p : m_portList) {
        const QString base = p.name.toLower();
        QStringList bits;
        if (!p.ranged || !p.widthKnown)
            bits << base;
        else
            for (int i = qMin(p.hi, p.lo); i <= qMax(p.hi, p.lo); ++i)
                bits << QString("%1[%2]").arg(base).arg(i);
        auto *parent = new QTreeWidgetItem(m_portTree);
        parent->setText(0, p.name + (p.ranged ? QStringLiteral(" [%1:%2]").arg(p.hi).arg(p.lo) : QString()));
        parent->setText(1, p.direction);
        parent->setText(2, bits.size() == 1 ? pinByNet.value(bits.first(), tr("—")) : tr("%1 位").arg(bits.size()));
        parent->setData(0, Qt::UserRole, base);
        parent->setData(0, Qt::UserRole + 1, -1);
        if (bits.size() > 1) {
            for (int i = 0; i < bits.size(); ++i) {
                auto *child = new QTreeWidgetItem(parent);
                child->setText(0, bits[i]);
                child->setText(1, p.direction);
                child->setText(2, pinByNet.value(bits[i], tr("—")));
                child->setData(0, Qt::UserRole, base);
                child->setData(0, Qt::UserRole + 1, i);
            }
        }
        if (base == m_selBase)
            m_portTree->setCurrentItem(parent);
    }
    m_portTree->expandAll();
    m_portTree->blockSignals(false);
}

void PinConstraintWidget::selectPin(const QString &pin)
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto *item = m_table->item(row, 0);
        if (item && item->data(Qt::UserRole).toString() == pin) {
            m_table->setCurrentCell(row, 0);
            m_table->scrollToItem(item);
            return;
        }
    }
}

QStringList PinConstraintWidget::selectedBits() const
{
    QStringList bits;
    for (const auto &p : m_portList) {
        if (p.name.toLower() != m_selBase)
            continue;
        if (!p.ranged || !p.widthKnown) {
            bits << m_selBase;
        } else if (m_selBit >= 0) {
            bits << QString("%1[%2]").arg(m_selBase).arg(qMin(p.hi, p.lo) + m_selBit);
        } else {
            for (int i = qMin(p.hi, p.lo); i <= qMax(p.hi, p.lo); ++i)
                bits << QString("%1[%2]").arg(m_selBase).arg(i);
        }
    }
    return bits;
}

void PinConstraintWidget::onBoardPick(const QString &pin)
{
    if (m_selBit == -2) {
        selectPin(pin);
        return;
    }
    const BoardPin *bp = BoardPins::find(pin);
    if (!bp) {
        m_hint->setText(tr("引脚 %1 不在板载用户引脚表中").arg(pin));
        return;
    }
    QString portDir;
    for (const auto &p : m_portList)
        if (p.name.toLower() == m_selBase)
            portDir = p.direction;
    const QStringList bits = selectedBits();
    const bool bus = bits.size() > 1 && m_selBit == -1;
    QStringList targets;
    if (bus) {
        const QString group = BoardPins::busGroupFor(pin);
        if (group.isEmpty()) {
            m_hint->setText(tr("总线端口请点击 LED / 拨码 / 按键 / 数码管 组内任一资源整组分配"));
            return;
        }
        targets = BoardPins::busGroupPins(group);
        targets = targets.mid(0, bits.size());
    } else {
        targets << pin;
    }
    for (const auto &t : targets) {
        const BoardPin *tb = BoardPins::find(t);
        if (!tb || !BoardPins::dirCompatible(tb->dir, portDir)) {
            m_hint->setText(tr("方向不符：%1 端口不能接 %2（%3 器件）")
                                .arg(portDir, tb ? tb->resource : t,
                                     tb && tb->dir == "in" ? tr("输入") : tr("输出")));
            return;
        }
        for (const auto &u : m_analysis.pinUsers.value(t)) {
            QString n = u.toLower();
            n.replace('<', '[').replace('>', ']');
            if (n.section('[', 0, 0) != m_selBase) {
                m_hint->setText(tr("引脚 %1 已被 %2 占用，先清除其约束再分配").arg(t, u));
                return;
            }
        }
    }
    for (int i = 0; i < bits.size(); ++i) {
        const QString net = bits[i];
        for (int k = m_working.size() - 1; k >= 0; --k)
            if (m_working[k].net == net)
                m_working.removeAt(k);
        if (i < targets.size()) {
            UcfLoc loc;
            loc.net = net;
            loc.display = net;
            loc.display.replace('[', '<').replace(']', '>');
            loc.pin = targets[i];
            m_working.append(loc);
        }
    }
    rebuild();
    m_hint->setText(bus
                        ? tr("已整组分配 %1 → %2 位（待生成）%3")
                              .arg(m_selBase).arg(qMin(bits.size(), targets.size()))
                              .arg(bits.size() > targets.size() ? tr("，组内引脚不足，剩余位未分配") : QString())
                        : tr("已分配 %1 → %2（待生成）").arg(bits.value(0), pin));
}

void PinConstraintWidget::clearSelected()
{
    if (m_selBit == -2) {
        m_hint->setText(tr("先在端口树中选中要清除的端口"));
        return;
    }
    const QStringList bits = selectedBits();
    int removed = 0;
    for (int k = m_working.size() - 1; k >= 0; --k)
        if (bits.contains(m_working[k].net)) {
            m_working.removeAt(k);
            ++removed;
        }
    rebuild();
    m_hint->setText(tr("已清除 %1 条约束（待生成）").arg(removed));
}

void PinConstraintWidget::generate()
{
    if (!m_project.isValid()) {
        m_hint->setText(tr("请先打开工程"));
        return;
    }
    const QString target = m_target->currentData().toString();
    const bool isNew = target.isEmpty();
    const QString path = isNew ? m_project.dir + "/generated.ucf" : target;
    const QString text = BoardPins::generateUcfText(m_working, isNew ? QString() : path);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_hint->setText(tr("无法写入 %1").arg(path));
        return;
    }
    f.write(text.toUtf8());
    if (!f.commit()) {
        m_hint->setText(tr("写入失败 %1").arg(path));
        return;
    }
    if (isNew)
        emit constraintFileAdded(path);
    emit ucfWritten(path);
    m_hint->setText(tr("已生成 %1 条约束 → %2").arg(m_working.size()).arg(QFileInfo(path).fileName()));
}

void PinConstraintWidget::setDark(bool dark)
{
    m_dark = dark;
    m_canvas->setDark(dark);
    const QString free = dark ? "#9a9a9a" : "#777777";
    const QString ok = dark ? "#a5d6a7" : "#1b5e20";
    const QString bad = dark ? "#ef9a9a" : "#b71c1c";
    const QString warn = dark ? "#ffe082" : "#7a5c00";
    const QString sel = dark ? "#64b5f6" : "#2f80ed";
    m_legend->setText(QStringLiteral("<span style='color:%1'>■</span> %2&nbsp;&nbsp;"
                                     "<span style='color:%3'>■</span> %4&nbsp;&nbsp;"
                                     "<span style='color:%5'>■</span> %6&nbsp;&nbsp;"
                                     "<span style='color:%7'>■</span> %8&nbsp;&nbsp;"
                                     "<span style='color:%9'>□</span> %10")
                          .arg(free, tr("空闲"), ok, tr("已约束"), bad, tr("冲突/未知"), warn, tr("方向不符"),
                               sel, tr("可分配")));
    fillTable();
}

PinConstraintDialog::PinConstraintDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("引脚约束可视化 — ISE(LTS)"));
    setModal(false);
    resize(1280, 820);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    widget = new PinConstraintWidget(this);
    layout->addWidget(widget);
}