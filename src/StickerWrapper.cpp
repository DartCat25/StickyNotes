#include "StickerWrapper.h"
#include "ConfigManager.h"
#include <qbitmap.h>
#include <qcoreevent.h>
#include <qdebug.h>
#include <qevent.h>
#include <qgraphicsview.h>
#include <qguiapplication_platform.h>
#include <qlogging.h>
#include <qmainwindow.h>
#include <qnamespace.h>
#include <QGraphicsProxyWidget>
#include <qpainter.h>
#include <qpoint.h>
#include <qpolygon.h>
#include <QScreen>
#include <QWindow>
#include <qtransform.h>
#include <qwidget.h>
#include <cmath>
#include <algorithm>

#ifdef Q_OS_LINUX
#include <QGuiApplication>
#include <xcb/xproto.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <xcb/xcb.h>
#include <X11/extensions/shape.h>
#endif

#define LEGACY_FRAME_SIZE 412
#define LEGACY_STICKER_SIZE 300
#define LEGACY_OFFSET ((LEGACY_FRAME_SIZE - LEGACY_STICKER_SIZE) / 2)

#define FRAME_PADDING 2

#define MIN_STICKER_WIDTH 100
#define MIN_STICKER_HEIGHT 80

constexpr double RAD2DEG = 180.0 / 3.141592653589;

// // Constructor / Destructor

StickerWrapper::StickerWrapper(uint32_t id, StackPos pos, QWidget* parent)
: QGraphicsView(parent)
{
    dragging = false;
    resizing = false;
    resizeSides = 0;
    angle = 0;
    stackPos = SP_FREE;
    applyingData = false;
    this->id = id;
    config = &ConfigManager::getInstance().getConfig();
    
    setAttribute(Qt::WA_DeleteOnClose); //Enforce deletion
    setAttribute(Qt::WA_TranslucentBackground);
    #ifdef Q_OS_LINUX
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    #else
    setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
    #endif
    setMouseTracking(true);
    setStyleSheet("background: transparent; border: none;");

    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    scene = new QGraphicsScene(this); 
    
    setRenderHint(QPainter::Antialiasing);
    setRenderHint(QPainter::SmoothPixmapTransform);
    
    setScene(scene);
    
    sticker = new Sticker(this);
    sticker->setMinimumSize(MIN_STICKER_WIDTH, MIN_STICKER_HEIGHT);
    proxy = scene->addWidget(sticker);
    sticker->move(0, 0);

    sticker->installEventFilter(this);

    QSize frame = frameSize(sticker->width(), sticker->height(), angle);
    applyFrame(frame, QPointF(frame.width() / 2.0, frame.height() / 2.0));
    setStackPos(pos, false);
    initWindow();
}

StickerWrapper::StickerWrapper(uint32_t id, const StickerData* data, QWidget* parent)
: StickerWrapper(id, data ? data->stackPos : SP_FREE, parent)
{
    if (data)
        applyData(data);
}

StickerWrapper::~StickerWrapper()
{
}

void StickerWrapper::applyData(const StickerData* data)
{
    if (!data)
        return;

    applyingData = true;

    setStackPos(data->stackPos);
    setSize(data->w, data->h);
    setAngle(data->rotation);
    setBackgroundColor(data->color);
    setText(QString::fromStdString(data->text));

    QPointF dataCenter(
        data->x + LEGACY_OFFSET + sticker->width() / 2.0,
        data->y + LEGACY_OFFSET + sticker->height() / 2.0);

    QSize frame = frameSize(sticker->width(), sticker->height(), angle);
    applyFrame(frame, dataCenter);

    #ifdef Q_OS_LINUX
    updateMask();
    #endif

    applyingData = false;
}

StickerData StickerWrapper::getData()
{
    StickerData data = {};
    QPointF center = stickerCenter();

    data.id = id;
    data.x = qRound(center.x() - LEGACY_OFFSET - sticker->width() / 2.0);
    data.y = qRound(center.y() - LEGACY_OFFSET - sticker->height() / 2.0);
    data.w = sticker->width();
    data.h = sticker->height();
    data.rotation = angle;
    data.color = getBackgroundColor();
    data.text = getText().toStdString();
    data.stackPos = stackPos;

    return data;
}

void StickerWrapper::initWindow()
{
    show();
    #ifdef Q_OS_LINUX
    updateMask();
    #endif
    #ifdef Q_OS_LINUX
    setupNative();
    #endif
}

void StickerWrapper::recreateWindow()
{
    hide();
    destroy(true, true);
    createWinId();
    initWindow();
}

// // External Events

void StickerWrapper::closeWindow()
{
    emit closeRequested();
    close();
}

// void StickerWrapper::closeEvent(QCloseEvent* event)
// {
//     QGraphicsView::closeEvent(event);
// }

