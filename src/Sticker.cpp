#include "Sticker.h"
#include "ConfigManager.h"
#include "StickerWrapper.h"
#include <qaction.h>
#include <qapplication.h>
#include <qboxlayout.h>
#include <qcoreevent.h>
#include <qdebug.h>
#include <qevent.h>
#include <qframe.h>
#include <qlogging.h>
#include <qmenu.h>
#include <qnamespace.h>
#include <qpushbutton.h>
#include <QVBoxLayout>
#include <qsizepolicy.h>
#include <qtextedit.h>
#include <qwidget.h>
#include <QMenu>
#include <QColorDialog>
#include <QTimer>
#include <cmath>
#include <string>

#define WIDTH 300
#define HEIGHT 300

#define HEADER_HEIGHT 40
#define CLOSE_BTN_SIZE 20

#define TEXT_MARGIN 10

#define RESIZE_MARGIN 8

constexpr double RAD2DEG = 180.0 / 3.141592653589;

// // Constructor / destructor

Sticker::Sticker(StickerWrapper* parent) : QFrame()
{
    wrapper = parent;
    header = nullptr;
    textEdit = nullptr;
    scalingSide = 0;
    
    setObjectName("Sticker");
    setBaseSize(WIDTH, HEIGHT);
    resize(WIDTH, HEIGHT);
    setMouseTracking(true);

    QVBoxLayout* vbox = new QVBoxLayout(this);
    vbox->setContentsMargins(0, 0, 0, 0);
    vbox->setSpacing(0);

    // // Header
    
    header = new QFrame();
    header->setFixedHeight(HEADER_HEIGHT);
    header->setSizePolicy(QSizePolicy(
        QSizePolicy::Expanding,
        QSizePolicy::Fixed));
    header->setMouseTracking(true);
    header->installEventFilter(this);

    vbox->addWidget(header, 0);
    
    QHBoxLayout* hbox = new QHBoxLayout(header);

    QWidget* spacer = new QWidget();

    hbox->addWidget(spacer, 1);

    QPushButton* closeButton = new QPushButton("X");
    closeButton->setStyleSheet("border: none;");
    closeButton->setFixedSize(CLOSE_BTN_SIZE, CLOSE_BTN_SIZE);
    connect(
        closeButton,
        &QPushButton::clicked,
        this,
        &Sticker::closeButton_clicked);

    hbox->addWidget(closeButton, 0);

    // // Body
    QSizePolicy expand = QSizePolicy(
        QSizePolicy::Expanding,
        QSizePolicy::Expanding);

    textEdit = new StickerEdit();
    textEdit->setSizePolicy(expand);
    textEdit->setMinimumSize(0, 0);
    textEdit->installEventFilter(this);
    textEdit->viewport()->installEventFilter(this);
    textEdit->viewport()->setMouseTracking(true);

    vbox->addWidget(textEdit, 1);

    setBackgroundColor(ConfigManager::getInstance().getConfig().cloner.color);
}

Sticker::~Sticker()
{

}

// // External events

void Sticker::notifyTextChanged()
{
    wrapper->notifyTextChanged();
}

void Sticker::notifyRaise()
{
    wrapper->activateWindow();
    // wrapper->raise();
}

