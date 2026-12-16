// // Constructor / destructor

FileWatcher::FileWatcher(QString& path)
{
    dir = path;
    watcher = new QFileSystemWatcher();
    watcher->addPath(path);

    knownFiles = QSet();
    ignored = QSet();
}

FileWatcher::~FileWatcher()
{
    delete watcher;
}

// // Events

void FileWatcher::onDirChanged(const QString& dir)
{
    QDir dir(m_folderPath);
    QStringList currentEntries = dir.entryList(QDir::Files | QDir::NoDotAndDotDot);
    
    QSet<QString> currentFiles;
    for (const QString &name : currentEntries) {
        currentFiles.insert(dir.filePath(name));
    }

    //Added files
    QSet<QString> added = currentFiles - m_knownFiles;
    for (const QString &path : added) {
        m_watcher.addPath(path);
        if (!isIgnored(path)) {
            emit fileAdded(path);
        }
    }

    //Removed files
    QSet<QString> removed = m_knownFiles - currentFiles;
    for (const QString &path : removed) {
        m_watcher.removePath(path);
        if (!isIgnored(path)) {
            emit fileRemoved(path);
        }
    }

    m_knownFiles = currentFiles;
}

void FileWatcher::onFileChanged(const QString& path)
{
    if (QFile::exists(path) && !watcher.files().contains(path)) {
        watcher.addPath(path);
    }

    if (isIgnored(path)) {
        return;
    }

    if (QFile::exists(path)) {
        emit fileModified(path);
    }
}

// // Tools

void FileWatcher::initSync()
{
    QDir dir(folderPath);
    
    for (const QString &name : dir.entryList(QDir::Files | QDir::NoDotAndDotDot))
    {
        QString fullPath = dir.filePath(name);
        knownFiles.insert(fullPath);
        watcher.addPath(fullPath);
    }
}

void FileWatcher::ignore(const QString& path)
{
    ignored.insert(path);
    
    QTimer::singleShot(ms, this, [this, path]()
    {
        ignored.remove(path);
    });
}

bool FileWatcher::isIgnored(const QString& path)
{
    return ignored.contains(path);
}