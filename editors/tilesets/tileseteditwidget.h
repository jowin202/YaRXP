#ifndef TILESETEDITWIDGET_H
#define TILESETEDITWIDGET_H

#include <QObject>
#include <QtMath>
#include <QGraphicsView>
#include <QGraphicsPixmapItem>
#include <QMouseEvent>
#include <QScrollBar>

#include "tile.h"

class RPGDB;
class RPGEditorController;

class TilesetEditWidget : public QGraphicsView
{
    Q_OBJECT
public:
    TilesetEditWidget(QWidget *parent);

    void setEC(RPGEditorController *ec) {this->ec = ec; }
    void set_mode(int mode);

    void change_priority(int pos, int val);
    void change_passage(int pos, int val);
    void change_terrain(int pos, int val);

    //scroll so the tile at scene y is centered, also if the view is not shown yet
    void focus_on(int y);

protected:
    void showEvent(QShowEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;


public slots:
    void update_tileset();

signals:
    void hovered(int tile_id); //-1: no tile



private:
    RPGEditorController *ec;
    int tiles_num;
    QGraphicsPixmapItem *autotiles_items[8];

    tileset_tile_options opt;
    int pending_focus_y = -1;
};

#endif // TILESETEDITWIDGET_H
