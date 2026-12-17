#include "StickerWrapper.h"
#include "ConfigManager.h"
#include <qbitmap.h>
#include <qapplication.h>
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

#ifdef Q_OS_LINUX
#include <QGuiApplication>
#include <xcb/xproto.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <xcb/xcb.h>
#include <X11/extensions/shape.h>
#endif

#define WIDTH 412
#define HEIGHT 412

constexpr double RAD2DEG = 180.0 / 3.141592653589;

// // Constructor / Destructor

StickerWrapper::StickerWrapper(uint32_t id, StackPos pos, QWidget* parent)
: QGraphicsView(parent)
{
    dragging = false;
    dragged = false;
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
    resize(WIDTH, HEIGHT);
    setStyleSheet("background: transparent; border: none;");

    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    scene = new QGraphicsScene(this); 
    scene->setSceneRect(0, 0, WIDTH, HEIGHT);
    
    setRenderHint(QPainter::Antialiasing);
    setRenderHint(QPainter::SmoothPixmapTransform);
    
    setScene(scene);
    
    sticker = new Sticker(this);
    proxy = scene->addWidget(sticker);
    sticker->move(0, 0);

    sticker->installEventFilter(this);

    proxy->setTransformOriginPoint(sticker->rect().center());
    proxy->setRotation(angle);

    proxy->setPos(WIDTH/2 - sticker->width()/2, HEIGHT/2 - sticker->height()/2);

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
    setName(QString::fromStdString(data->name));

    #ifdef Q_OS_LINUX
    moveRaw(QPoint(data->x, data->y));
    #else
    move(data->x, data->y);
    #endif

    applyingData = false;
}

StickerData StickerWrapper::getData()
{
    StickerData data = {};

    data.id = id;
    data.x = pos().x();
    data.y = pos().y();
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
    dragOrigin = start;
    dragged = false;
    QTransform rotInvert = QTransform();
    rotInvert.rotate(-angle);

    QPointF center = QPointF(WIDTH/2.0, HEIGHT/2.0);

    pivot = rotInvert.map(start - pos() - center) + center;

    dragging = true;
}

void StickerWrapper::endDragging()
{
    if (!dragging)
        return;

    #ifdef Q_OS_LINUX
    updateMask();
    #endif

    dragging = false;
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

void StickerWrapper::setAngle(float angle) { rotate(angle); }
float StickerWrapper::getAngle() { return angle; }

void StickerWrapper::setSize(uint32_t w, uint32_t h)
{
    sticker->resize(w, h);
    proxy->setTransformOriginPoint(sticker->rect().center());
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

void StickerWrapper::setName(QString name) {sticker->setName(name);}
QString StickerWrapper::getName() {return sticker->getName();}
void StickerWrapper::rejectName(QString reason) {sticker->rejectName(reason);}

// // Inner funcs

void StickerWrapper::rotate(float angle)
{
    proxy->setRotation(angle);
    this->angle = angle;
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
    emit transformChanged(
        pos().x(), pos().y(),
        sticker->width(), sticker->height(),
        angle);
}

void StickerWrapper::notifyTextChanged()
{
    emit textChanged(getText());
}

void StickerWrapper::notifyNameChanged(QString name)
{
    emit nameChanged(name);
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
        QPointF curPos;
        QPointF vec = current - lastMousePos;

        if (!dragged &&
            (current - dragOrigin).manhattanLength() >= QApplication::startDragDistance())
            dragged = true;

        QPointF center = proxy->mapToScene(proxy->rect().center());
        
        
        if (config->sticker.rotationEnabled)
        {
            double newAngle = angle;
            QTransform rotateTransf = QTransform();
            const PhysicsConfig& physics = config->physics;
            double maxAngle = physics.maxAngle;

            if (config->sticker.anchorAtGrab)
            {
                double centerAngle = std::atan2(center.x() - pivot.x(), center.y() - pivot.y()) * RAD2DEG;
        
                newAngle = std::min(std::max((angle - centerAngle) * physics.fade + centerAngle + vec.x() * physics.force, -maxAngle), maxAngle);
            }
            else
                newAngle = std::min(std::max(angle * physics.fade + vec.x() * physics.force, -maxAngle), maxAngle);
            
            rotateTransf.rotate(newAngle);
            curPos = current - rotateTransf.map(pivot - center) - center;

            rotate(newAngle);
        }
        else
        {
            curPos = pos() + vec;
        }
        
        
        #ifdef  Q_OS_LINUX
        moveRaw(curPos.toPoint());
        #else
        move(curPos.toPoint());
        #endif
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