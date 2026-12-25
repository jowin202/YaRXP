#include "tilesetmapping.h"

#include <QJsonArray>

bool TilesetMapping::is_identity() const
{
    if (new_count != old_count()) return false;
    for (int i = 0; i < new_position.count(); i++)
        if (new_position.at(i) != i) return false;
    return true;
}

QJsonObject TilesetMapping::map(QJsonObject map) const
{
    QJsonObject data = map.value("@data").toObject();
    QJsonArray values = data.value("values").toArray();
    for (int i = 0; i < values.count(); i++)
    {
        int old_id = values.at(i).toInt();
        int new_id = this->id(old_id);
        if (new_id != old_id) values[i] = new_id;
    }
    data.insert("values", values);
    map.insert("@data", data);

    QJsonObject events = map.value("@events").toObject();
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (!it.value().isObject()) continue; //"RXClass"
        QJsonObject event = it.value().toObject();
        QJsonArray pages = event.value("@pages").toArray();
        bool changed = false;
        for (int p = 0; p < pages.count(); p++)
        {
            QJsonObject page = pages.at(p).toObject();
            QJsonObject graphic = page.value("@graphic").toObject();
            int old_id = graphic.value("@tile_id").toInt();
            int new_id = this->id(old_id);
            if (new_id == old_id) continue;
            graphic.insert("@tile_id", new_id);
            page.insert("@graphic", graphic);
            pages[p] = page;
            changed = true;
        }
        if (!changed) continue;
        event.insert("@pages", pages);
        it.value() = event;
    }
    map.insert("@events", events);
    return map;
}

QJsonObject TilesetMapping::tileset(QJsonObject tileset) const
{
    for (const char *key : {"@passages", "@priorities", "@terrain_tags"})
    {
        QJsonObject table = tileset.value(QLatin1String(key)).toObject();
        const QJsonArray old_values = table.value("values").toArray();

        //autotiles as they are, new tiles without flags, entries behind the image stay behind it
        QVector<int> values(FIRST + new_count + qMax(0, int(old_values.count()) - FIRST - old_count()), 0);
        for (int id = 0; id < old_values.count(); id++)
            if (!this->is_deleted(id))
                values[this->id(id)] = old_values.at(id).toInt();

        QJsonArray new_values;
        for (int value : values) new_values.append(value);
        table.insert("x", int(values.count()));
        table.insert("y", 1);
        table.insert("z", 1);
        table.insert("values", new_values);
        tileset.insert(QLatin1String(key), table);
    }
    return tileset;
}

TilesetMapUse TilesetMapUse::of_map(int map_id, const QString &map_name, const QJsonObject &map, int tile_count)
{
    TilesetMapUse use;
    use.map_id = map_id;
    use.map_name = map_name;
    use.tileset_id = map.value("@tileset_id").toInt();
    use.cells.fill(0, tile_count);

    const QJsonArray values = map.value("@data").toObject().value("values").toArray();
    for (const QJsonValue &value : values)
    {
        int position = value.toInt() - TilesetMapping::FIRST;
        if (position >= 0 && position < tile_count) use.cells[position]++;
    }

    const QJsonObject events = map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
    {
        if (!it.value().isObject()) continue; //"RXClass"
        const QJsonObject event = it.value().toObject();
        const QJsonArray pages = event.value("@pages").toArray();
        for (int p = 0; p < pages.count(); p++)
        {
            int id = pages.at(p).toObject().value("@graphic").toObject().value("@tile_id").toInt();
            if (id >= TilesetMapping::FIRST)
                use.events.append({event.value("@id").toInt(), event.value("@name").toString(), p, id});
        }
    }
    std::sort(use.events.begin(), use.events.end(), [](const TilesetEventUse &a, const TilesetEventUse &b) {
        return a.event_id != b.event_id ? a.event_id < b.event_id : a.page < b.page; });
    return use;
}
