#include "ToolchainSettings.h"
#include "BundledTools.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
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
    c.buildTemplate = "\"{silinx}\" build {sources} --part {device} --top {top} --ucf \"{ucf}\" --out-dir \"{builddir}\" -o \"{bit}\"";
    c.flashTemplate = "\"{loader}\" prog -d Basys2 -i 0 -f \"{bit}\"";
    c.flashPlatformTemplate = "\"{loader}\" prog -d Basys2 -i 1 -f \"{mcs}\"";
    c.detectTemplate = "\"{loader}\" enum";
    return c;
}

ToolchainConfig ToolchainConfig::load()
{
    QSettings s;
    ToolchainConfig c = defaults();
    c.silinxPath = s.value("tools/silinx").toString();
    c.loaderPath = s.value("tools/loader").toString();
    c.buildTemplate = s.value("templates/build", c.buildTemplate).toString();
    c.flashTemplate = s.value("templates/flash", c.flashTemplate).toString();
    c.flashPlatformTemplate = s.value("templates/flashPlatform", c.flashPlatformTemplate).toString();
    c.detectTemplate = s.value("templates/detect", c.detectTemplate).toString();
    c.simulatorPath = s.value("tools/simulator").toString();
    c.ghdlPath = s.value("tools/ghdl").toString();
    c.dryRun = s.value("tools/dryRun", false).toBool();
    // 未配置或配置失效时自动解析：包内捆绑工具 > PATH / 常见安装位置（不写回设置）
    const QString root = BundledTools::rootDir();
    c.silinxPath = BundledTools::resolveSilinx(c.silinxPath, root);
    c.loaderPath = BundledTools::resolveLoader(c.loaderPath);
    c.simulatorPath = BundledTools::resolveIverilog(c.simulatorPath, root);
    c.ghdlPath = BundledTools::resolveGhdl(c.ghdlPath, root);
    return c;
}

void ToolchainConfig::save() const
{
    QSettings s;
    s.setValue("tools/silinx", silinxPath);
    s.setValue("tools/loader", loaderPath);
    s.setValue("templates/build", buildTemplate);
    s.setValue("templates/flash", flashTemplate);
    s.setValue("templates/flashPlatform", flashPlatformTemplate);
    s.setValue("templates/detect", detectTemplate);
    s.setValue("tools/simulator", simulatorPath);
    s.setValue("tools/ghdl", ghdlPath);
    s.setValue("tools/dryRun", dryRun);
}

void ToolchainConfig::refreshMissing(const QString &root)
{
    // resolve* 对有效配置原样返回，仅空/失效路径走捆绑与 PATH 重查找
    silinxPath = BundledTools::resolveSilinx(silinxPath, root);
    loaderPath = BundledTools::resolveLoader(loaderPath);
    simulatorPath = BundledTools::resolveIverilog(simulatorPath, root);
    ghdlPath = BundledTools::resolveGhdl(ghdlPath, root);
}

void ToolchainConfig::refreshMissing()
{
    refreshMissing(BundledTools::rootDir());
}

ToolchainDialog::ToolchainDialog(const ToolchainConfig &config, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("工具链设置"));
    resize(760, 400);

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
    m_silinx = addPathRow("silinx-fpga CLI", config.silinxPath);
    m_loader = addPathRow("烧录器（djtgcfg）", config.loaderPath);
    m_simulator = addPathRow("仿真器（iverilog，可选）", config.simulatorPath);
    m_ghdl = addPathRow("VHDL 仿真器（GHDL，可选）", config.ghdlPath);

    auto *tplGroup = new QGroupBox(tr("命令模板（占位符：{sources} {top} {device} {ucf} {builddir} {bit} {mcs}）"));
    auto *tplForm = new QFormLayout(tplGroup);
    m_build = new QLineEdit(config.buildTemplate);
    m_flash = new QLineEdit(config.flashTemplate);
    m_flashPlatform = new QLineEdit(config.flashPlatformTemplate);
    m_detect = new QLineEdit(config.detectTemplate);
    tplForm->addRow(tr("构建"), m_build);
    tplForm->addRow(tr("烧录 FPGA"), m_flash);
    tplForm->addRow(tr("烧录 Flash（断电保持）"), m_flashPlatform);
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
    layout->addWidget(new QLabel(tr("提示：发行包已内置 silinx-fpga / Icarus Verilog / GHDL（tools/ 目录，自动优先使用）；"
                                   "烧录需安装 Digilent Adept（安装包 tools/adept 内附安装程序）。也可自行 npm install -g silinx-fpga。")));
    layout->addWidget(buttons);
}

ToolchainConfig ToolchainDialog::config() const
{
    ToolchainConfig c;
    c.silinxPath = m_silinx->text().trimmed();
    c.loaderPath = m_loader->text().trimmed();
    c.buildTemplate = m_build->text();
    c.flashTemplate = m_flash->text();
    c.flashPlatformTemplate = m_flashPlatform->text();
    c.detectTemplate = m_detect->text();
    c.simulatorPath = m_simulator->text().trimmed();
    c.ghdlPath = m_ghdl->text().trimmed();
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
    const QString root = BundledTools::rootDir();
    if (m_silinx->text().isEmpty())
        m_silinx->setText(BundledTools::resolveSilinx(QString(), root));
    if (m_simulator->text().isEmpty())
        m_simulator->setText(BundledTools::resolveIverilog(QString(), root));
    if (m_ghdl->text().isEmpty())
        m_ghdl->setText(BundledTools::resolveGhdl(QString(), root));
    if (m_loader->text().isEmpty())
        m_loader->setText(BundledTools::resolveLoader(QString()));
}

void ToolchainDialog::restoreDefaults()
{
    const auto d = ToolchainConfig::defaults();
    m_build->setText(d.buildTemplate);
    m_flash->setText(d.flashTemplate);
    m_flashPlatform->setText(d.flashPlatformTemplate);
    m_detect->setText(d.detectTemplate);
}