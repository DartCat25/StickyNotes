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
#include <QToolTip>
#include <string>

#define WIDTH 300
#define HEIGHT 300

#define HEADER_HEIGHT 40
#define CLOSE_BTN_SIZE 20

#define TEXT_MARGIN 10

#define SIZE_MARGIN 20

// // Constructor / destructor

Sticker::Sticker(StickerWrapper* parent) : QFrame()
{
    wrapper = parent;
    nameEditing = false;
    // scalingSide = 0;
    
    setObjectName("Sticker");
    setBaseSize(WIDTH, HEIGHT);
    resize(WIDTH, HEIGHT);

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

    nameEdit = new QLineEdit();
    nameEdit->setReadOnly(true);
    nameEdit->setFrame(false);
    nameEdit->setFocusPolicy(Qt::NoFocus);
    nameEdit->setContextMenuPolicy(Qt::NoContextMenu);
    nameEdit->installEventFilter(this);

    hbox->addWidget(nameEdit, 1);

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

void Sticker::notifyNameChanged(QString name)
{
    wrapper->notifyNameChanged(name);
}

void Sticker::rejectName(QString reason)
{
    if (nameEditing)
        nameError = reason;
}

void Sticker::notifyRaise()
{
    wrapper->activateWindow();
    // wrapper->raise();
}

bool Sticker::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == header || (watched == nameEdit && !nameEditing)) &&
        (
            event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::MouseButtonRelease
        ))
    {
        QMouseEvent* mouseEvent = (QMouseEvent*)event;

        if (mouseEvent->button() == Qt::LeftButton)
        {
            if (event->type() == QEvent::MouseButtonPress)
                header_pressed(mouseEvent);
            else
                header_released(mouseEvent);
            return true;
        }
    }

    if (watched == nameEdit)
    {
        if (!nameEditing && event->type() == QEvent::MouseButtonDblClick)
        {
            QMouseEvent* mouseEvent = (QMouseEvent*)event;

            if (mouseEvent->button() == Qt::LeftButton &&
                !wrapper->wasDragged() &&
                !nameEdit->text().isEmpty() &&
                ConfigManager::getInstance().getConfig().sticker.renameByDoubleClick)
                startNameEditing();

            return true;
        }

        if (event->type() == QEvent::FocusOut && nameEditing)
        {
            finishNameEditing(true, false);
            return false;
        }

        if (event->type() == QEvent::KeyPress && nameEditing)
        {
            int key = ((QKeyEvent*)event)->key();

            if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape)
            {
                finishNameEditing(key != Qt::Key_Escape, true);
                event->accept();
                return true;
            }
        }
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
    // if (event->button() == Qt::LeftButton)
    // {
    //     lastMousePos = event->position();
    //     QPointF clickPos = event->position();
    //     QSize sz = size();


    //     if (clickPos.x() < SIZE_MARGIN)
    //         scalingSide |= ScalingSide::LEFT;
    //     else if (clickPos.x() > sz.width() - SIZE_MARGIN)
    //         scalingSide |= ScalingSide::RIGHT;

    //     if (clickPos.y() < SIZE_MARGIN)
    //         scalingSide |= ScalingSide::TOP;
    //     else if (clickPos.y() > sz.height() - SIZE_MARGIN)
    //         scalingSide |= ScalingSide::BOTTOM;

    //     if (scalingSide)
    //         return;
    // }

    QFrame::mousePressEvent(event);
}

void Sticker::mouseMoveEvent(QMouseEvent* event)
{
    QFrame::mouseMoveEvent(event);
    // if (!scalingSide)
    // {
    //     QFrame::mouseMoveEvent(event);
    //     return;    
    // }

    // QPointF current = event->position();

    // QPointF vec = current - lastMousePos;

    // QPointF curPos = pos();
    // QSize curSize = size();

    // if (scalingSide & ScalingSide::TOP)
    // {
    //     move(curPos.x(), curPos.y() + vec.y());
    //     resize(curSize.width(), curSize.height() - vec.y());
    // }
    // if (scalingSide & ScalingSide::BOTTOM)
    //     resize(curSize.width(), curSize.height() + vec.y());

    // curPos = pos();
    // curSize = size();

    // if (scalingSide & ScalingSide::LEFT)
    // {
    //     move(curPos.x() + vec.x(), curPos.y());
    //     resize(curSize.width() - vec.x(), curSize.height());
    // }
    // if (scalingSide & ScalingSide::RIGHT)
    //     resize(curSize.width() + vec.x(), curSize.height());

    // lastMousePos = current;
    // wrapper->updateMask();
}

void Sticker::mouseReleaseEvent(QMouseEvent* event)
{
    // bool wasScaling = scalingSide != 0;

    // scalingSide = 0;

    // if (wasScaling)
    //     wrapper->notifyTransformChanged();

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

void Sticker::startNameEditing()
{
    if (nameEditing)
        return;

    nameEditing = true;
    nameBeforeEdit = nameEdit->text();

    nameEdit->setReadOnly(false);
    nameEdit->setFocusPolicy(Qt::StrongFocus);
    nameEdit->setFocus(Qt::MouseFocusReason);
    nameEdit->selectAll();
}

void Sticker::finishNameEditing(bool commit, bool releaseFocus)
{
    if (!nameEditing)
        return;

    auto stopEditing = [this, releaseFocus]() {
        nameEditing = false;
        nameEdit->setReadOnly(true);
        nameEdit->setFocusPolicy(Qt::NoFocus);
        QToolTip::hideText();

        if (releaseFocus)
            setFocus();
    };

    QString name = nameEdit->text().trimmed();

    if (!commit || name == nameBeforeEdit)
    {
        nameEdit->setText(nameBeforeEdit);
        stopEditing();
        return;
    }

    if (name.isEmpty())
    {
        showNameError("Name cannot be empty");
        return;
    }

    nameEdit->setText(name);
    nameError.clear();
    notifyNameChanged(name);

    if (!nameError.isEmpty())
    {
        showNameError(nameError);
        return;
    }

    stopEditing();
}

void Sticker::showNameError(QString reason)
{
    QToolTip::showText(
        nameEdit->mapToGlobal(QPoint(0, nameEdit->height())),
        reason,
        nameEdit);

    QTimer::singleShot(0, this, [this]() {
        if (!nameEditing)
            return;

        nameEdit->setFocus(Qt::OtherFocusReason);
        nameEdit->selectAll();
    });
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


    // // Rename
    QAction* rename = menu.addAction("Rename");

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
    if (selectedAction == rename)
        startNameEditing();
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

    QColor nameColor(penColor);
    nameEdit->setStyleSheet(
        "QLineEdit { background: transparent; border: none; font-weight: 600; font-size: 12pt; color: rgba("
        + QString::number(nameColor.red()) + ", "
        + QString::number(nameColor.green()) + ", "
        + QString::number(nameColor.blue()) + ", "
        + "120); }");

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

void Sticker::setName(QString name)
{
    nameEdit->setText(name);
}

QString Sticker::getName()
{
    return nameEdit->text();
}