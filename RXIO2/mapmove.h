#ifndef MAPMOVE_H
#define MAPMOVE_H

#include <QPoint>
#include <QString>
#include <QList>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <functional>

/*
 * Pokemon Essentials is not a part of RPG Maker XP. What belongs to it is marked with the
 * words POKEMON ESSENTIALS ONLY, here and in the other files of the editor (search for
 * them to find all places). The code for its files is in PBS/essentialsmapfiles.h. In a
 * project without Pokemon Essentials nothing of it is read, shown or written
 * (RPGDB::is_essentials_project).
 */

/*
 * MapMove – a map gets columns and rows added or removed at its four sides. What was at
 * (x,y) is at (x+dx, y+dy) afterwards, so every position on this map that is stored
 * somewhere else in the project has to move too (MapReferences).
 */
struct MapMove
{
    int map_id = 0;
    int dx = 0, dy = 0;                 //columns added on the left and rows added at the top (negative: removed)
    int old_width = 0, old_height = 0;
    int width = 0, height = 0;          //afterwards

    //left, top, right, bottom: tiles added at this side (negative: removed)
    static MapMove from_sides(int map_id, int old_width, int old_height, int left, int top, int right, int bottom);

    bool changes_size() const { return width != old_width || height != old_height; }
    bool moves() const { return dx != 0 || dy != 0; }
    QPoint moved(const QPoint &p) const { return p + QPoint(dx, dy); }
    //for a position after the move
    bool inside(const QPoint &p) const { return p.x() >= 0 && p.y() >= 0 && p.x() < width && p.y() < height; }
    MapMove inverse() const;
    bool operator==(const MapMove &o) const
    {
        return map_id == o.map_id && dx == o.dx && dy == o.dy && old_width == o.old_width
                && old_height == o.old_height && width == o.width && height == o.height;
    }

    QJsonObject to_json() const;
    static MapMove from_json(const QJsonObject &obj);
};

//one position on a map that is stored outside of the tiles and events of that map
struct MapReference
{
    //X and Y: an offset along an edge, only pos.x() or pos.y() counts.
    //## POKEMON ESSENTIALS ONLY: X and Y are for its map connections, everything else is a POINT
    enum Axis { POINT, X, Y };

    int kind = 0;       //MapReferences::Kind
    QString where;      //"002: Orchard, event 003 (Gate), page 1, line 4"
    QString what;       //"Transfer Player"
    QPoint pos;
    int axis = POINT;

    QString text(const QPoint &p) const; //"(3,12)" or "7"
};

/*
 * MapReferences – finds and moves the positions on a map that are stored in the data of an
 * RPG Maker XP project. Moving is a plain shift without a check of the map size: this way
 * the move back (undo) restores every position. A position whose tile was removed is
 * outside of the map afterwards.
 */
class MapReferences
{
public:
    enum Kind
    {
        START = 1,            //starting position of the party (System)
        TRANSFERS = 2,        //Transfer Player to this map (events of all maps, common events, battle events)
        EVENT_LOCATIONS = 4,  //Set Event Location in the events of this map
        PROJECT = START | TRANSFERS | EVENT_LOCATIONS,

        //######################## POKEMON ESSENTIALS ONLY: begin ########################
        //positions in the files of Pokemon Essentials (PBS/essentialsmapfiles.h). A project
        //without these files has no positions of these kinds
        CONNECTIONS = 8,      //map connections
        PBS_POSITIONS = 16,   //Home, HealingSpot and the fly targets of the town map
        PBS = CONNECTIONS | PBS_POSITIONS,
        //######################## POKEMON ESSENTIALS ONLY: end ##########################

        ALL = PROJECT | PBS
    };
    static QString kind_name(int kind);

    //the data with the positions moved. map_id: the map these events belong to
    static QJsonObject system(const QJsonObject &system, const MapMove &move, int kinds);
    static QJsonObject map(const QJsonObject &map, int map_id, const MapMove &move, int kinds);
    static QJsonArray common_events(const QJsonArray &events, const MapMove &move, int kinds);
    static QJsonArray troops(const QJsonArray &troops, const MapMove &move, int kinds);
    //a copied event (clipboard)
    static QJsonObject event(const QJsonObject &event, int map_id, const MapMove &move, int kinds);

    //the positions on map target_id. The texts of where are made by the caller: these functions
    //give the place inside of the data (event id, page and line count from 1; page 0: no pages)
    struct Place { int kind; QString what; QPoint pos; int id; QString name; int page; int line; };
    static QList<Place> find_in_system(const QJsonObject &system, int target_id);
    static QList<Place> find_in_map(const QJsonObject &map, int map_id, int target_id);
    static QList<Place> find_in_common_events(const QJsonArray &events, int target_id);
    static QList<Place> find_in_troops(const QJsonArray &troops, int target_id);

private:
    //the command with its position moved (kinds), or the position it has (found). own_map: the
    //commands run on the map that is moved
    static bool command(QJsonObject &cmd, bool own_map, const MapMove &move, int kinds, Place *found);
    static bool list(QJsonArray &list, bool own_map, const MapMove &move, int kinds, QList<Place> *found, const Place &place);
    static bool pages(QJsonArray &pages, bool own_map, const MapMove &move, int kinds, QList<Place> *found, Place place);
};

#endif // MAPMOVE_H
