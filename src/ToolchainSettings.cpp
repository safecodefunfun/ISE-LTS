#include "ToolchainSettings.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

ToolchainConfig ToolchainConfig::defaults()
{
    ToolchainConfig c;
    c.synthTemplate = "\"{yosys}\" -p \"read_verilog {sources}; synth -top {top} -flatten; write_json {netlist}\"";
    c.pnrTemplate = "\"{nextpnr}\" --device {device} --json {netlist} --ucf \"{ucf}\" --report \"{report}\" --output \"{pnrout}\"";
    c.bitTemplate = "\"{silinx}\" bitgen --device {device} --input \"{pnrout}\" --output \"{bit}\"";
    c.flashTemplate = "\"{loader}\" -b basys2 \"{bit}\"";
    c.detectTemplate = "\"{loader}\" --detect";
    return c;
}

ToolchainConfig ToolchainConfig::load()
{
    QSettings s;
    ToolchainConfig c = defaults();
    c.yosysPath = s.value("tools/yosys").toString();
    c.nextpnrPath = s.value("tools/nextpnr").toString();
    c.silinxPath = s.value("tools/silinx").toString();
    c.loaderPath = s.value("tools/loader").toString();
    c.synthTemplate = s.value("templates/synth", c.synthTemplate).toString();
    c.pnrTemplate = s.value("templates/pnr", c.pnrTemplate).toString();
    c.bitTemplate = s.value("templates/bit", c.bitTemplate).toString();
    c.flashTemplate = s.value("templates/flash", c.flashTemplate).toString();
    c.detectTemplate = s.value("templates/detect", c.detectTemplate).toString();
    c.dryRun = s.value("tools/dryRun", false).toBool();
    return c;
}

void ToolchainConfig::save() const
{
    QSettings s;
    s.setValue("tools/yosys", yosysPath);
    s.setValue("tools/nextpnr", nextpnrPath);
    s.setValue("tools/silinx", silinxPath);
    s.setValue("tools/loader", loaderPath);
    s.setValue("templates/synth", synthTemplate);
    s.setValue("templates/pnr", pnrTemplate);
    s.setValue("templates/bit", bitTemplate);
    s.setValue("templates/flash", flashTemplate);
    s.setValue("templates/detect", detectTemplate);
    s.setValue("tools/dryRun", dryRun);
}

ToolchainDialog::ToolchainDialog(const ToolchainConfig &config, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("工具链设置"));
    resize(760, 520);

    auto *layout = new QVBoxLayout(this);

    auto *pathGroup = new QGroupBox(tr("工具路径（留空表示未配置）"));
    auto *pathForm = new QFormLayout(pathGroup);
    auto addPathRow = [&](const QString &label, const QString &value) {
        auto *edit = new QLineEdit(value);
        auto *browse = new QPushButton(tr("浏览…"));
        browse->setProperty("targetEdit", QVariant::fromValue<QObject *>(edit));
        connect(browse, &QPushButton::clicked, this, &ToolchainDialog::browseTool);
        auto *row = new QWidget;
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(edit, 1);
        h->addWidget(browse);
        pathForm->addRow(label, row);
        return edit;
    };
    m_yosys = addPathRow("Yosys", config.yosysPath);
    m_nextpnr = addPathRow("nextpnr", config.nextpnrPath);
    m_silinx = addPathRow("silinx-fpga CLI", config.silinxPath);
    m_loader = addPathRow("openFPGALoader", config.loaderPath);

    auto *tplGroup = new QGroupBox(tr("命令模板（占位符：{sources} {top} {device} {ucf} {netlist} {pnrout} {report} {bit}）"));
    auto *tplForm = new QFormLayout(tplGroup);
    m_synth = new QLineEdit(config.synthTemplate);
    m_pnr = new QLineEdit(config.pnrTemplate);
    m_bit = new QLineEdit(config.bitTemplate);
    m_flash = new QLineEdit(config.flashTemplate);
    m_detect = new QLineEdit(config.detectTemplate);
    tplForm->addRow(tr("综合"), m_synth);
    tplForm->addRow(tr("布局布线"), m_pnr);
    tplForm->addRow(tr("比特流"), m_bit);
    tplForm->addRow(tr("烧录"), m_flash);
    tplForm->addRow(tr("检测板卡"), m_detect);

    m_dryRun = new QCheckBox(tr("演示模式：不实际调用工具，仅校验输入并打印将执行的命令"));
    m_dryRun->setChecked(config.dryRun);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *detectBtn = buttons->addButton(tr("自动检测 PATH"), QDialogButtonBox::ActionRole);
    auto *resetBtn = buttons->addButton(tr("恢复默认模板"), QDialogButtonBox::ActionRole);
    connect(detectBtn, &QPushButton::clicked, this, &ToolchainDialog::autoDetect);
    connect(resetBtn, &QPushButton::clicked, this, &ToolchainDialog::restoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    layout->addWidget(pathGroup);
    layout->addWidget(tplGroup);
    layout->addWidget(m_dryRun);
    layout->addWidget(new QLabel(tr("提示：silinx-fpga 可通过 npm 安装（npm install -g silinx-fpga），此处填其可执行文件路径。")));
    layout->addWidget(buttons);
}

ToolchainConfig ToolchainDialog::config() const
{
    ToolchainConfig c;
    c.yosysPath = m_yosys->text().trimmed();
    c.nextpnrPath = m_nextpnr->text().trimmed();
    c.silinxPath = m_silinx->text().trimmed();
    c.loaderPath = m_loader->text().trimmed();
    c.synthTemplate = m_synth->text();
    c.pnrTemplate = m_pnr->text();
    c.bitTemplate = m_bit->text();
    c.flashTemplate = m_flash->text();
    c.detectTemplate = m_detect->text();
    c.dryRun = m_dryRun->isChecked();
    return c;
}

void ToolchainDialog::browseTool()
{
    auto *edit = qobject_cast<QLineEdit *>(sender()->property("targetEdit").value<QObject *>());
    if (!edit)
        return;
    const QString path = QFileDialog::getOpenFileName(this, tr("选择可执行文件"), edit->text());
    if (!path.isEmpty())
        edit->setText(QDir::toNativeSeparators(path));
}

void ToolchainDialog::autoDetect()
{
    const auto find = [](const QString &name) {
        return QStandardPaths::findExecutable(name);
    };
    if (m_yosys->text().isEmpty()) m_yosys->setText(find("yosys"));
    if (m_nextpnr->text().isEmpty()) {
        QString p = find("nextpnr-himbaechel");
        if (p.isEmpty()) p = find("nextpnr");
        m_nextpnr->setText(p);
    }
    if (m_silinx->text().isEmpty()) m_silinx->setText(find("silinx-fpga"));
    if (m_loader->text().isEmpty()) m_loader->setText(find("openFPGALoader"));
}

void ToolchainDialog::restoreDefaults()
{
    const auto d = ToolchainConfig::defaults();
    m_synth->setText(d.synthTemplate);
    m_pnr->setText(d.pnrTemplate);
    m_bit->setText(d.bitTemplate);
    m_flash->setText(d.flashTemplate);
    m_detect->setText(d.detectTemplate);
}