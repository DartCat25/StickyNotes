#pragma once

#include <QHash>
#include <QObject>
#include <QFileSystemWatcher>
#include <QSet>
#include <QString>

class FileWatcher : public QObject {
    Q_OBJECT
public:
    explicit FileWatcher(const QString& path, QObject* parent = nullptr);
    ~FileWatcher();

    void setPath(const QString& path);
    void ignore(const QString& path, int ms = 300);

signals:
    void fileAdded(const QString& filePath);
    void fileModified(const QString& filePath);
    void fileRemoved(const QString& filePath);

private slots:
    void onDirectoryChanged(const QString& path);
    void onFileChanged(const QString& path);

private:
    void initSync();
    bool isIgnored(const QString& path);
    static QString normalize(const QString& path);

    QString dir;
    QFileSystemWatcher* watcher;
    QSet<QString> knownFiles;
    QHash<QString, qint64> ignored;
};
