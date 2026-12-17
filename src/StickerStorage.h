#pragma once

#include "FileWatcher.h"
#include "structs.h"
#include <QObject>
#include <cstdint>
#include <string>
#include <vector>

class StickerStorage : public QObject {
    Q_OBJECT
public:
    enum NameError {
        NAME_OK,
        NAME_EMPTY,
        NAME_INVALID,
        NAME_DUPLICATE
    };

    StickerStorage(std::string path = defaultPath());
    ~StickerStorage();

    static std::string defaultPath();
    void setPath(std::string path);
    const std::string& getPath() const;

    uint32_t createSticker(StickerData data);
    bool removeSticker(uint32_t id);

    void setStickerTransform(
        uint32_t id,
        int32_t x, int32_t y,
        uint32_t w, uint32_t h,
        float rotation);

    void setStickerText(uint32_t id, std::string text);
    NameError checkStickerName(uint32_t id, const std::string& name) const;
    bool setStickerName(uint32_t id, std::string name);
    void setStickerColor(uint32_t id, QColor color);
    void setStickerStackPos(uint32_t id, StackPos pos);

    const std::vector<StickerData>& getStickers() const;
    const StickerData* getSticker(uint32_t id) const;

signals:
    void stickerAdded(uint32_t id);
    void stickerModified(uint32_t id);
    void stickerRemoved(uint32_t id);

private slots:
    void onFileAdded(const QString& path);
    void onFileModified(const QString& path);
    void onFileRemoved(const QString& path);

private:
    StickerData* findSticker(uint32_t id);
    int findStickerByName(const std::string& name) const;

    void save(StickerData* sticker);

    StickerData loadFile(QString path);
    bool saveFile(QString path, StickerData* data);

    QString getFileName(StickerData* data);
    std::string generateName();
    static bool isValidName(const std::string& name);

    void loadDir(std::string path);
    void updateLastNameId(std::string name);
    void initDirs();

    uint32_t lastId;
    uint32_t lastNameId;
    std::vector<StickerData> stickers;
    std::string path;
    std::string trashPath;

    FileWatcher* watcher;
};
