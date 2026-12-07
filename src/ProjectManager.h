#pragma once

#include <QString>
#include <QStringList>
#include <QObject>

struct ProjectData {
    QString name;
    QString dir;
    QString device = "xc3s250e-cp132-4";
    QString topModule;
    QStringList sources;
    QStringList constraints;

    bool isValid() const { return !dir.isEmpty(); }
    QString projectFilePath() const;
    QString buildDir() const;
    QString primaryUcf() const { return constraints.isEmpty() ? QString() : constraints.first(); }
};

class ProjectManager : public QObject
{
    Q_OBJECT
public:
    explicit ProjectManager(QObject *parent = nullptr);

    const ProjectData &project() const { return m_project; }
    bool hasProject() const { return m_project.isValid(); }

    bool createProject(const QString &dir, const QString &name, const QString &device, QString *error);
    bool openProject(const QString &projectFile, QString *error);
    bool save(QString *error);
    void closeProject();

    bool addSourceFile(const QString &path, QString *error);
    bool addConstraintFile(const QString &path, QString *error);
    bool removeFile(const QString &path);
    bool setTopModule(const QString &top, QString *error);

    static QStringList supportedDevices();

signals:
    void projectChanged();

private:
    QString importFile(const QString &path);
    ProjectData m_project;
};