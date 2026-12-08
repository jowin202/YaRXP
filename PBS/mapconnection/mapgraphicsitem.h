#ifndef MAPGRAPHICSITEM_H
#define MAPGRAPHICSITEM_H

#include <QObject>
#include <QGraphicsItem>
#include <QPainter>
#include <QGraphicsSceneMouseEvent>
#include <QMouseEvent>
#include <QMultiMap>
#include <QRect>

#include "link.h"


//one map in the connection view
class MapGraphicsItem : public QGraphicsObject
{
    Q_OBJECT
public:
    MapGraphicsItem();

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget = nullptr) override;
    QRectF boundingRect() const override;

    int width();
    int height();

    void setImage(QImage img, int self_id);
    void addLink(QRect link_area, int dest);
    void set_name(QString name);
    void set_highlight(bool highlight) { this->highlight = highlight; }
    //AXIS_X: can be dragged horizontally (north/south neighbour), AXIS_Y vertically
    enum { AXIS_NONE, AXIS_X, AXIS_Y };
    void set_drag_axis(int axis);

    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;


signals:
    void mouse_clicked(int);
    void dragged(int map_id, int tiles); //moved along its axis by this many tiles

private:
    int h = 0;
    int w = 0;
    QImage img;
    QList<link> link_list;
    int self_id = 0;
    bool highlight = false;
    int drag_axis = AXIS_NONE;
    QPointF drag_start;
};

#endif // MAPGRAPHICSITEM_H
