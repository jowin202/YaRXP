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

    //MapView::paintEvent looked up the data for all tiles; scene()->render()
    //(Save Map Pic) did not: then the tile looks up itself
    QJsonArray own_values;
    int own_width = 0, own_height = 0;
    bool has_tiles = opt->cached ? opt->has_tiles : mc->paint_data(&own_values, &own_width, &own_height);
    const QJsonArray &values = opt->cached ? opt->values : own_values;
    int width = opt->cached ? opt->width : own_width;
    int height = opt->cached ? opt->height : own_height;

    painter->fillRect(0,0,32,32, mc->getDB()->transparent);

    if (has_tiles)
    {
        int index = this->pos.x() + this->pos.y() * width;
        int layer_size = width * height;

        painter->setOpacity(1.0);
        mc->draw_tile(painter, values.at(index).toInt());

        if (!opt->current_and_below || opt->layer >= 1)
        {
            if (opt->layer < 1)
                painter->setOpacity(0.5);
            mc->draw_tile(painter, values.at(index + layer_size).toInt());

            if (!opt->current_and_below || opt->layer == 2)
            {
                if (opt->layer < 2)
                    painter->setOpacity(0.5);

                mc->draw_tile(painter, values.at(index + 2 * layer_size).toInt());
            }
        }
    }

    if (opt->mode == MapView::EVENT)
    {
        QPen gridPen(QColor(0, 0, 0, 160));
        gridPen.setWidth(1);
        painter->setPen(gridPen);
        painter->drawRect(0,0,32,32);
        bool has_event = opt->cached ? opt->event_tiles.contains(pos.x() + pos.y() * 65536)
                                     : mc->event_on_pos(pos).contains("RXClass");
        if (has_event)
        {
            painter->setOpacity(0.5);
            painter->fillRect(0,0,32,32, Qt::white);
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
    if ((opt->cached ? opt->party_start : mc->party_start()) == this->pos)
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
}

QRectF MapTile::boundingRect() const
{
    return QRectF(0,0,32,32);
}

