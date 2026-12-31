#include "rpgmapcontroller.h"
#include "rpgdb.h"
#include "autotileset.h"

#include "fileopener.h"

#include <QPainter>

RPGMapController::RPGMapController(QObject *parent)
    : QObject{parent}
{

}

void RPGMapController::setMap(int id, bool load_images)
{
    QJsonDocument *doc;
    this->current_map_id = id;
    if ( (doc = db->get_mapfile_by_id(id)) != 0)
    {
        this->doc = doc;
        QJsonObject tileset = this->db->get_tileset_by_id(this->get_jsonvalue("@tileset_id").toInt());
        if (load_images)
        {
            //premultiplied: the format QPainter draws fastest (a palette PNG would
            //be converted again for every tile)
            this->tileset_image = FileOpener(db->tileset_dir,tileset.value("@tileset_name").toString()).get_image();
            if (!this->tileset_image.isNull())
                this->tileset_image.convertTo(QImage::Format_ARGB32_Premultiplied);

            QJsonArray autotile_names = tileset.value("@autotile_names").toArray();
            for (int i = 0; i < 7; i++)
            {
                this->autotiles[i] = Autotileset(FileOpener(db->autotiles_dir, autotile_names.at(i).toString()).get_image()).get_full_tileset();
                if (!this->autotiles[i].isNull())
                    this->autotiles[i].convertTo(QImage::Format_ARGB32_Premultiplied);
            }
        }
    }
    else
    {
        //file does not exist
        db->create_mapfile_with_id(id);
        this->doc = db->get_mapfile_by_id(id);
        //create this file automatically if it does not exist
    }
}

int RPGMapController::get_autotile_nn(QPoint pos, int layer)
{
    if (doc == 0) return 0;
    return this->autotile_nn(this->get_jsonvalue("@data").toObject().value("values").toArray(), pos, layer, this->get_width(), this->get_height());
}

//which of the 8 neighbours are the same autotile (outside of the map counts as same)
int RPGMapController::autotile_nn(const QJsonArray &data, QPoint pos, int layer, int width, int height)
{
    if (this->tileset_image.isNull()) return 0;
    auto at = [&](int x, int y) { return data.at(x + y * width + width * height * layer).toInt(); };
    int id = at(pos.x(), pos.y());

    if (id >= 384) return 0;
    int autotile_id = id/48;
    int x = pos.x();
    int y = pos.y();

    int res = 0;

    if (x == 0 || y == 0 || at(x-1, y-1)/48 == autotile_id)
        res |= 0x01;

    if (x == width-1 || y == 0 || at(x+1, y-1)/48 == autotile_id)
        res |= 0x02;

    if (x == width-1 || y == height-1 || at(x+1, y+1)/48 == autotile_id)
        res |= 0x04;

    if (x == 0 || y == height-1 || at(x-1, y+1)/48 == autotile_id)
        res |= 0x08;

    if (x == 0 || at(x-1, y)/48 == autotile_id)
        res |= 0x10;

    if (y == 0 || at(x, y-1)/48 == autotile_id)
        res |= 0x20;

    if (x == width-1 || at(x+1, y)/48 == autotile_id)
        res |= 0x40;

    if (y == height-1 || at(x, y+1)/48 == autotile_id)
        res |= 0x80;

    return res;
}

QImage RPGMapController::get_tile_from_pos(QPoint pos, int layer)
{
    if (doc == 0 || this->tileset_image.isNull()) return QImage();
    QJsonArray data = this->get_jsonvalue("@data").toObject().value("values").toArray();
    int id = data.at(this->array_position(pos,layer)).toInt();
    return this->get_tile_from_id(id);
}

QImage RPGMapController::get_tile_from_id(int id)
{
    if (id < 48)
        return QImage(); //empty tile (ids 1-47 are not used)
    if (id < 0x0180)
    {
        //autotiles
        int autotileset_num = id / 48 - 1;
        int autotile_num = id % 48;
        return QImage(autotiles[autotileset_num].copy((autotile_num % 8)*32, (autotile_num / 8)*32,32,32));
    }
    //else

    id -= 0x0180; //remove offset
    int x = id % 8;
    int y = id / 8;

    if (x < 0 || y < 0 || this->tileset_image.isNull())
        return QImage();
    return this->tileset_image.copy(32*x, 32*y, 32, 32);
}

