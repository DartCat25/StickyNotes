#include "StickerStorage.h"
#include "FileSerializer.h"
#include "structs.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cctype>
#include <cstdint>
#include <qdebug.h>
#include <string>

StickerStorage::StickerStorage(std::string path)
    : QObject()
{
    watcher = nullptr;

    setPath(path);

    watcher = new FileWatcher(QString::fromStdString(this->path), this);

    connect(watcher, &FileWatcher::fileAdded,
        this, &StickerStorage::onFileAdded);
    connect(watcher, &FileWatcher::fileModified,
        this, &StickerStorage::onFileModified);
    connect(watcher, &FileWatcher::fileRemoved,
        this, &StickerStorage::onFileRemoved);
}

StickerStorage::~StickerStorage()
{
}

std::string StickerStorage::defaultPath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty())
        return "stickers";

    return (base + "/StickyNotes/stickers").toStdString();
}

const std::string& StickerStorage::getPath() const
{
    return path;
}

void StickerStorage::setPath(std::string path)
{
    if (path.empty())
        path = defaultPath();

    this->path = path;
    trashPath = path + "/trash";
    lastId = 0;
    lastNameId = 0;
    stickers.clear();

    initDirs();
    loadDir(path);

    if (watcher)
        watcher->setPath(QString::fromStdString(path));
}

uint32_t StickerStorage::createSticker(StickerData data)
{
    data.id = lastId++;
    data.name = generateName();

    saveFile(getFileName(&data), &data);
    stickers.push_back(data);

    return data.id;
}

bool StickerStorage::removeSticker(uint32_t id)
{
    StickerData* data = findSticker(id);

    if (!data)
        return false;

    QString oldPath = getFileName(data);
    QString trashFile = QString::fromStdString(trashPath + "/" + data->name + ".stk");

    if (watcher)
        watcher->ignore(oldPath);

    if (QFile::exists(trashFile))
    {
        if (!QFile::remove(trashFile))
        {
            qDebug() << "Cannot remove old sticker from trash" << trashPath;
            return false;            
        }
    }

    if (!QFile::rename(oldPath, trashFile))
    {
        qDebug() << "Cannot move sticker to trash" << oldPath;
        return false;
    }

    for (size_t i = 0; i < stickers.size(); ++i)
    {
        if (stickers[i].id != id)
            continue;

        stickers.erase(stickers.begin() + i);
        break;
    }

    return true;
}

void StickerStorage::setStickerTransform(
        uint32_t id,
        int32_t x, int32_t y,
        uint32_t w, uint32_t h,
        float rotation)
{
    StickerData* data = findSticker(id);

    if (!data)
        return;

    data->x = x; data->y = y;
    data->w = w; data->h = h;
    data->rotation = rotation;

    save(data);
}

void StickerStorage::setStickerText(uint32_t id, std::string text)
{
    StickerData* data = findSticker(id);

    if (!data)
        return;

    data->text = text;

    save(data);
}

StickerStorage::NameError StickerStorage::checkStickerName(
    uint32_t id,
    const std::string& name) const
{
    QString value = QString::fromStdString(name);

    if (value.trimmed().isEmpty())
        return NAME_EMPTY;

    if (!isValidName(name))
        return NAME_INVALID;

    for (const StickerData& sticker : stickers)
    {
        if (sticker.id == id)
            continue;

        if (QString::compare(
                QString::fromStdString(sticker.name),
                value,
                Qt::CaseInsensitive) == 0)
            return NAME_DUPLICATE;
    }

    return NAME_OK;
}

bool StickerStorage::setStickerName(uint32_t id, std::string name)
{
    StickerData* data = findSticker(id);

    if (!data)
        return false;

    if (name == data->name)
        return true;

    if (checkStickerName(id, name) != NAME_OK)
        return false;

    QString oldPath = getFileName(data);
    QString newPath = QString::fromStdString(path + "/" + name + ".stk");

    if (watcher)
    {
        watcher->ignore(oldPath);
        watcher->ignore(newPath);
    }

    if (!QFile::rename(oldPath, newPath))
    {
        qDebug() << "Cannot rename sticker" << oldPath << newPath;
        return false;
    }

    data->name = name;
    updateLastNameId(name);
    save(data);

    return true;
}

void StickerStorage::setStickerColor(uint32_t id, QColor color)
{
    StickerData* data = findSticker(id);

    if (!data)
        return;

    data->color = color;

    save(data);
}

void StickerStorage::setStickerStackPos(uint32_t id, StackPos pos)
{
    StickerData* data = findSticker(id);

    if (!data)
        return;

    data->stackPos = pos;

    save(data);
}

const std::vector<StickerData>& StickerStorage::getStickers() const
{
    return stickers;
}

const StickerData* StickerStorage::getSticker(uint32_t id) const
{
    if (stickers.empty())
        return nullptr;

    size_t min = 0;
    size_t max = stickers.size();

    while (min < max)
    {
        size_t element = (min + max) / 2;

        if (stickers[element].id == id)
            return &stickers[element];

        if (stickers[element].id < id)
            min = element + 1;
        else
            max = element;
    }

    return nullptr;
}

