#pragma once

class StickerWrapper;

#include <qframe.h>
#include <qtmetamacros.h>
#include <qwidget.h>
#include "StickerEdit.h"

enum ScalingSide {
    LEFT = 1,
    RIGHT = 2,
    TOP = 4,
    BOTTOM = 8
};

class Sticker : public QFrame
{
public:
    Sticker(StickerWrapper* parent = nullptr);
    ~Sticker();

    void setBackgroundColor(QColor color);
    QColor getBackgroundColor();

    void setText(QString text);
    QString getText();

    void notifyTextChanged();
    void notifyRaise();
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

    void closeButton_clicked();
    void header_pressed(QMouseEvent* event);
    void header_released(QMouseEvent* event);

    uint32_t resizeSidesAt(const QPointF& pos, double rightEdge = -1) const;
    Qt::CursorShape resizeCursor(uint32_t sides) const;

    QFrame* header;
    StickerEdit* textEdit;

    StickerWrapper* wrapper;

    uint32_t scalingSide;

    QColor backgroundColor;
};