bool Sticker::eventFilter(QObject* watched, QEvent* event)
{
    QWidget* source = qobject_cast<QWidget*>(watched);
    bool isHeader = (watched == header);
    bool isViewport = textEdit && source == textEdit->viewport();

    if ((isHeader || isViewport) && source)
    {
        if (event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::MouseMove
            || event->type() == QEvent::MouseButtonRelease)
        {
            QMouseEvent* mouseEvent = (QMouseEvent*)event;
            QPointF local = source->mapTo(this, mouseEvent->position().toPoint());
            double rightEdge = source->mapTo(this, QPoint(source->width(), 0)).x();

            if (event->type() == QEvent::MouseButtonPress
                && mouseEvent->button() == Qt::LeftButton)
            {
                uint32_t sides = resizeSidesAt(local, rightEdge);

                if (sides)
                {
                    scalingSide = sides;
                    wrapper->startResizing(sides, mouseEvent->globalPosition());
                    return true;
                }

                if (isHeader)
                    header_pressed(mouseEvent);
            }

            if (event->type() == QEvent::MouseMove)
            {
                if (scalingSide)
                {
                    wrapper->resizeTo(mouseEvent->globalPosition());
                    return true;
                }

                uint32_t sides = resizeSidesAt(local, rightEdge);

                if (sides)
                {
                    source->setCursor(resizeCursor(sides));
                    return true;
                }

                if (isHeader)
                    source->unsetCursor();
            }

            if (event->type() == QEvent::MouseButtonRelease
                && mouseEvent->button() == Qt::LeftButton)
            {
                if (scalingSide)
                {
                    wrapper->endResizing();
                    scalingSide = 0;

                    uint32_t sides = resizeSidesAt(local, rightEdge);

                    if (sides)
                        source->setCursor(resizeCursor(sides));
                    else
                        source->unsetCursor();

                    return true;
                }

                if (isHeader)
                    header_released(mouseEvent);
            }
        }

        if (event->type() == QEvent::Leave && !scalingSide)
            source->unsetCursor();
    }

    if (event->type() == QEvent::KeyPress)
    {
        QKeyEvent* keyPress = (QKeyEvent*) event;
        if (keyPress->key() == Qt::Key_Escape)
        {
            setFocus();
            event->accept();
            return true;
        }
    }

    return QFrame::eventFilter(watched, event);
}

// // Internal events

void Sticker::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        uint32_t sides = resizeSidesAt(event->position());

        if (sides)
        {
            scalingSide = sides;
            wrapper->startResizing(sides, event->globalPosition());
            event->accept();
            return;
        }
    }

    QFrame::mousePressEvent(event);
}

void Sticker::mouseMoveEvent(QMouseEvent* event)
{
    if (scalingSide)
    {
        wrapper->resizeTo(event->globalPosition());
        event->accept();
        return;
    }

    uint32_t sides = resizeSidesAt(event->position());

    if (sides)
    {
        setCursor(resizeCursor(sides));
        event->accept();
        return;
    }

    unsetCursor();
    QFrame::mouseMoveEvent(event);
}

void Sticker::mouseReleaseEvent(QMouseEvent* event)
{
    if (scalingSide && event->button() == Qt::LeftButton)
    {
        wrapper->endResizing();
        scalingSide = 0;
        event->accept();
        return;
    }

    QFrame::mouseReleaseEvent(event);
}

void Sticker::closeButton_clicked()
{
    wrapper->closeWindow();
}

void Sticker::header_pressed(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;

    setFocus();

    wrapper->startDragging(event->globalPosition());
}

void Sticker::header_released(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;

    wrapper->endDragging();
}

uint32_t Sticker::resizeSidesAt(const QPointF& pos, double rightEdge) const
{
    double right = rightEdge >= 0 ? rightEdge : width();

    if (pos.x() < 0 || pos.y() < 0 || pos.x() > right || pos.y() > height())
        return 0;

    uint32_t sides = 0;

    if (pos.x() < RESIZE_MARGIN)
        sides |= LEFT;
    else if (pos.x() > right - RESIZE_MARGIN)
        sides |= RIGHT;

    if (pos.y() < RESIZE_MARGIN)
        sides |= TOP;
    else if (pos.y() > height() - RESIZE_MARGIN)
        sides |= BOTTOM;

    return sides;
}

