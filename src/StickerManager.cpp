#include "StickerManager.h"
#include "ConfigManager.h"
#include <QApplication>
#include <QScreen>
#include <QAction>
#include <QDesktopServices>
#include <QIcon>
#include <QUrl>

StickerManager::StickerManager()
{
    shuttingDown = false;
    storage = new StickerStorage();
    cloner = nullptr;
    configWindow = nullptr;
    config = &ConfigManager::getInstance().getConfig();

    //Config tray
    QSystemTrayIcon *trayIcon = new QSystemTrayIcon(QIcon(":/assets/icon.png"), this);

    if (config->cloner.enabled)
        trayIcon->setToolTip("StickyNotes");
    else
        trayIcon->setToolTip("StickyNotes - double click to create a sticker");

    menu = new QMenu();

    QAction* openDirAction = menu->addAction("Open Stickers Directory");
    connect(openDirAction, &QAction::triggered,
        this, &StickerManager::onOpenStickersDir);

    QAction* settingsAction = menu->addAction("Settings");
    connect(settingsAction, &QAction::triggered,
        this, &StickerManager::onOpenSettings);

    QAction* quitAction = menu->addAction("Quit");
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

    connect(trayIcon, &QSystemTrayIcon::activated, this, &StickerManager::onTrayIconActivated);

    trayIcon->setContextMenu(menu);
    trayIcon->show();

    //Load stickers from storage
    for (const StickerData& data : storage->getStickers())
    {
        StickerWrapper* sticker = new StickerWrapper(data.id, &data);
        connectSticker(sticker);
        stickers.insert(data.id, sticker);
    }

    connect(storage, &StickerStorage::stickerAdded,
        this, &StickerManager::onStickerAdded);
    connect(storage, &StickerStorage::stickerModified,
        this, &StickerManager::onStickerModified);
    connect(storage, &StickerStorage::stickerRemoved,
        this, &StickerManager::onStickerRemoved);

    if (config->cloner.enabled)
        createCloner(defaultClonerPos());
}

StickerManager::~StickerManager()
{
    shuttingDown = true;
    stickers.clear();
    delete storage;
    delete menu;
}

// // Signals

void StickerManager::onTransformChanged(
        int32_t x, int32_t y,
        uint32_t w, uint32_t h,
        float rotation)
{
    StickerWrapper* sticker = qobject_cast<StickerWrapper*>(sender());

    if (!sticker)
        return;

    if (sticker == cloner)
    {
        materializeCloner(sticker);
        return;
    }

    storage->setStickerTransform(
        sticker->getId(),
        x, y,
        w, h,
        rotation);
}

void StickerManager::onTextChanged(QString text)
{
    StickerWrapper* sticker = qobject_cast<StickerWrapper*>(sender());

    if (!sticker || sticker == cloner)
        return;

    storage->setStickerText(sticker->getId(), text.toStdString());
}

void StickerManager::onNameChanged(QString name)
{
    StickerWrapper* sticker = qobject_cast<StickerWrapper*>(sender());

    if (!sticker || sticker == cloner)
        return;

    const StickerData* data = storage->getSticker(sticker->getId());

    if (!data)
    {
        sticker->rejectName("Cannot rename sticker");
        return;
    }

    StickerStorage::NameError error = storage->checkStickerName(
        sticker->getId(), name.toStdString());

    switch (error)
    {
    case StickerStorage::NAME_EMPTY:
        sticker->rejectName("Name cannot be empty");
        return;
    case StickerStorage::NAME_INVALID:
        sticker->rejectName("Name contains invalid characters");
        return;
    case StickerStorage::NAME_DUPLICATE:
        sticker->rejectName("A sticker with this name already exists");
        return;
    }

    if (!storage->setStickerName(sticker->getId(), name.toStdString()))
    {
        sticker->rejectName("Cannot rename sticker");
        return;
    }

    const StickerData* updated = storage->getSticker(sticker->getId());

    if (updated)
        sticker->setName(QString::fromStdString(updated->name));
}

void StickerManager::onColorChanged(QColor color)
{
    StickerWrapper* sticker = qobject_cast<StickerWrapper*>(sender());

    if (!sticker || sticker == cloner)
        return;

    storage->setStickerColor(sticker->getId(), color);
}

void StickerManager::onStackPosChanged(StackPos pos)
{
    StickerWrapper* sticker = qobject_cast<StickerWrapper*>(sender());

    if (!sticker || sticker == cloner)
        return;

    storage->setStickerStackPos(sticker->getId(), pos);
}