bool RPGMapController::paint_data(QJsonArray *values, int *width, int *height)
{
    if (doc == 0 || this->tileset_image.isNull()) return false;
    const QJsonObject map = doc->object();
    *width = map.value(QLatin1String("@width")).toInt();
    *height = map.value(QLatin1String("@height")).toInt();
    *values = map.value(QLatin1String("@data")).toObject().value(QLatin1String("values")).toArray();
    return true;
}

void RPGMapController::draw_tile(QPainter *painter, int id) const
{
    if (id < 48)
        return; //empty tile (ids 1-47 are not used)
    if (id < 0x0180)
    {
        int n = id % 48;
        painter->drawImage(QPoint(0, 0), this->autotiles[id / 48 - 1], QRect((n % 8) * 32, (n / 8) * 32, 32, 32));
        return;
    }
    id -= 0x0180;
    painter->drawImage(QPoint(0, 0), this->tileset_image, QRect(32 * (id % 8), 32 * (id / 8), 32, 32));
}

QSet<int> RPGMapController::event_tiles()
{
    QSet<int> result;
    if (doc == 0) return result;
    const QJsonObject events = this->get_jsonvalue("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
    {
        if (!it.value().isObject()) continue; //"RXClass"
        const QJsonObject event = it.value().toObject();
        result.insert(event.value(QLatin1String("@x")).toInt() + event.value(QLatin1String("@y")).toInt() * 65536);
    }
    return result;
}

QPoint RPGMapController::party_start()
{
    if (db == nullptr || current_map_id <= 0 || db->get_start_map_id() != current_map_id)
        return QPoint(-1, -1);
    return db->get_start_pos();
}

QJsonObject RPGMapController::event_on_pos(QPoint pos)
{
    if (doc == 0) return QJsonObject();
    QJsonObject events = this->get_jsonvalue("@events").toObject();
    foreach (const QString &key, events.keys())
    {
        QJsonObject obj = events.value(key).toObject();
        if (obj.value("@x").toInt() == pos.x() && obj.value("@y").toInt() == pos.y())
            return obj;
    }

    return QJsonObject();
}

QJsonObject RPGMapController::event_by_id(int id)
{
    if (doc == 0) return QJsonObject();
    return this->get_jsonvalue("@events").toObject().value(QString::number(id)).toObject();
}

void RPGMapController::set_event_by_id(int id, QJsonObject event)
{
    if (doc == 0) return;
    QJsonObject map_object = this->doc->object();
    QJsonObject events = map_object.value("@events").toObject();
    events.insert(QString::number(id), event);
    map_object.insert("@events", events);
    doc->setObject(map_object);
}

void RPGMapController::remove_event_by_id(int id)
{
        if (doc == 0) return;
        QJsonObject map_object = this->doc->object();
        QJsonObject events = map_object.value("@events").toObject();
        events.remove(QString::number(id));
        map_object.insert("@events", events);
        doc->setObject(map_object);
}

int RPGMapController::get_next_event_id()
{
    QJsonObject events = this->get_jsonvalue("@events").toObject();
    for (int i = 1; i < this->get_height()*this->get_width(); i++)
    {
        if (!events.contains(QString::number(i)))
            return i;
    }

    return -1;
}

bool RPGMapController::move_event(QPoint from, QPoint to)
{
    QJsonObject event_on_from_pos = this->event_on_pos(from);
    QJsonObject event_on_to_pos = this->event_on_pos(to);
    if (!event_on_from_pos.contains("RXClass") || event_on_to_pos.contains("RXClass")) //from pos should contain event, to pos should not
        return false;

    int id = event_on_from_pos.value("@id").toInt();
    event_on_from_pos.insert("@x", to.x());
    event_on_from_pos.insert("@y", to.y());
    this->set_event_by_id(id, event_on_from_pos);
    return true;
}

QList<int> RPGMapController::get_elements_in_rectangle(QRect rect, int fromlayer, int tolayer)
{
    if (doc == 0) return QList<int>();
    QJsonArray values = this->doc->object().value("@data").toObject().value("values").toArray();
    QList<int> result;
    result.append(rect.width());
    result.append(rect.height());

    for (int l = fromlayer; l <= tolayer; l++)
    {
        for (int y = rect.topLeft().y(); y <= rect.bottomRight().y(); y++)
        {
            for (int x = rect.topLeft().x(); x <= rect.bottomRight().x(); x++)
            {
                int pos = array_position(QPoint(x,y),l);
                if (pos < values.count())
                    result.append(values[pos].toInt());
            }
        }
    }

    return result;
}

void RPGMapController::delete_elements_in_rectangle(QRect rect, int fromlayer, int tolayer)
{
    if (doc == 0) return;
    QJsonArray values = this->doc->object().value("@data").toObject().value("values").toArray();

    for (int l = fromlayer; l <= tolayer; l++)
    {
        for (int y = rect.topLeft().y(); y <= rect.bottomRight().y(); y++)
        {
            for (int x = rect.topLeft().x(); x <= rect.bottomRight().x(); x++)
            {
                int pos = array_position(QPoint(x,y),l);
                if (pos < values.count())
                    values[pos] = 0;
            }
        }
    }

    QJsonObject obj = this->doc->object();
    QJsonObject data_obj = this->doc->object().value("@data").toObject();
    data_obj.insert("values", values);
    obj.insert("@data", data_obj);
    this->doc->setObject(obj);
}

void RPGMapController::put_elements_from_list(QPoint pos, QPoint rel_pos, QList<int> list, int fromlayer, int tolayer)
{
    if (doc == 0) return;
    if (list.length() <= 2) return;

    int width = list.at(0);
    int height = list.at(1);
    int xr = rel_pos.x();
    int yr = rel_pos.y();
    int map_width = this->get_width();
    int map_height = this->get_height();
    if (width <= 0 || height <= 0) return;

    //the tile data is taken out of the map while it changes: it is only copied
    //if something else shares it (an undo step), not for every step of a stroke
    QJsonObject obj = this->doc->object();
    this->doc->setObject(QJsonObject());
    QJsonObject data_obj = obj.take("@data").toObject();
    QJsonArray values = data_obj.take("values").toArray();
    auto index = [&](QPoint p, int l) { return p.x() + p.y() * map_width + map_width * map_height * l; };

    for (int l = fromlayer; l <= tolayer; l++)
    {
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                QPoint pos_on_map = pos + QPoint(x,y);
                if (pos_on_map.x() >= map_width || pos_on_map.x() < 0) continue;
                if (pos_on_map.y() >= map_height || pos_on_map.y() < 0) continue;
                int pos_in_array = index(pos_on_map,l);

                //thx to MW
                int xe = (x+xr)%width;
                int ye = (y+yr)%height;
                if (xe < 0) xe += width;
                if (ye < 0) ye += height;

                int element = 2 + xe + width*ye + width*height*(l-fromlayer);
                if (pos_in_array < values.count() && element < list.count())
                    values[pos_in_array] = list.at(element);
            }
        }
    }

    //fix autotiles
    //(the corrections keep the kind of an autotile, so the order does not matter)
    for (int l = fromlayer; l <= tolayer; l++)
    {
        for (int y = -1; y <= height; y++)
        {
            for (int x = -1; x <= width; x++)
            {
                QPoint pos_on_map = pos + QPoint(x,y);
                if (pos_on_map.x() >= map_width || pos_on_map.x() < 0) continue;
                if (pos_on_map.y() >= map_height || pos_on_map.y() < 0) continue;
                int pos_in_array = index(pos_on_map,l);
                if (pos_in_array >= values.count()) continue;

                int id = values.at(pos_in_array).toInt();
                if (id >= 48 && id < 384)
                {
                    int autotile_correction = Autotileset::get_id_by_neighbourhood(this->autotile_nn(values, pos_on_map, l, map_width, map_height));
                    values[pos_in_array] = id/48 * 48 + autotile_correction;
                }
            }
        }
    }

    data_obj.insert("values", values);
    obj.insert("@data", data_obj);
    this->doc->setObject(obj);
}

