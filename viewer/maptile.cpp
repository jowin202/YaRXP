#include "maptile.h"
#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgmapcontroller.h"
#include "mapview.h"

MapTile::MapTile(RPGMapController *mc, QPoint pos, tile_options *options)
{
    this->mc = mc;
    this->pos = pos;
    this->opt = options;
}

void MapTile::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    Q_UNUSED(widget);
    Q_UNUSED(option);

    QImage img1 = mc->get_tile_from_pos(this->pos, 0);
    QImage img2 = mc->get_tile_from_pos(this->pos, 1);
    QImage img3 = mc->get_tile_from_pos(this->pos, 2);

    painter->fillRect(0,0,32,32, mc->getDB()->transparent);

    painter->setOpacity(1.0);
    painter->drawImage(0,0, img1);


    if (!opt->current_and_below || opt->layer >= 1)
    {
        if (opt->layer < 1)
            painter->setOpacity(0.5);
        painter->drawImage(0,0, img2);

        if (!opt->current_and_below || opt->layer == 2)
        {
            if (opt->layer < 2)
                painter->setOpacity(0.5);

            painter->drawImage(0,0, img3);
        }
    }

    if (opt->mode == MapView::EVENT)
    {
        QPen gridPen(QColor(0, 0, 0, 160));
        gridPen.setWidth(1);
        painter->setPen(gridPen);
        painter->drawRect(0,0,32,32);
        QJsonObject event = mc->event_on_pos(pos);
        if (event.contains("RXClass"))
        {
            painter->setOpacity(0.5);
            painter->fillRect(0,0,32,32, Qt::white);
            painter->setOpacity(0.8);
            //painter->drawImage(QPoint(0,0),event->get_event_pic());
            painter->setOpacity(1);

            QPen pen;
            pen.setColor(Qt::white);
            pen.setWidth(3);
            painter->setPen(pen);
            painter->drawRect(2,2,28,28);
        }
        if (opt->marked_tile.x() == this->pos.x() && opt->marked_tile.y() == this->pos.y())
        {
            painter->setOpacity(1);
            QPen pen;
            pen.setColor(Qt::black);
            pen.setWidth(3);
            painter->setPen(pen);
            painter->drawRect(2,2,28,28);
        }
    }

    //starting position of the party
    if (mc->getDB() != nullptr && mc->get_current_map_id() > 0
            && mc->getDB()->get_start_map_id() == mc->get_current_map_id()
            && mc->getDB()->get_start_pos() == this->pos)
    {
        painter->setOpacity(0.85);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(Qt::white, 2));
        painter->setBrush(QColor(0x1e, 0x88, 0xe5));
        painter->drawRoundedRect(QRectF(4,4,24,24), 4, 4);
        painter->setOpacity(1);
        QFont font = painter->font();
        font.setBold(true);
        font.setPixelSize(16);
        painter->setFont(font);
        painter->drawText(QRectF(4,4,24,24), Qt::AlignCenter, "S");
        painter->setBrush(Qt::NoBrush);
        painter->setRenderHint(QPainter::Antialiasing, false);
    }

    //for debugging
    //painter->drawRect(0,0,32,32);
}

QRectF MapTile::boundingRect() const
{
    return QRectF(0,0,32,32);
}

