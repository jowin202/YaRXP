#ifndef TILE_H
#define TILE_H

#include <QGraphicsItem>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QDebug>

class TilesetEditWidget;



struct tileset_tile_options
{
    int mode;
    TilesetEditWidget *parent;
};

class Tile : public QGraphicsItem
{
public:
    Tile(tileset_tile_options *opt, int tile_num, int passage, int priority, int terrain);

    QRectF boundingRect() const override;

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget = nullptr) override;

    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;

    enum { PASSAGES, PASSAGES4, PRIORITY, BUSH, COUNTER, TERRAIN, TILE_ID };

    //the tile id as maps and scripts use it, the first row are the autotiles (0, 48, 96, ...)
    static int id_of(int tile_num) { return tile_num < 8 ? 48 * tile_num : 384 + tile_num - 8; }
    static void draw_id(QPainter *painter, const QRect &rect, int id); //also for the image editor

private:
    tileset_tile_options *opt;
    int tile_num;
    int passage;
    int priority;
    int terrain;

};

#endif // TILE_H
