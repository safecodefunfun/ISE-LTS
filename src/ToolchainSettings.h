#pragma once

#include <QString>
#include <QDialog>

class QLineEdit;
class QCheckBox;

struct ToolchainConfig {
    QString silinxPath;
    QString loaderPath;
    QString buildTemplate;
    QString flashTemplate;
    QString flashPlatformTemplate;
    QString detectTemplate;
    QString simulatorPath;
    QString ghdlPath;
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
    QLineEdit *m_silinx;
    QLineEdit *m_loader;
    QLineEdit *m_build;
    QLineEdit *m_flash;
    QLineEdit *m_flashPlatform;
    QLineEdit *m_detect;
    QLineEdit *m_simulator;
    QLineEdit *m_ghdl;
    QCheckBox *m_dryRun;
};