#pragma once

#include <QObject>
#include <QFileSystemWatcher>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QTimer>

class FileWatcher : public QObject {
    Q_OBJECT
public:
    FileWatcher(QString& path);
    ~FileWatcher();

    void ignore(const QString& path, int ms = 300);

signals:
    void fileAdded(const QString &filePath);
    void fileModified(const QString &filePath);
    void fileRemoved(const QString &filePath);

private slots:
    void onDirChanged(const QString& dir);
    void onFileChanged(const QString& path);

private:
    void initSync();
    bool isIgnored(const QString& path);

    QString dir;

    QFileSystemWatcher* watcher;
    QSet<QString> knownFiles;
    QSet<QString> ignored;
};