Qt::CursorShape Sticker::resizeCursor(uint32_t sides) const
{
    int sx = (sides & LEFT) ? -1 : (sides & RIGHT) ? 1 : 0;
    int sy = (sides & TOP) ? -1 : (sides & BOTTOM) ? 1 : 0;

    QPointF direction;

    if (sx && sy)
        direction = QPointF(sx * width() / 2.0, sy * height() / 2.0);
    else
        direction = QPointF(sx, sy);

    QTransform rotation;
    rotation.rotate(wrapper->getAngle());
    QPointF screenDirection = rotation.map(direction);

    double angle = std::atan2(screenDirection.y(), screenDirection.x()) * RAD2DEG;
    angle = std::fmod(angle + 180.0, 180.0);

    if (angle < 22.5 || angle >= 157.5)
        return Qt::SizeHorCursor;

    if (angle < 67.5)
        return Qt::SizeFDiagCursor;

    if (angle < 112.5)
        return Qt::SizeVerCursor;

    return Qt::SizeBDiagCursor;
}

//Context menu
void Sticker::contextMenuEvent(QContextMenuEvent *event) {
    QMenu menu(nullptr);

    
    // // Stacking
    QMenu* stacking = menu.addMenu("Stacking");

    QAction *alOnTop    = stacking->addAction("Set always on Top");
    QAction *free       = stacking->addAction("Set free stacking");
    QAction *alOnBottom = stacking->addAction("Set always on Bottom");
    
    alOnTop->setCheckable(true);
    free->setCheckable(true);
    alOnBottom->setCheckable(true);

    StackPos pos = wrapper->getStackPos();

    alOnTop->setChecked(pos == SP_TOP);
    free->setChecked(pos == SP_FREE);
    alOnBottom->setChecked(pos == SP_BOTTOM);


    // // Setting color
    QAction* setColor = menu.addAction("Set Color");

    // // Start
    QAction *selectedAction = menu.exec(event->globalPos());

    if (selectedAction == alOnTop)
        wrapper->setStackPos(SP_TOP);
    if (selectedAction == free)
        wrapper->setStackPos(SP_FREE);
    if (selectedAction == alOnBottom)
        wrapper->setStackPos(SP_BOTTOM);
    if (selectedAction == setColor)
    {
        QColor color = QColorDialog::getColor(backgroundColor);
        if (color.isValid())
            wrapper->setBackgroundColor(color);
    }
}

// // Getters and setters
void Sticker::setBackgroundColor(QColor color)
{
    int h = 0, s = 0, l = 0;
    color.getHsl(&h, &s, &l);

    //Calculate lumninance
    float r = 0, g = 0, b = 0;
    color.getRgbF(&r, &g, &b);
    r = std::pow(r, 2.2);
    g = std::pow(g, 2.2);
    b = std::pow(b, 2.2);
    float L = 0.2126 * r + 0.7152 * g + 0.0722 * b;

    QColor headerColor = QColor::fromHsl(
        h,
        std::max(int(s * 0.9), 0),
        std::max(int(l * 0.9), 0));

    QColor borderColor = QColor::fromHsl(
        h,
        std::min(int(s * 1.2f), 255),
        std::max(int(l * 0.8f), 0));

    QColor scrollHandleColor = QColor::fromHsl(
        h,
        std::max(int(s * 0.8f), 0),
        std::max(int(l * 0.76f), 0));

    QString penColor = L > 0.179 ? "black" : "white";

    setStyleSheet("QWidget {background: " + color.name()
    + "; color: " + penColor
    + ";} QWidget#Sticker {border: 2px solid " + borderColor.name() + ";}"
    + "QScrollBar { width: 10px; background: "+ headerColor.name() + "; }"
    + "QScrollBar::handle {border-radius: 5px; background:" + scrollHandleColor.name() + ";}"
    );
    header->setStyleSheet("background: " + headerColor.name() + "; color: " + penColor + ";");

    backgroundColor = color;
}

QColor Sticker::getBackgroundColor()
{
    return backgroundColor;
}

void Sticker::setText(QString text)
{
    textEdit->setInnerText(text);
}

QString Sticker::getText()
{
    return textEdit->getInnerText();
}