#include "mapmove.h"

#include <algorithm>

//Pokemon Essentials is not a part of RPG Maker XP: the code for its files is in
//PBS/essentialsmapfiles.cpp, and what is left of it here is marked POKEMON ESSENTIALS ONLY

MapMove MapMove::from_sides(int map_id, int old_width, int old_height, int left, int top, int right, int bottom)
{
    MapMove move;
    move.map_id = map_id;
    move.dx = left;
    move.dy = top;
    move.old_width = old_width;
    move.old_height = old_height;
    move.width = old_width + left + right;
    move.height = old_height + top + bottom;
    return move;
}

MapMove MapMove::inverse() const
{
    MapMove move;
    move.map_id = this->map_id;
    move.dx = -this->dx;
    move.dy = -this->dy;
    move.old_width = this->width;
    move.old_height = this->height;
    move.width = this->old_width;
    move.height = this->old_height;
    return move;
}

QJsonObject MapMove::to_json() const
{
    return QJsonObject({{"map_id", map_id}, {"dx", dx}, {"dy", dy}, {"old_width", old_width},
                        {"old_height", old_height}, {"width", width}, {"height", height}});
}

MapMove MapMove::from_json(const QJsonObject &obj)
{
    MapMove move;
    move.map_id = obj.value("map_id").toInt();
    move.dx = obj.value("dx").toInt();
    move.dy = obj.value("dy").toInt();
    move.old_width = obj.value("old_width").toInt();
    move.old_height = obj.value("old_height").toInt();
    move.width = obj.value("width").toInt();
    move.height = obj.value("height").toInt();
    return move;
}

QString MapReference::text(const QPoint &p) const
{
    if (this->axis == X) return QString::number(p.x());
    if (this->axis == Y) return QString::number(p.y());
    return QString("(%1,%2)").arg(p.x()).arg(p.y());
}

QString MapReferences::kind_name(int kind)
{
    switch (kind)
    {
    case START: return "Starting position";
    case TRANSFERS: return "Transfer Player to this map";
    case EVENT_LOCATIONS: return "Set Event Location on this map";
    //######################## POKEMON ESSENTIALS ONLY: begin ########################
    case CONNECTIONS: return "Map connections (Pokémon Essentials)";
    case PBS_POSITIONS: return "Home, healing spots and fly targets (Pokémon Essentials)";
    //######################## POKEMON ESSENTIALS ONLY: end ##########################
    }
    return QString();
}

bool MapReferences::command(QJsonObject &cmd, bool own_map, const MapMove &move, int kinds, Place *found)
{
    const int code = cmd.value("@code").toInt();
    if (code != 201 && code != 202) return false;
    QJsonArray p = cmd.value("@parameters").toArray();
    int kind;
    if (code == 201)
    {
        //Transfer Player: [0 direct / 1 by variables, map, x, y, direction, fading]
        if (p.count() < 4 || p.at(0).toInt() != 0 || p.at(1).toInt() != move.map_id) return false;
        kind = TRANSFERS;
    }
    else
    {
        //Set Event Location: [event, 0 direct / 1 by variables / 2 exchange with an event, x, y, direction]
        if (!own_map || p.count() < 4 || p.at(1).toInt() != 0) return false;
        kind = EVENT_LOCATIONS;
    }
    const QPoint pos(p.at(2).toInt(), p.at(3).toInt());
    if (found != nullptr)
    {
        found->kind = kind;
        found->what = code == 201 ? "Transfer Player" : "Set Event Location";
        found->pos = pos;
        return true;
    }
    if (!(kinds & kind) || !move.moves()) return false;
    p[2] = move.moved(pos).x();
    p[3] = move.moved(pos).y();
    cmd.insert("@parameters", p);
    return true;
}

bool MapReferences::list(QJsonArray &list, bool own_map, const MapMove &move, int kinds, QList<Place> *found, const Place &place)
{
    bool changed = false;
    for (int i = 0; i < list.count(); i++)
    {
        QJsonObject cmd = list.at(i).toObject();
        Place p = place;
        if (!command(cmd, own_map, move, kinds, found != nullptr ? &p : nullptr)) continue;
        if (found != nullptr)
        {
            p.line = i + 1;
            found->append(p);
        }
        else
        {
            list[i] = cmd;
            changed = true;
        }
    }
    return changed;
}

bool MapReferences::pages(QJsonArray &pages, bool own_map, const MapMove &move, int kinds, QList<Place> *found, Place place)
{
    bool changed = false;
    for (int i = 0; i < pages.count(); i++)
    {
        QJsonObject page = pages.at(i).toObject();
        QJsonArray commands = page.value("@list").toArray();
        place.page = i + 1;
        if (!list(commands, own_map, move, kinds, found, place)) continue;
        page.insert("@list", commands);
        pages[i] = page;
        changed = true;
    }
    return changed;
}

