#include "mapgraphicsitem.h"

#include <QCursor>
#include <QtMath>

//map name on top of a map, always readable (independent of the zoom)
class MapNameLabel : public QGraphicsItem
{
public:
    MapNameLabel(QString text, QGraphicsItem *parent) : QGraphicsItem(parent), text(text)
    {
        this->setFlag(QGraphicsItem::ItemIgnoresTransformations);
        this->setAcceptedMouseButtons(Qt::NoButton);
        QFont font;
        font.setBold(true);
        this->font = font;
        QFontMetrics fm(font);
        this->rect = QRectF(0, 0, fm.horizontalAdvance(text) + 10, fm.height() + 4);
    }
    QRectF boundingRect() const override { return rect; }
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->fillRect(rect, QColor(0, 0, 0, 170));
        painter->setPen(Qt::white);
        painter->setFont(font);
        painter->drawText(rect, Qt::AlignCenter, text);
    }

private:
    QString text;
    QFont font;
    QRectF rect;
};

MapGraphicsItem::MapGraphicsItem()
{
}

void MapGraphicsItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    Q_UNUSED(option);
    Q_UNUSED(widget);

    if (!img.isNull())
        painter->drawImage(0,0,img);

    if (this->highlight)
    {
        painter->setPen(QPen(QColor(255, 210, 0), 8));
        painter->drawRect(QRectF(4, 4, w - 8, h - 8));
    }
    else if (this->drag_axis != AXIS_NONE)
    {
        painter->setPen(QPen(QColor(80, 170, 255), 4, Qt::DashLine));
        painter->drawRect(QRectF(2, 2, w - 4, h - 4));
    }
}

QRectF MapGraphicsItem::boundingRect() const
{
    return QRectF(0,0,w,h);
}

int MapGraphicsItem::width()
{
    return this->w;
}

int MapGraphicsItem::height()
{
    return this->h;
}

void MapGraphicsItem::setImage(QImage img, int self_id)
{
    this->w = img.width();
    this->h = img.height();
    this->img = img;
    this->self_id = self_id;
}

void MapGraphicsItem::addLink(QRect link_area, int dest)
{
    link current_link;
    current_link.rect = link_area;
    current_link.dest = dest;
    this->link_list.append(current_link);
}

void MapGraphicsItem::set_name(QString name)
{
    MapNameLabel *label = new MapNameLabel(name, this);
    label->setPos(8, 8);
}

void MapGraphicsItem::set_drag_axis(int axis)
{
    this->drag_axis = axis;
    this->setFlag(QGraphicsItem::ItemIsMovable, axis != AXIS_NONE);
    this->setFlag(QGraphicsItem::ItemSendsGeometryChanges, axis != AXIS_NONE);
    if (axis == AXIS_X)
        this->setCursor(Qt::SizeHorCursor);
    else if (axis == AXIS_Y)
        this->setCursor(Qt::SizeVerCursor);
}

void MapGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
    this->drag_start = this->pos();
    if (this->drag_axis != AXIS_NONE)
        QGraphicsObject::mousePressEvent(event); //start moving
    else
        event->accept(); //for the double click
}

void MapGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
    if (this->drag_axis != AXIS_NONE)
        QGraphicsObject::mouseReleaseEvent(event);
    QPointF delta = this->pos() - this->drag_start;
    int tiles = qRound((this->drag_axis == AXIS_X ? delta.x() : delta.y()) / 32);
    if (tiles != 0)
        emit dragged(this->self_id, tiles);
}

void MapGraphicsItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
    //transfer events lead to their destination, otherwise to this map
    QPoint click_dest = QPoint(event->pos().x(), event->pos().y());
    for (int i = 0; i < link_list.count(); i++)
    {
        if (link_list.at(i).rect.contains(click_dest))
        {
            emit mouse_clicked(link_list.at(i).dest);
            return;
        }
    }
    emit mouse_clicked(self_id);
}

QVariant MapGraphicsItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionChange && this->drag_axis != AXIS_NONE)
    {
        //only along the shared edge, in whole tiles
        QPointF p = value.toPointF();
        if (this->drag_axis == AXIS_X)
            return QPointF(drag_start.x() + 32 * qRound((p.x() - drag_start.x()) / 32), drag_start.y());
        return QPointF(drag_start.x(), drag_start.y() + 32 * qRound((p.y() - drag_start.y()) / 32));
    }
    return QGraphicsObject::itemChange(change, value);
}