void StickerWrapper::startDragging(QPointF start)
{
    lastMousePos = start;

    QPointF startCenter = stickerCenter();
    QTransform rotInvert = QTransform();
    rotInvert.rotate(-angle);

    dragOffset = rotInvert.map(start - startCenter);
    dragFrame = size();

    dragging = true;
}

void StickerWrapper::endDragging()
{
    if (!dragging)
        return;

    dragging = false;

    QSize oldSize = size();
    QPoint oldPos = pos();
    QSize frame = frameSize(sticker->width(), sticker->height(), angle);
    applyFrame(frame, stickerCenter());

    // Changing the top-level geometry can expose the previous backing store
    // for a frame. Commit the final content synchronously so the release does
    // not flash a stale rotation or offset.
    if (size() != oldSize || pos() != oldPos)
        viewport()->repaint();

    #ifdef Q_OS_LINUX
    updateMask();
    #endif

    notifyTransformChanged();
}

void StickerWrapper::startResizing(uint32_t sides, QPointF pos)
{
    resizing = true;
    resizeSides = sides;
    resizeStartSize = QSize(sticker->width(), sticker->height());
    resizeStartMouse = pos;

    int sx = (sides & LEFT) ? -1 : (sides & RIGHT) ? 1 : 0;
    int sy = (sides & TOP) ? -1 : (sides & BOTTOM) ? 1 : 0;

    QPointF anchor;

    if (sx && sy)
    {
        anchor = QPointF(
            -sx * resizeStartSize.width() / 2.0,
            -sy * resizeStartSize.height() / 2.0);
    }
    else if (sx)
    {
        anchor = QPointF(-sx * resizeStartSize.width() / 2.0, 0);
    }
    else
    {
        anchor = QPointF(0, -sy * resizeStartSize.height() / 2.0);
    }

    QTransform rotation;
    rotation.rotate(angle);

    resizeAnchor = stickerCenter() + rotation.map(anchor);
}

void StickerWrapper::resizeTo(QPointF pos)
{
    if (!resizing)
        return;

    int sx = (resizeSides & LEFT) ? -1 : (resizeSides & RIGHT) ? 1 : 0;
    int sy = (resizeSides & TOP) ? -1 : (resizeSides & BOTTOM) ? 1 : 0;

    QTransform rotInvert;
    rotInvert.rotate(-angle);

    QPointF delta = rotInvert.map(pos - resizeStartMouse);

    int w = resizeStartSize.width() + sx * qRound(delta.x());
    int h = resizeStartSize.height() + sy * qRound(delta.y());

    w = std::max(w, MIN_STICKER_WIDTH);
    h = std::max(h, MIN_STICKER_HEIGHT);

    sticker->resize(w, h);

    QPointF center(
        sx ? sx * sticker->width() / 2.0 : 0,
        sy ? sy * sticker->height() / 2.0 : 0);

    QTransform rotation;
    rotation.rotate(angle);

    QSize frame = frameSize(sticker->width(), sticker->height(), angle);
    applyFrame(frame, resizeAnchor + rotation.map(center));
}

void StickerWrapper::endResizing()
{
    if (!resizing)
        return;

    resizing = false;

    QSize oldSize = size();
    QPoint oldPos = pos();
    QSize frame = frameSize(sticker->width(), sticker->height(), angle);
    applyFrame(frame, stickerCenter());

    if (size() != oldSize || pos() != oldPos)
        viewport()->repaint();

    #ifdef Q_OS_LINUX
    updateMask();
    #endif

    notifyTransformChanged();
}

// // Getters and setters

void StickerWrapper::setStackPos(StackPos pos, bool reInit)
{
    if (pos == stackPos)
        return;

    switch (pos)
    {
    case SP_TOP:
        setWindowFlag(Qt::WindowStaysOnTopHint, true);
        setWindowFlag(Qt::WindowStaysOnBottomHint, false);
        break;
    case SP_FREE:
        setWindowFlag(Qt::WindowStaysOnTopHint, false);
        setWindowFlag(Qt::WindowStaysOnBottomHint, false);
        break;
    case SP_BOTTOM:
        setWindowFlag(Qt::WindowStaysOnTopHint, false);
        setWindowFlag(Qt::WindowStaysOnBottomHint, true);
        break;
    }
    stackPos = pos;

    if (reInit)
        recreateWindow();

    if (!applyingData)
        emit stackPosChanged(pos);
}
StackPos StickerWrapper::getStackPos() {return stackPos;}

void StickerWrapper::setAngle(float angle)
{
    this->angle = angle;

    if (applyingData)
        return;

    updateFrame();

    #ifdef Q_OS_LINUX
    updateMask();
    #endif
}
float StickerWrapper::getAngle() { return angle; }

