#include "ProjectManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

static const char *kProjectExt = ".ilsproj";

QString ProjectData::projectFilePath() const
{
    return QDir(dir).filePath(name + kProjectExt);
}

QString ProjectData::buildDir() const
{
    return QDir(dir).filePath("build");
}

ProjectManager::ProjectManager(QObject *parent) : QObject(parent) {}

QStringList ProjectManager::supportedDevices()
{
    return {"xc3s250e-cp132-4", "xc3s100e-cp132-4"};
}

bool ProjectManager::createProject(const QString &dir, const QString &name,
                                   const QString &device, QString *error)
{
    QDir d(dir);
    if (!d.exists() && !d.mkpath(".")) {
        if (error) *error = QObject::tr("无法创建工程目录：%1").arg(dir);
        return false;
    }
    ProjectData p;
    p.name = name;
    p.dir = d.absolutePath();
    p.device = device;
    p.topModule = "top";

    const QString vPath = d.filePath("top.v");
    const QString ucfPath = d.filePath("basys2.ucf");
    QFile v(vPath);
    if (!v.exists()) {
        if (!v.open(QIODevice::WriteOnly | QIODevice::Text)) {
            if (error) *error = QObject::tr("无法创建源文件：%1").arg(vPath);
            return false;
        }
        v.write("module top(\n    input  wire clk,\n    input  wire btn,\n    output wire led\n);\n    assign led = btn;\nendmodule\n");
        v.close();
    }
    QFile ucf(ucfPath);
    if (!ucf.exists()) {
        if (!ucf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            if (error) *error = QObject::tr("无法创建约束文件：%1").arg(ucfPath);
            return false;
        }
        ucf.write("# BASYS2 pin constraints (XC3S100E/XC3S250E-CP132)\n"
                  "NET \"clk\" LOC = \"B8\";\n"
                  "NET \"btn\" LOC = \"G12\";\n"
                  "NET \"led\" LOC = \"M5\";\n");
        ucf.close();
    }
    p.sources << vPath;
    p.constraints << ucfPath;

    m_project = p;
    if (!save(error))
        return false;
    emit projectChanged();
    return true;
}

bool ProjectManager::openProject(const QString &projectFile, QString *error)
{
    QFile f(projectFile);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QObject::tr("无法打开工程文件：%1").arg(projectFile);
        return false;
    }
    QJsonParseError pe{};
    const auto doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QObject::tr("工程文件格式错误：%1").arg(pe.errorString());
        return false;
    }
    const auto obj = doc.object();
    ProjectData p;
    p.dir = QFileInfo(projectFile).absolutePath();
    p.name = obj.value("name").toString(QFileInfo(projectFile).completeBaseName());
    p.device = obj.value("device").toString("xc3s250e-cp132-4");
    p.topModule = obj.value("topModule").toString("top");
    const QDir d(p.dir);
    for (const auto &v : obj.value("sources").toArray())
        p.sources << d.filePath(v.toString());
    for (const auto &v : obj.value("constraints").toArray())
        p.constraints << d.filePath(v.toString());
    m_project = p;
    emit projectChanged();
    return true;
}

bool ProjectManager::save(QString *error)
{
    if (!m_project.isValid()) {
        if (error) *error = QObject::tr("没有打开的工程");
        return false;
    }
    QJsonObject obj;
    obj["name"] = m_project.name;
    obj["device"] = m_project.device;
    obj["topModule"] = m_project.topModule;
    obj["formatVersion"] = 1;
    const QDir d(m_project.dir);
    QJsonArray src, con;
    for (const auto &s : m_project.sources) src.append(d.relativeFilePath(s));
    for (const auto &c : m_project.constraints) con.append(d.relativeFilePath(c));
    obj["sources"] = src;
    obj["constraints"] = con;

    QSaveFile f(m_project.projectFilePath());
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = QObject::tr("无法保存工程：%1").arg(m_project.projectFilePath());
        return false;
    }
    f.write(QJsonDocument(obj).toJson());
    if (!f.commit()) {
        if (error) *error = QObject::tr("写入工程文件失败");
        return false;
    }
    return true;
}

void ProjectManager::closeProject()
{
    m_project = ProjectData{};
    emit projectChanged();
}

QString ProjectManager::importFile(const QString &path)
{
    const QFileInfo info(path);
    const QDir d(m_project.dir);
    if (info.absolutePath() == d.absolutePath())
        return info.absoluteFilePath();
    const QString dest = d.filePath(info.fileName());
    if (!QFile::exists(dest))
        QFile::copy(path, dest);
    return dest;
}

bool ProjectManager::addSourceFile(const QString &path, QString *error)
{
    if (!hasProject()) {
        if (error) *error = QObject::tr("没有打开的工程");
        return false;
    }
    if (!path.endsWith(".v", Qt::CaseInsensitive)
        && !path.endsWith(".vhd", Qt::CaseInsensitive)
        && !path.endsWith(".vhdl", Qt::CaseInsensitive)) {
        if (error) *error = QObject::tr("仅支持 Verilog（.v）或 VHDL（.vhd/.vhdl）文件");
        return false;
    }
    const QString imported = importFile(path);
    if (!m_project.sources.contains(imported))
        m_project.sources << imported;
    save(error);
    emit projectChanged();
    return true;
}

bool ProjectManager::addConstraintFile(const QString &path, QString *error)
{
    if (!hasProject()) {
        if (error) *error = QObject::tr("没有打开的工程");
        return false;
    }
    if (!path.endsWith(".ucf", Qt::CaseInsensitive)) {
        if (error) *error = QObject::tr("约束文件必须为 .ucf 格式");
        return false;
    }
    const QString imported = importFile(path);
    if (!m_project.constraints.contains(imported))
        m_project.constraints << imported;
    save(error);
    emit projectChanged();
    return true;
}

bool ProjectManager::removeFile(const QString &path)
{
    const bool removed = m_project.sources.removeAll(path) > 0
                         || m_project.constraints.removeAll(path) > 0;
    if (removed) {
        save(nullptr);
        emit projectChanged();
    }
    return removed;
}

bool ProjectManager::setTopModule(const QString &top, QString *error)
{
    if (!hasProject()) {
        if (error) *error = QObject::tr("没有打开的工程");
        return false;
    }
    m_project.topModule = top.trimmed();
    save(error);
    emit projectChanged();
    return true;
}