QJsonObject MapReferences::system(const QJsonObject &system, const MapMove &move, int kinds)
{
    if (!(kinds & START) || !move.moves() || system.value("@start_map_id").toInt() != move.map_id) return system;
    QJsonObject result = system;
    result.insert("@start_x", system.value("@start_x").toInt() + move.dx);
    result.insert("@start_y", system.value("@start_y").toInt() + move.dy);
    return result;
}

QJsonObject MapReferences::event(const QJsonObject &event, int map_id, const MapMove &move, int kinds)
{
    QJsonArray pages = event.value("@pages").toArray();
    if (!MapReferences::pages(pages, map_id == move.map_id, move, kinds, nullptr, Place())) return event;
    QJsonObject result = event;
    result.insert("@pages", pages);
    return result;
}

QJsonObject MapReferences::map(const QJsonObject &map, int map_id, const MapMove &move, int kinds)
{
    if (!move.moves() || !(kinds & (TRANSFERS | EVENT_LOCATIONS))) return map;
    QJsonObject events = map.value("@events").toObject();
    bool changed = false;
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (!it.value().isObject()) continue;
        const QJsonObject old_event = it.value().toObject();
        const QJsonObject new_event = MapReferences::event(old_event, map_id, move, kinds);
        if (new_event == old_event) continue;
        it.value() = new_event;
        changed = true;
    }
    if (!changed) return map;
    QJsonObject result = map;
    result.insert("@events", events);
    return result;
}

QJsonArray MapReferences::common_events(const QJsonArray &events, const MapMove &move, int kinds)
{
    if (!move.moves() || !(kinds & TRANSFERS)) return events;
    QJsonArray result = events;
    for (int i = 0; i < result.count(); i++)
    {
        if (!result.at(i).isObject()) continue;
        QJsonObject event = result.at(i).toObject();
        QJsonArray commands = event.value("@list").toArray();
        if (!list(commands, false, move, kinds, nullptr, Place())) continue;
        event.insert("@list", commands);
        result[i] = event;
    }
    return result;
}

QJsonArray MapReferences::troops(const QJsonArray &troops, const MapMove &move, int kinds)
{
    if (!move.moves() || !(kinds & TRANSFERS)) return troops;
    QJsonArray result = troops;
    for (int i = 0; i < result.count(); i++)
    {
        if (!result.at(i).isObject()) continue;
        QJsonObject troop = result.at(i).toObject();
        QJsonArray pages = troop.value("@pages").toArray();
        if (!MapReferences::pages(pages, false, move, kinds, nullptr, Place())) continue;
        troop.insert("@pages", pages);
        result[i] = troop;
    }
    return result;
}

QList<MapReferences::Place> MapReferences::find_in_system(const QJsonObject &system, int target_id)
{
    QList<Place> found;
    if (system.value("@start_map_id").toInt() == target_id)
        found.append({START, "Starting position of the party",
                      QPoint(system.value("@start_x").toInt(), system.value("@start_y").toInt()), 0, QString(), 0, 0});
    return found;
}

QList<MapReferences::Place> MapReferences::find_in_map(const QJsonObject &map, int map_id, int target_id)
{
    MapMove target;
    target.map_id = target_id;
    QList<Place> found;
    const QJsonObject events = map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
    {
        if (!it.value().isObject()) continue;
        const QJsonObject event = it.value().toObject();
        QJsonArray pages = event.value("@pages").toArray();
        Place place = {0, QString(), QPoint(), event.value("@id").toInt(), event.value("@name").toString(), 0, 0};
        MapReferences::pages(pages, map_id == target_id, target, 0, &found, place);
    }
    //the keys of the events are texts: 1, 10, 2
    std::stable_sort(found.begin(), found.end(), [](const Place &a, const Place &b) { return a.id < b.id; });
    return found;
}

QList<MapReferences::Place> MapReferences::find_in_common_events(const QJsonArray &events, int target_id)
{
    MapMove target;
    target.map_id = target_id;
    QList<Place> found;
    for (int i = 0; i < events.count(); i++)
    {
        if (!events.at(i).isObject()) continue;
        const QJsonObject event = events.at(i).toObject();
        QJsonArray commands = event.value("@list").toArray();
        list(commands, false, target, 0, &found, {0, QString(), QPoint(), i, event.value("@name").toString(), 0, 0});
    }
    return found;
}

QList<MapReferences::Place> MapReferences::find_in_troops(const QJsonArray &troops, int target_id)
{
    MapMove target;
    target.map_id = target_id;
    QList<Place> found;
    for (int i = 0; i < troops.count(); i++)
    {
        if (!troops.at(i).isObject()) continue;
        const QJsonObject troop = troops.at(i).toObject();
        QJsonArray pages = troop.value("@pages").toArray();
        MapReferences::pages(pages, false, target, 0, &found, {0, QString(), QPoint(), i, troop.value("@name").toString(), 0, 0});
    }
    return found;
}