void StickerWrapper::setSize(uint32_t w, uint32_t h)
{
    w = std::max(w, (uint32_t)MIN_STICKER_WIDTH);
    h = std::max(h, (uint32_t)MIN_STICKER_HEIGHT);

    sticker->resize(w, h);

    if (applyingData)
        return;

    updateFrame();

    #ifdef Q_OS_LINUX
    updateMask();
    #endif
}

//Proxy functions
void StickerWrapper::setBackgroundColor(QColor color)
{
    sticker->setBackgroundColor(color);

    if (!applyingData)
        emit colorChanged(color);
}
QColor StickerWrapper::getBackgroundColor() {return sticker->getBackgroundColor();}

void StickerWrapper::setText(QString text) {return sticker->setText(text);}
QString StickerWrapper::getText() {return sticker->getText();}

// // Inner funcs

QSize StickerWrapper::frameSize(uint32_t w, uint32_t h, float angle) const
{
    QTransform transform;
    transform.rotate(angle);

    QRectF box = transform.mapRect(QRectF(0, 0, w, h));

    int width = qCeil(box.width()) + FRAME_PADDING;
    int height = qCeil(box.height()) + FRAME_PADDING;

    // Same parity keeps the sticker center on a whole or half pixel
    // matching the view, so integer window positions stay exact.
    if ((width & 1) != (int)(w & 1))
        ++width;
    if ((height & 1) != (int)(h & 1))
        ++height;

    return QSize(width, height);
}

void StickerWrapper::updateFrame()
{
    QSize frame = frameSize(sticker->width(), sticker->height(), angle);
    applyFrame(frame, stickerCenter());
}

void StickerWrapper::applyFrame(QSize frame, QPointF newCenter)
{
    QPoint targetPos(
        qRound(newCenter.x() - frame.width() / 2.0),
        qRound(newCenter.y() - frame.height() / 2.0));

    QRectF sceneBounds(0, 0, frame.width(), frame.height());

    if (scene->sceneRect() != sceneBounds)
        scene->setSceneRect(sceneBounds);

    double w = sticker->width();
    double h = sticker->height();

    QPointF origin(w / 2.0, h / 2.0);

    if (proxy->transformOriginPoint() != origin)
        proxy->setTransformOriginPoint(origin);

    if (proxy->rotation() != angle)
        proxy->setRotation(angle);

    QPointF proxyPos;

    if (dragging || resizing)
    {
        // While interacting keep the exact continuous center so the opposite
        // anchor does not wobble with whole-pixel window rounding.
        proxyPos = QPointF(
            newCenter.x() - targetPos.x() - w / 2.0,
            newCenter.y() - targetPos.y() - h / 2.0);
    }
    else
    {
        // At rest keep the sticker centered in the frame for crisp rendering.
        proxyPos = QPointF(
            (frame.width() - w) / 2.0,
            (frame.height() - h) / 2.0);
    }

    if (proxy->pos() != proxyPos)
        proxy->setPos(proxyPos);

    bool sizeChanged = (size() != frame);
    bool posChanged = (pos() != targetPos);

    if (!sizeChanged && !posChanged)
        return;

    #ifdef Q_OS_LINUX
    if (sizeChanged)
        resize(frame);

    if (posChanged)
        moveRaw(targetPos);
    #else
    setGeometry(QRect(targetPos, frame));
    #endif
}

QPointF StickerWrapper::stickerCenter() const
{
    return QPointF(
        pos().x() + proxy->pos().x() + sticker->width() / 2.0,
        pos().y() + proxy->pos().y() + sticker->height() / 2.0);
}

#ifdef Q_OS_LINUX
void StickerWrapper::updateMask()
{
    QPolygonF scenePath = proxy->mapToScene(sticker->rect());   

    QNativeInterface::QX11Application *x11App = qApp->nativeInterface<QNativeInterface::QX11Application>();
    Display *display = x11App->display();
    Window window = winId();

    QVector<XPoint> points;
    points.reserve(scenePath.size());

    for (const QPointF &pt : scenePath)
    {
        points.append({(short)pt.x(), (short)pt.y()});
    }
    
    Region region = XPolygonRegion(points.data(), points.size(), EvenOddRule);

    XShapeCombineRegion(display, window, ShapeInput, 0, 0, region, ShapeSet);
    XDestroyRegion(region);
}
#endif

void StickerWrapper::notifyTransformChanged()
{
    StickerData data = getData();

    emit transformChanged(
        data.x, data.y,
        data.w, data.h,
        data.rotation);
}

void StickerWrapper::notifyTextChanged()
{
    emit textChanged(getText());
}

