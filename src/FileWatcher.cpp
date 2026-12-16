#include "FileWatcher.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

// // Constructor / destructor

FileWatcher::FileWatcher(const QString& path, QObject* parent)
    : QObject(parent)
{
    watcher = new QFileSystemWatcher(this);

    connect(watcher, &QFileSystemWatcher::directoryChanged,
        this, &FileWatcher::onDirectoryChanged);
    connect(watcher, &QFileSystemWatcher::fileChanged,
        this, &FileWatcher::onFileChanged);

    setPath(path);
}

FileWatcher::~FileWatcher()
{
}

// // Events

void FileWatcher::onDirectoryChanged(const QString& path)
{
    Q_UNUSED(path);

    QDir folder(dir);
    QStringList entries = folder.entryList(QDir::Files | QDir::NoDotAndDotDot);

    QSet<QString> currentFiles;
    for (const QString& name : entries)
        currentFiles.insert(normalize(folder.filePath(name)));

    QSet<QString> removed = knownFiles - currentFiles;
    for (const QString& file : removed)
    {
        watcher->removePath(file);

        if (!isIgnored(file))
            emit fileRemoved(file);
    }

    QSet<QString> added = currentFiles - knownFiles;
    for (const QString& file : added)
    {
        watcher->addPath(file);

        if (!isIgnored(file))
            emit fileAdded(file);
    }

    knownFiles = currentFiles;
}

void FileWatcher::onFileChanged(const QString& path)
{
    QString file = normalize(path);

    if (QFile::exists(file))
    {
        bool watched = false;
        for (const QString& entry : watcher->files())
        {
            if (normalize(entry) == file)
            {
                watched = true;
                break;
            }
        }

        if (!watched)
            watcher->addPath(file);

        if (!isIgnored(file))
            emit fileModified(file);

        return;
    }

    watcher->removePath(file);

    if (!knownFiles.remove(file))
        return;

    if (!isIgnored(file))
        emit fileRemoved(file);
}

// // Tools

void FileWatcher::setPath(const QString& path)
{
    for (const QString& file : watcher->files())
        watcher->removePath(file);
    for (const QString& watchedDir : watcher->directories())
        watcher->removePath(watchedDir);

    knownFiles.clear();
    ignored.clear();
    dir.clear();

    if (path.isEmpty())
        return;

    dir = normalize(path);

    if (!QFileInfo(dir).isDir())
        return;

    watcher->addPath(dir);
    initSync();
}

void FileWatcher::initSync()
{
    QDir folder(dir);

    for (const QString& name : folder.entryList(QDir::Files | QDir::NoDotAndDotDot))
    {
        QString file = normalize(folder.filePath(name));
        knownFiles.insert(file);
        watcher->addPath(file);
    }
}

void FileWatcher::ignore(const QString& path, int ms)
{
    if (ms <= 0)
        return;

    qint64 now = QDateTime::currentMSecsSinceEpoch();

    for (auto it = ignored.begin(); it != ignored.end();)
    {
        if (it.value() <= now)
            it = ignored.erase(it);
        else
            ++it;
    }

    ignored.insert(normalize(path), now + ms);
}

bool FileWatcher::isIgnored(const QString& path)
{
    auto it = ignored.find(normalize(path));

    if (it == ignored.end())
        return false;

    if (QDateTime::currentMSecsSinceEpoch() >= it.value())
    {
        ignored.erase(it);
        return false;
    }

    return true;
}

QString FileWatcher::normalize(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}