bool RPGMapController::flood_fill(QPoint pos, QList<int> brush, int layer)
{
    if (doc == 0 || brush.length() <= 2) return false;
    int w = this->get_width();
    int h = this->get_height();
    int bw = brush.at(0);
    int bh = brush.at(1);
    if (pos.x() < 0 || pos.y() < 0 || pos.x() >= w || pos.y() >= h) return false;
    if (bw <= 0 || bh <= 0 || brush.length() < 2 + bw * bh) return false;

    QJsonObject obj = this->doc->object();
    QJsonObject data_obj = obj.value("@data").toObject();
    QJsonArray values = data_obj.value("values").toArray();
    int base = w * h * layer;
    if (layer < 0 || base + w * h > values.count()) return false;

    //autotiles by their kind (all shapes), other tiles by id
    auto kind = [](int id) { return (id >= 48 && id < 384) ? -1 - id / 48 : id; };
    int target = kind(values.at(base + pos.x() + pos.y() * w).toInt());
    bool same = true;
    for (int i = 0; i < bw * bh; i++)
        same = same && kind(brush.at(2 + i)) == target;
    if (same) return false;

    //the area: neighbours left, right, up, down of the same kind
    QVector<bool> in_area(w * h, false);
    QVector<int> todo = { pos.x() + pos.y() * w };
    QVector<int> area;
    in_area[todo.first()] = true;
    while (!todo.isEmpty())
    {
        int i = todo.takeLast();
        area.append(i);
        int x = i % w;
        int y = i / w;
        const QPoint next[4] = { QPoint(x-1,y), QPoint(x+1,y), QPoint(x,y-1), QPoint(x,y+1) };
        for (const QPoint &n : next)
        {
            if (n.x() < 0 || n.y() < 0 || n.x() >= w || n.y() >= h) continue;
            int j = n.x() + n.y() * w;
            if (in_area[j] || kind(values.at(base + j).toInt()) != target) continue;
            in_area[j] = true;
            todo.append(j);
        }
    }

    //the brush, repeated from the clicked tile
    for (int i : area)
    {
        int bx = ((i % w - pos.x()) % bw + bw) % bw;
        int by = ((i / w - pos.y()) % bh + bh) % bh;
        values[base + i] = brush.at(2 + bx + by * bw);
    }

    //autotiles in the area and next to it
    QVector<bool> fix(w * h, false);
    for (int i : area)
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
            {
                int x = i % w + dx;
                int y = i / w + dy;
                if (x >= 0 && y >= 0 && x < w && y < h)
                    fix[x + y * w] = true;
            }
    for (int i = 0; i < w * h; i++)
    {
        if (!fix.at(i)) continue;
        int id = values.at(base + i).toInt();
        if (id >= 48 && id < 384)
            values[base + i] = id / 48 * 48 + Autotileset::get_id_by_neighbourhood(this->autotile_nn(values, QPoint(i % w, i / w), layer, w, h));
    }

    data_obj.insert("values", values);
    obj.insert("@data", data_obj);
    this->doc->setObject(obj);
    return true;
}