#ifdef Q_OS_LINUX
//Raw move to bypass screen limits
void StickerWrapper::moveRaw(QPoint point)
{
    auto *x11App =
        qApp->nativeInterface<QNativeInterface::QX11Application>();

    if (!x11App)
        return;

    // Qt coordinates are device-independent, while the raw X11 request below
    // expects native (physical) pixels. Convert at the boundary, otherwise
    // dragging and restoring positions break on HiDPI/XWayland setups.
    QWindow *win = windowHandle();
    QScreen *screen = QGuiApplication::screenAt(point);

    const qreal dpr = screen
        ? screen->devicePixelRatio()
        : (win ? win->devicePixelRatio() : 1.0);

    const QPoint nativePoint(
        qRound(point.x() * dpr),
        qRound(point.y() * dpr));

    Display *display = x11App->display();
    Window window = winId();

    Atom atom = XInternAtom(
        display,
        "_NET_MOVERESIZE_WINDOW",
        False
    );

    if (atom == None)
        return;

    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = window;
    event.xclient.message_type = atom;
    event.xclient.format = 32;

    // StaticGravity + X + Y + source=application
    event.xclient.data.l[0] =
        StaticGravity |
        (1L << 8) |
        (1L << 9) |
        (1L << 12);

    event.xclient.data.l[1] = nativePoint.x();
    event.xclient.data.l[2] = nativePoint.y();

    XSendEvent(
        display,
        DefaultRootWindow(display),
        False,
        SubstructureRedirectMask | SubstructureNotifyMask,
        &event
    );

    XFlush(display);
}

//Native X11 way to remove sticker from taskbar
void StickerWrapper::setupNative()
{
    QNativeInterface::QX11Application *x11App = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (x11App) {
        Display *display = x11App->display();
        Window wId = this->winId();

        Atom wmState = XInternAtom(display, "_NET_WM_STATE", False);
        Atom skipTaskbar = XInternAtom(display, "_NET_WM_STATE_SKIP_TASKBAR", False);

        if (wmState != None && skipTaskbar != None) {
            XEvent xev;
            memset(&xev, 0, sizeof(xev));
            xev.type = ClientMessage;
            xev.xclient.window = wId;
            xev.xclient.message_type = wmState;
            xev.xclient.format = 32;
            xev.xclient.data.l[0] = 1; // 1 = _NET_WM_STATE_ADD (add flag)
            xev.xclient.data.l[1] = skipTaskbar;
            xev.xclient.data.l[2] = 0;
            xev.xclient.data.l[3] = 1;

            XSendEvent(display, DefaultRootWindow(display), False,
                    SubstructureRedirectMask | SubstructureNotifyMask, &xev);
            XFlush(display);
        }
    }
}
#endif

// // Slot Events

void StickerWrapper::mouseMoveEvent(QMouseEvent *event)
{
    // qDebug() << window()->geometry() << window()->frameGeometry();
    if (dragging && !(event->buttons() & Qt::LeftButton))
    {
        endDragging();
        QGraphicsView::mouseMoveEvent(event);
        return;
    }

    if ((event->buttons() & Qt::LeftButton) && dragging)
    {
        QPointF current = event->globalPosition();
        QPointF vec = current - lastMousePos;
        QPointF newCenter;

        if (config->sticker.rotationEnabled)
        {
            double newAngle = angle;
            const PhysicsConfig& physics = config->physics;
            double maxAngle = physics.maxAngle;

            if (config->sticker.anchorAtGrab)
            {
                double centerAngle = std::atan2(-dragOffset.x(), -dragOffset.y()) * RAD2DEG;

                newAngle = std::min(std::max((angle - centerAngle) * physics.fade + centerAngle + vec.x() * physics.force, -maxAngle), maxAngle);
            }
            else
                newAngle = std::min(std::max(angle * physics.fade + vec.x() * physics.force, -maxAngle), maxAngle);

            QTransform rotation;
            rotation.rotate(newAngle);

            newCenter = current - rotation.map(dragOffset);
            angle = (float)newAngle;
        }
        else
        {
            QTransform rotation;
            rotation.rotate(angle);

            newCenter = current - rotation.map(dragOffset);
        }

        QSize needed = frameSize(sticker->width(), sticker->height(), angle);
        dragFrame.setWidth(std::max(dragFrame.width(), needed.width()));
        dragFrame.setHeight(std::max(dragFrame.height(), needed.height()));

        applyFrame(dragFrame, newCenter);

        lastMousePos = current;
        event->accept();
        return;
    }

    QGraphicsView::mouseMoveEvent(event);
}

void StickerWrapper::mouseReleaseEvent(QMouseEvent *event)
{
    if (dragging && event->button() == Qt::LeftButton)
        endDragging();

    QGraphicsView::mouseReleaseEvent(event);
}