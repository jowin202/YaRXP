#ifndef TILESETMAPPING_H
#define TILESETMAPPING_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVector>

/*
 * TilesetMapping – where the tiles of a tileset image went after the image was edited.
 *
 * Works on the "position" of a tile in the image (0 = top left, 8 per row); the tile
 * ids of maps, events and flag tables are position + 384 (below that: autotiles).
 */
struct TilesetMapping
{
    static const int FIRST = 384; //tile id of position 0

    QVector<int> new_position; //old position -> new position, -1: deleted
    QVector<bool> redrawn;     //old position -> the graphic was changed (information for the user)
    int new_count = 0;         //tiles of the new image

    int old_count() const { return new_position.count(); }

    //tile id -> new tile id, 0 (empty) for deleted tiles. Autotiles stay. Ids behind the
    //end of the image (a map may contain them) stay behind the end
    int id(int tile_id) const
    {
        int position = tile_id - FIRST;
        if (position < 0) return tile_id;
        if (position >= old_count()) return tile_id + new_count - old_count();
        return new_position.at(position) < 0 ? 0 : FIRST + new_position.at(position);
    }
    bool is_deleted(int tile_id) const { return tile_id >= FIRST && id(tile_id) == 0; }
    bool is_redrawn(int tile_id) const { return redrawn.value(tile_id - FIRST, false) && !is_deleted(tile_id); }
    bool is_identity() const; //no tile id changes (the graphics may)

    //the data with the new ids: cells and event graphics of a map
    QJsonObject map(QJsonObject map) const;
    //the data of a tileset: passages (with bush and counter flag), priorities, terrain tags
    QJsonObject tileset(QJsonObject tileset) const;
};

//a page of an event that shows a tile of the tileset
struct TilesetEventUse
{
    int event_id;
    QString event_name;
    int page; //from 0
    int tile_id;
};

//what a map uses of a tileset image
struct TilesetMapUse
{
    int map_id;
    QString map_name;
    int tileset_id;
    QVector<int> cells; //position -> number of cells
    QList<TilesetEventUse> events;

    static TilesetMapUse of_map(int map_id, const QString &map_name, const QJsonObject &map, int tile_count);
};

#endif // TILESETMAPPING_H
