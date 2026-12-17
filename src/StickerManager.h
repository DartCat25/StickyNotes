#pragma once

#include "ConfigWindow.h"
#include "StickerStorage.h"
#include "StickerWrapper.h"
#include <QHash>
#include <QObject>
#include <QPoint>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QPointer>

struct Config;

class StickerManager : public QObject {
    Q_OBJECT

public:
    StickerManager();
    ~StickerManager();

private slots:
    void onTransformChanged(
        int32_t x, int32_t y,
        uint32_t w, uint32_t h,
        float rotation);

    void onTextChanged(QString text);
    void onNameChanged(QString name);
    void onColorChanged(QColor color);
    void onStackPosChanged(StackPos pos);
    void onCloseRequested();

    void onTrayIconActivated(QSystemTrayIcon::ActivationReason reason);
    void onOpenStickersDir();
    void onOpenSettings();

    void onStickerAdded(uint32_t id);
    void onStickerModified(uint32_t id);
    void onStickerRemoved(uint32_t id);

private:
    void connectSticker(StickerWrapper* sticker);
    void createCloner(QPoint pos);
    void materializeCloner(StickerWrapper* sticker);
    void persistSticker(StickerWrapper* sticker);
    StickerWrapper* createStickerAt(QPoint pos);
    QPoint defaultClonerPos();
    QPoint screenCenter();

    StickerWrapper* cloner;
    StickerStorage* storage;
    const Config* config;
    bool shuttingDown;

    QHash<uint32_t, StickerWrapper*> stickers;

    QMenu* menu;
    QPointer<ConfigWindow> configWindow;
};
