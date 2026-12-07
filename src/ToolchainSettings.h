#pragma once

#include <QString>
#include <QDialog>

class QLineEdit;
class QCheckBox;

struct ToolchainConfig {
    QString yosysPath;
    QString nextpnrPath;
    QString silinxPath;
    QString loaderPath;
    QString synthTemplate;
    QString pnrTemplate;
    QString bitTemplate;
    QString flashTemplate;
    QString detectTemplate;
    bool dryRun = false;

    static ToolchainConfig load();
    void save() const;
    static ToolchainConfig defaults();
};

class ToolchainDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ToolchainDialog(const ToolchainConfig &config, QWidget *parent = nullptr);
    ToolchainConfig config() const;

private slots:
    void browseTool();
    void autoDetect();
    void restoreDefaults();

private:
    QLineEdit *m_yosys;
    QLineEdit *m_nextpnr;
    QLineEdit *m_silinx;
    QLineEdit *m_loader;
    QLineEdit *m_synth;
    QLineEdit *m_pnr;
    QLineEdit *m_bit;
    QLineEdit *m_flash;
    QLineEdit *m_detect;
    QCheckBox *m_dryRun;
};