int StickerStorage::findStickerByName(const std::string& name) const
{
    for (size_t i = 0; i < stickers.size(); ++i)
    {
        if (stickers[i].name == name)
            return (int)i;
    }

    return -1;
}

// // File events

void StickerStorage::onFileAdded(const QString& path)
{
    QFileInfo info(path);

    if (info.suffix() != "stk")
        return;

    std::string name = info.completeBaseName().toStdString();

    if (findStickerByName(name) >= 0)
    {
        onFileModified(path);
        return;
    }

    StickerData data = loadFile(path);

    if (data.id == -1U)
    {
        qDebug() << data.name.c_str();
        return;
    }

    data.id = lastId++;
    data.name = name;

    updateLastNameId(data.name);
    stickers.push_back(data);

    emit stickerAdded(data.id);
}

void StickerStorage::onFileModified(const QString& path)
{
    QFileInfo info(path);

    if (info.suffix() != "stk")
        return;

    std::string name = info.completeBaseName().toStdString();
    int index = findStickerByName(name);

    if (index < 0)
    {
        onFileAdded(path);
        return;
    }

    StickerData data = loadFile(path);

    if (data.id == -1U)
    {
        qDebug() << data.name.c_str();
        return;
    }

    StickerData& sticker = stickers[(size_t)index];
    uint32_t id = sticker.id;

    data.id = id;
    data.name = sticker.name;
    sticker = data;

    emit stickerModified(id);
}

void StickerStorage::onFileRemoved(const QString& path)
{
    QFileInfo info(path);

    if (info.suffix() != "stk")
        return;

    int index = findStickerByName(info.completeBaseName().toStdString());

    if (index < 0)
        return;

    uint32_t id = stickers[(size_t)index].id;
    stickers.erase(stickers.begin() + index);

    emit stickerRemoved(id);
}

StickerData* StickerStorage::findSticker(uint32_t id)
{
    return const_cast<StickerData*>(
        static_cast<const StickerStorage*>(this)->getSticker(id));
}

void StickerStorage::save(StickerData* sticker)
{
    saveFile(getFileName(sticker), sticker);
}

StickerData StickerStorage::loadFile(QString path)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
    {
        StickerData data = {};
        data.id = -1U;
        data.name = "No file exists: " + path.toStdString();
        return data;
    }

    std::string text = file.readAll().toStdString();
    file.close();

    // Normalize Windows line endings
    size_t position = 0;

    while ((position = text.find("\r\n", position)) != std::string::npos)
        text.erase(position, 1);

    return FileSerializer::deserialize(text);
}

bool StickerStorage::saveFile(QString path, StickerData* data)
{
    if (watcher)
        watcher->ignore(path);

    QFile file(path);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    std::string content = FileSerializer::serialize(data);

    if (file.write(content.data(), (qint64)content.size()) != (qint64)content.size())
        return false;

    file.close();

    return true;
}

QString StickerStorage::getFileName(StickerData* data)
{
    return QString::fromStdString(path + "/" + data->name + ".stk");
}

std::string StickerStorage::generateName()
{
    return "sticker" + std::to_string(lastNameId++);
}

bool StickerStorage::isValidName(const std::string& name)
{
    QString value = QString::fromStdString(name);

    if (value.isEmpty() || value != value.trimmed())
        return false;

    if (value == "." || value == ".." || value.endsWith('.'))
        return false;

    for (const QChar symbol : value)
    {
        if (symbol.unicode() < 32 || QString("<>:\"/\\|?*").contains(symbol))
            return false;
    }

    return true;
}

void StickerStorage::loadDir(std::string path)
{
    QDir folder(QString::fromStdString(path));

    if (!folder.exists())
    {
        qDebug() << "Cannot open sticker directory" << QString::fromStdString(path);
        return;
    }

    const QFileInfoList entries = folder.entryInfoList(
        QDir::Files | QDir::NoDotAndDotDot);

    for (const QFileInfo& entry : entries)
    {
        if (entry.suffix() != "stk")
            continue;

        StickerData data = loadFile(entry.absoluteFilePath());

        if (data.id == -1U)
        {
            qDebug() << data.name.c_str();
            continue;
        }

        data.id = lastId++;
        data.name = entry.completeBaseName().toStdString();

        updateLastNameId(data.name);
        stickers.push_back(data);
    }
}

void StickerStorage::updateLastNameId(std::string name)
{
    std::string prefix = "sticker";

    if (name.size() <= prefix.size())
        return;

    if (name.compare(0, prefix.size(), prefix) != 0)
        return;

    std::string number = name.substr(prefix.size());

    for (char symbol : number)
    {
        if (!isdigit(symbol))
            return;
    }

    uint32_t value = std::stoul(number);

    if (value >= lastNameId)
        lastNameId = value + 1;
}

void StickerStorage::initDirs()
{
    QString dir = QString::fromStdString(trashPath);

    if (!QDir().mkpath(dir))
        qDebug() << "Cannot create sticker directory" << dir;
}