void RPGMapController::shift_map(int xtiles, int ytiles)
{
    if (doc == 0 || this->get_width() <= 0 || this->get_height() <= 0) return;
    xtiles = xtiles % this->get_width();
    ytiles = ytiles % this->get_height();

    QJsonObject events = this->get_jsonvalue("@events").toObject();
    foreach (const QString &key, events.keys())
    {
        if (key == "RXClass") continue;
        QJsonObject event = events.value(key).toObject();
        if (xtiles != 0)
        {
            int new_width = event.value("@x").toInt() + xtiles;
            if (new_width < 0) new_width += this->get_width();
            event.insert("@x", new_width % this->get_width());
        }

        if (ytiles != 0)
        {
            int new_height = event.value("@y").toInt() + ytiles;
            if (new_height < 0) new_height += this->get_height();
            event.insert("@y", new_height % this->get_height());
        }

        this->set_event_by_id(event.value("@id").toInt(), event);
    }


    //content moves by (xtiles,ytiles), what leaves the map on one side enters it on the other side
    const int width = this->get_width();
    const int height = this->get_height();
    QJsonArray old_values = this->doc->object().value("@data").toObject().value("values").toArray();
    QJsonArray values = old_values;
    for (int layer = 0; layer <= 2; layer++)
    {
        for (int y = 0; y < height; y++)
        {
            int old_y = ((y - ytiles) % height + height) % height;
            for (int x = 0; x < width; x++)
            {
                int old_x = ((x - xtiles) % width + width) % width;
                int new_pos = array_position(QPoint(x,y),layer);
                int old_pos = array_position(QPoint(old_x,old_y),layer);
                if (new_pos < values.count() && old_pos < old_values.count())
                    values[new_pos] = old_values.at(old_pos);
            }
        }
    }
    QJsonObject obj = this->doc->object();
    QJsonObject data_obj = this->doc->object().value("@data").toObject();
    data_obj.insert("values", values);
    obj.insert("@data", data_obj);
    this->doc->setObject(obj);
}