void StickerManager::onCloseRequested()
{
    StickerWrapper* sticker = qobject_cast<StickerWrapper*>(sender());

    if (!sticker || shuttingDown)
        return;

    if (sticker == cloner)
    {
        shuttingDown = true;
        qApp->quit();
        return;
    }

    stickers.remove(sticker->getId());
    storage->removeSticker(sticker->getId());
}

void StickerManager::onTrayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger)
    {
        if (!cloner)
            return;

        cloner->activateWindow();
        return;
    }

    if (reason == QSystemTrayIcon::DoubleClick && !cloner)
    {
        StickerWrapper* sticker = createStickerAt(screenCenter());
        sticker->raise();
        sticker->activateWindow();
    }
}

void StickerManager::onOpenStickersDir()
{
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(QString::fromStdString(storage->getPath())));
}

void StickerManager::onOpenSettings()
{
    if (!configWindow)
    {
        configWindow = new ConfigWindow();
        configWindow->setAttribute(Qt::WA_DeleteOnClose);
    }

    configWindow->show();
    configWindow->raise();
    configWindow->activateWindow();
}

void StickerManager::onStickerAdded(uint32_t id)
{
    const StickerData* data = storage->getSticker(id);

    if (!data || stickers.contains(id))
        return;

    StickerWrapper* sticker = new StickerWrapper(id, data);
    connectSticker(sticker);
    stickers.insert(id, sticker);
}

void StickerManager::onStickerModified(uint32_t id)
{
    StickerWrapper* sticker = stickers.value(id);
    const StickerData* data = storage->getSticker(id);

    if (!sticker || !data)
        return;

    sticker->applyData(data);
}

void StickerManager::onStickerRemoved(uint32_t id)
{
    StickerWrapper* sticker = stickers.take(id);

    if (!sticker)
        return;

    disconnect(sticker, nullptr, this, nullptr);
    sticker->close();
}

// // Sticker Management

void StickerManager::connectSticker(StickerWrapper* sticker)
{
    connect(sticker, &StickerWrapper::transformChanged,
        this, &StickerManager::onTransformChanged);

    connect(sticker, &StickerWrapper::textChanged,
        this, &StickerManager::onTextChanged);

    connect(sticker, &StickerWrapper::nameChanged,
        this, &StickerManager::onNameChanged);

    connect(sticker, &StickerWrapper::colorChanged,
        this, &StickerManager::onColorChanged);

    connect(sticker, &StickerWrapper::stackPosChanged,
        this, &StickerManager::onStackPosChanged);

    connect(sticker, &StickerWrapper::closeRequested,
        this, &StickerManager::onCloseRequested);
}

void StickerManager::createCloner(QPoint pos)
{
    cloner = new StickerWrapper(UINT32_MAX);
    connectSticker(cloner);

    #ifdef Q_OS_LINUX
    cloner->moveRaw(pos);
    #else
    cloner->move(pos);
    #endif

    cloner->raise();
}

void StickerManager::materializeCloner(StickerWrapper* sticker)
{
    persistSticker(sticker);

    cloner = nullptr;

    createCloner(defaultClonerPos());
}

void StickerManager::persistSticker(StickerWrapper* sticker)
{
    StickerData data = sticker->getData();

    uint32_t id = storage->createSticker(data);

    sticker->setId(id);

    const StickerData* stored = storage->getSticker(id);

    if (stored)
        sticker->setName(QString::fromStdString(stored->name));

    stickers.insert(id, sticker);
}

StickerWrapper* StickerManager::createStickerAt(QPoint pos)
{
    StickerWrapper* sticker = new StickerWrapper(UINT32_MAX, SP_FREE);
    connectSticker(sticker);

    sticker->move(pos - sticker->rect().center());

    persistSticker(sticker);
    return sticker;
}

QPoint StickerManager::defaultClonerPos()
{
    if (config->cloner.positionSet)
    {
        QPoint pos(config->cloner.x, config->cloner.y);

        for (QScreen* screen : QApplication::screens())
        {
            if (screen->availableGeometry().contains(pos))
                return pos;
        }
    }

    QSize screenSize = QApplication::primaryScreen()->availableSize();

    return QPoint(
        screenSize.width() - 400,
        screenSize.height() - 100);
}

QPoint StickerManager::screenCenter()
{
    return QApplication::primaryScreen()->availableGeometry().center();
}