void RPGMapController::set_size(int xtiles, int ytiles)
{
    if (doc == 0 || xtiles <= 0 || ytiles <= 0) return;

    QJsonObject events = this->get_jsonvalue("@events").toObject();
    foreach (const QString &key, events.keys())
    {
        QJsonObject event = events.value(key).toObject();
        if (event.value("@x").toInt() >= xtiles || event.value("@y").toInt() >= ytiles)
            this->remove_event_by_id(event.value("@id").toInt());
    }



    //one pass over the data: the tiles keep their x and y, new tiles are empty
    //(inserting and removing the values one by one was quadratic in the map size)
    QJsonObject obj = this->doc->object();
    QJsonObject data_obj = obj.value("@data").toObject();
    const int width = obj.value("@width").toInt();
    const int height = obj.value("@height").toInt();
    const int layers = data_obj.contains("z") ? data_obj.value("z").toInt() : 3;
    const QJsonArray old_values = data_obj.take("values").toArray();
    QJsonArray values;
    for (int layer = 0; layer < layers; layer++)
        for (int y = 0; y < ytiles; y++)
            for (int x = 0; x < xtiles; x++)
                values.append((x < width && y < height) ? old_values.at(x + y * width + layer * width * height).toInt() : 0);

    data_obj.insert("values", values);
    data_obj.insert("x", xtiles);
    data_obj.insert("y", ytiles);
    obj.insert("@data", data_obj);
    obj.insert("@width", xtiles);
    obj.insert("@height", ytiles);
    this->doc->setObject(obj);
}

void RPGMapController::resize(int left, int top, int right, int bottom)
{
    if (doc == 0) return;
    QJsonObject obj = this->doc->object();
    QJsonObject data_obj = obj.value("@data").toObject();
    const int width = obj.value("@width").toInt();
    const int height = obj.value("@height").toInt();
    const int new_width = width + left + right;
    const int new_height = height + top + bottom;
    if (width <= 0 || height <= 0 || new_width <= 0 || new_height <= 0) return;

    //one pass over the data, new tiles are empty
    const int layers = data_obj.contains("z") ? data_obj.value("z").toInt() : 3;
    const QJsonArray old_values = data_obj.take("values").toArray();
    QJsonArray values;
    for (int layer = 0; layer < layers; layer++)
        for (int y = 0; y < new_height; y++)
            for (int x = 0; x < new_width; x++)
            {
                const int old_x = x - left;
                const int old_y = y - top;
                const bool inside = old_x >= 0 && old_y >= 0 && old_x < width && old_y < height;
                values.append(inside ? old_values.at(old_x + old_y * width + layer * width * height).toInt() : 0);
            }

    QJsonObject events = obj.value("@events").toObject();
    const QStringList keys = events.keys();
    for (const QString &key : keys)
    {
        if (!events.value(key).isObject()) continue;
        QJsonObject event = events.value(key).toObject();
        const int x = event.value("@x").toInt() + left;
        const int y = event.value("@y").toInt() + top;
        if (x < 0 || y < 0 || x >= new_width || y >= new_height)
        {
            events.remove(key);
            continue;
        }
        event.insert("@x", x);
        event.insert("@y", y);
        events.insert(key, event);
    }

    data_obj.insert("values", values);
    data_obj.insert("x", new_width);
    data_obj.insert("y", new_height);
    obj.insert("@data", data_obj);
    obj.insert("@events", events);
    obj.insert("@width", new_width);
    obj.insert("@height", new_height);
    this->doc->setObject(obj);
}

int RPGMapController::get_height()
{
    return this->get_jsonvalue("@height").toInt();
}

int RPGMapController::get_width()
{
    return this->get_jsonvalue("@width").toInt();
}

QJsonValue RPGMapController::get_jsonvalue(QString key)
{
    if (doc == 0) return -1;
    return this->doc->object().value(key);
}

void RPGMapController::set_jsonvalue(QString key, QJsonValue value)
{
    if (doc == 0) return;
    QJsonObject map_object = this->doc->object();
    map_object.insert(key, value);
    doc->setObject(map_object);
}

