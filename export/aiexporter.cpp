#include "aiexporter.h"

#include "RXIO2/rpgmapcontroller.h"
#include "RXIO2/rpgdb.h"
#include "RXIO2/fileopener.h"

#include <QPainter>
#include <QFile>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>

static const int TILE = 32;
static const int MARGIN = 28; //space for the coordinate labels
static const int TILESET_ROWS_PER_PART = 32;

AIExporter::AIExporter(RPGMapController *mc)
{
    this->mc = mc;
    this->db = mc->getDB();
}

static bool write_file(QString path, QByteArray content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    bool ok = file.write(content) == content.size();
    file.close();
    return ok;
}

QString AIExporter::export_package(QString dir)
{
    if (!mc->current_map_is_valid()) return "No map is open.";
    QDir d(dir);
    if (!d.exists() && !d.mkpath(".")) return "Could not create " + dir;

    if (!write_file(d.filePath("map_ascii.txt"), this->passability_ascii().toUtf8()))
        return "Could not write map_ascii.txt";
    if (!write_file(d.filePath("context.json"), QJsonDocument(this->context()).toJson(QJsonDocument::Indented)))
        return "Could not write context.json";
    if (!write_file(d.filePath("README.md"), this->readme().toUtf8()))
        return "Could not write README.md";
    if (!this->render_map().save(d.filePath("map.png")))
        return "Could not write map.png";

    //big tilesets are split, AIs scale down very tall images until nothing can be recognized
    QImage tiles = this->tileset_image();
    int rows = tiles.height() / TILE;
    int parts = (rows + TILESET_ROWS_PER_PART - 1) / TILESET_ROWS_PER_PART;
    for (int part = 0; part < parts; part++)
    {
        QString name = parts == 1 ? QString("tileset.png") : QString("tileset_%1.png").arg(part + 1, 2, 10, QChar('0'));
        QImage img = this->render_tileset(tiles, part * TILESET_ROWS_PER_PART, qMin(TILESET_ROWS_PER_PART, rows - part * TILESET_ROWS_PER_PART));
        if (!img.save(d.filePath(name)))
            return "Could not write " + name;
    }

    return QString();
}

QImage AIExporter::event_graphic(QJsonObject event)
{
    QJsonObject graphic = event.value("@pages").toArray().at(0).toObject().value("@graphic").toObject();

    int tile_id = graphic.value("@tile_id").toInt();
    if (tile_id >= 384)
        return mc->get_tile_from_id(tile_id);

    QString name = graphic.value("@character_name").toString();
    if (name.isEmpty()) return QImage();
    QImage sheet = FileOpener(db->character_dir, name).get_image();
    if (sheet.isNull()) return QImage();

    //character sheets have 4 directions (rows) with 4 patterns (columns)
    int w = sheet.width() / 4;
    int h = sheet.height() / 4;
    int row = qBound(0, graphic.value("@direction").toInt(2) / 2 - 1, 3);
    int col = qBound(0, graphic.value("@pattern").toInt(), 3);
    return sheet.copy(col * w, row * h, w, h);
}

QImage AIExporter::render_map()
{
    int width = mc->get_width();
    int height = mc->get_height();

    QImage img(MARGIN + width * TILE, MARGIN + height * TILE, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    QPainter painter(&img);

    //tiles
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            QPoint target(MARGIN + x * TILE, MARGIN + y * TILE);
            painter.fillRect(target.x(), target.y(), TILE, TILE, Qt::black);
            for (int layer = 0; layer < 3; layer++)
                painter.drawImage(target, mc->get_tile_from_pos(QPoint(x, y), layer));
        }
    }

    //events (graphic of the first page, aligned to the bottom of the tile like in the game)
    QJsonObject events = mc->get_jsonvalue("@events").toObject();
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QImage graphic = this->event_graphic(event);
        if (graphic.isNull()) continue;
        int x = MARGIN + event.value("@x").toInt() * TILE + (TILE - graphic.width()) / 2;
        int y = MARGIN + (event.value("@y").toInt() + 1) * TILE - graphic.height();
        painter.save();
        painter.setClipRect(MARGIN, MARGIN, width * TILE, height * TILE);
        painter.drawImage(x, y, graphic);
        painter.restore();
    }

    //grid, every 5th line stronger
    for (int x = 0; x <= width; x++)
    {
        painter.setPen(QPen(QColor(0, 0, 0, x % 5 == 0 ? 160 : 60), 1));
        painter.drawLine(MARGIN + x * TILE, MARGIN, MARGIN + x * TILE, MARGIN + height * TILE);
    }
    for (int y = 0; y <= height; y++)
    {
        painter.setPen(QPen(QColor(0, 0, 0, y % 5 == 0 ? 160 : 60), 1));
        painter.drawLine(MARGIN, MARGIN + y * TILE, MARGIN + width * TILE, MARGIN + y * TILE);
    }

    //coordinates
    QFont font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    painter.setPen(Qt::black);
    for (int x = 0; x < width; x++)
        painter.drawText(QRect(MARGIN + x * TILE, 0, TILE, MARGIN), Qt::AlignCenter, QString::number(x));
    for (int y = 0; y < height; y++)
        painter.drawText(QRect(0, MARGIN + y * TILE, MARGIN - 2, TILE), Qt::AlignRight | Qt::AlignVCenter, QString::number(y));

    //event markers with id
    font.setBold(true);
    painter.setFont(font);
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QRect r(MARGIN + event.value("@x").toInt() * TILE, MARGIN + event.value("@y").toInt() * TILE, TILE, TILE);
        painter.setPen(QPen(QColor(255, 0, 255), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(r.adjusted(1, 1, -1, -1));

        QString label = "E" + QString::number(event.value("@id").toInt());
        QRect label_rect(r.x() + 2, r.y() + 2, painter.fontMetrics().horizontalAdvance(label) + 4, 13);
        painter.fillRect(label_rect, QColor(255, 0, 255));
        painter.setPen(Qt::white);
        painter.drawText(label_rect, Qt::AlignCenter, label);
    }

    painter.end();
    return img;
}

QImage AIExporter::tileset_image()
{
    QJsonObject tileset = db->get_tileset_by_id(mc->get_jsonvalue("@tileset_id").toInt());
    return FileOpener(db->tileset_dir, tileset.value("@tileset_name").toString()).get_image();
}

QImage AIExporter::render_tileset(QImage tiles, int first_row, int rows)
{
    const int label_width = 40;
    QImage img(label_width + 8 * TILE, MARGIN + rows * TILE, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    QPainter painter(&img);
    painter.fillRect(label_width, MARGIN, 8 * TILE, rows * TILE, QColor(0x8a, 0x16, 0xa0)); //transparent areas visible
    painter.drawImage(label_width, MARGIN, tiles, 0, first_row * TILE, 8 * TILE, rows * TILE);

    for (int x = 0; x <= 8; x++)
    {
        painter.setPen(QPen(QColor(0, 0, 0, 80), 1));
        painter.drawLine(label_width + x * TILE, MARGIN, label_width + x * TILE, MARGIN + rows * TILE);
    }
    for (int y = 0; y <= rows; y++)
    {
        painter.setPen(QPen(QColor(0, 0, 0, 80), 1));
        painter.drawLine(label_width, MARGIN + y * TILE, label_width + 8 * TILE, MARGIN + y * TILE);
    }

    QFont font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    painter.setPen(Qt::black);
    for (int x = 0; x < 8; x++)
        painter.drawText(QRect(label_width + x * TILE, 0, TILE, MARGIN), Qt::AlignCenter, "+" + QString::number(x));
    //label = id of the first tile in this row
    for (int y = 0; y < rows; y++)
        painter.drawText(QRect(0, MARGIN + y * TILE, label_width - 3, TILE), Qt::AlignRight | Qt::AlignVCenter, QString::number(384 + 8 * (first_row + y)));

    painter.end();
    return img;
}

//same rules as Game_Map#passable? of RPG Maker XP (from the top layer down)
bool AIExporter::is_passable(int x, int y, bool *partial)
{
    QJsonObject tileset = db->get_tileset_by_id(mc->get_jsonvalue("@tileset_id").toInt());
    QJsonArray passages = tileset.value("@passages").toObject().value("values").toArray();
    QJsonArray priorities = tileset.value("@priorities").toObject().value("values").toArray();
    QJsonArray data = mc->get_jsonvalue("@data").toObject().value("values").toArray();

    *partial = false;
    for (int layer = 2; layer >= 0; layer--)
    {
        int tile_id = data.at(mc->array_position(QPoint(x, y), layer)).toInt();
        int passage = passages.at(tile_id).toInt();
        if ((passage & 0x0f) == 0x0f)
            return false;
        if (passage & 0x0f)
            *partial = true; //blocked only in some directions
        if (priorities.at(tile_id).toInt() == 0)
            return true;
    }
    return true;
}

QString AIExporter::passability_ascii()
{
    int width = mc->get_width();
    int height = mc->get_height();

    QStringList grid;
    for (int y = 0; y < height; y++)
    {
        QString row;
        for (int x = 0; x < width; x++)
        {
            bool partial;
            bool passable = this->is_passable(x, y, &partial);
            row += !passable ? '#' : (partial ? '+' : '.');
        }
        grid.append(row);
    }

    QJsonObject events = mc->get_jsonvalue("@events").toObject();
    QList<int> ids; //keys are sorted as strings (10 before 2)
    for (const QString &key : events.keys())
        if (key != "RXClass") ids.append(key.toInt());
    std::sort(ids.begin(), ids.end());

    QStringList event_list;
    for (int id : ids)
    {
        QJsonObject event = events.value(QString::number(id)).toObject();
        int x = event.value("@x").toInt();
        int y = event.value("@y").toInt();
        if (y >= 0 && y < grid.count() && x >= 0 && x < width)
            grid[y][x] = 'E';
        event_list.append(QString("E%1 at (%2,%3): %4").arg(event.value("@id").toInt()).arg(x).arg(y).arg(event.value("@name").toString()));
    }

    QString out;
    out += "Passability of the map (x = column, y = row, (0,0) is top left)\n";
    out += "#  blocked\n.  walkable\n+  walkable, but blocked in some directions (e.g. fences, ledges)\nE  event\n\n";

    //column header: tens and ones
    QString tens = "     ", ones = "     ";
    for (int x = 0; x < width; x++)
    {
        tens += (x % 10 == 0) ? QString::number((x / 10) % 10) : " ";
        ones += QString::number(x % 10);
    }
    out += tens + "\n" + ones + "\n";
    for (int y = 0; y < height; y++)
        out += QString("%1  ").arg(y, 3) + grid.at(y) + "\n";

    out += "\nEvents:\n" + (event_list.isEmpty() ? QString("(none)") : event_list.join("\n")) + "\n";
    return out;
}

//id -> name for all entries with a name
static QJsonObject names_of(RPGDB *db, int type)
{
    QJsonObject obj;
    for (int i = 1; i < db->get_object_count(type); i++)
    {
        QString name = db->get_object_name(type, i);
        if (!name.isEmpty())
            obj.insert(QString::number(i), name);
    }
    return obj;
}

static QJsonObject names_of_array(QJsonArray array)
{
    QJsonObject obj;
    for (int i = 1; i < array.count(); i++)
        if (!array.at(i).toString().isEmpty())
            obj.insert(QString::number(i), array.at(i).toString());
    return obj;
}

QJsonObject AIExporter::context()
{
    QJsonObject ctx;
    ctx.insert("switches", names_of_array(db->get_switch_names()));
    ctx.insert("variables", names_of_array(db->get_variable_names()));
    ctx.insert("elements", names_of_array(db->get_system().value("@elements").toArray()));
    ctx.insert("actors", names_of(db, RPGDB::ACTORS));
    ctx.insert("classes", names_of(db, RPGDB::CLASSES));
    ctx.insert("skills", names_of(db, RPGDB::SKILLS));
    ctx.insert("items", names_of(db, RPGDB::ITEMS));
    ctx.insert("weapons", names_of(db, RPGDB::WEAPONS));
    ctx.insert("armors", names_of(db, RPGDB::ARMORS));
    ctx.insert("enemies", names_of(db, RPGDB::ENEMIES));
    ctx.insert("troops", names_of(db, RPGDB::TROOPS));
    ctx.insert("states", names_of(db, RPGDB::STATES));
    ctx.insert("animations", names_of(db, RPGDB::ANIMATIONS));
    ctx.insert("common_events", names_of(db, RPGDB::COMMONEVENTS));
    ctx.insert("tilesets", names_of(db, RPGDB::TILESETS));

    //maps with their parent, useful for transfer player commands
    QJsonObject maps;
    QJsonObject mapinfos = db->get_mapinfos()->object();
    for (auto it = mapinfos.begin(); it != mapinfos.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject info = it.value().toObject();
        QJsonObject map;
        map.insert("name", info.value("@name").toString());
        map.insert("parent_id", info.value("@parent_id").toInt());
        QJsonDocument *file = db->get_mapfile_by_id(it.key().toInt());
        if (file != nullptr)
        {
            map.insert("width", file->object().value("@width").toInt());
            map.insert("height", file->object().value("@height").toInt());
        }
        maps.insert(it.key(), map);
    }
    ctx.insert("maps", maps);
    return ctx;
}

QString AIExporter::readme()
{
    int id = mc->get_current_map_id();
    QString map_name = db->get_mapinfos()->object().value(QString::number(id)).toObject().value("@name").toString();
    QJsonObject tileset = db->get_tileset_by_id(mc->get_jsonvalue("@tileset_id").toInt());

    QString s;
    s += QString("# RPG Maker XP map %1: \"%2\"\n\n").arg(id).arg(map_name);
    s += QString("Size: %1 x %2 tiles, tileset %3 \"%4\".\n\n")
            .arg(mc->get_width()).arg(mc->get_height())
            .arg(mc->get_jsonvalue("@tileset_id").toInt()).arg(tileset.value("@name").toString());
    s += R"(This package was exported by the YaRXP editor so that you can understand and modify the map.

## Files

- `map.json` - the map data without events (tiles, size, tileset, music, encounters, ...).
- `events/EV001.json`, `events/EV002.json`, ... - one file per event.
- `map.png` - rendered map. Coordinates are written at the top (x) and left (y), (0,0) is top left.
  Magenta boxes labelled `E<id>` are events.
- `map_ascii.txt` - passability as text: `#` blocked, `.` walkable, `+` partially blocked, `E` event.
  Use this to place NPCs, paths and transfers on walkable tiles.
- `tileset.png` (or `tileset_01.png`, `tileset_02.png`, ... for big tilesets) - the tileset.
  The number left of each row is the id of its first tile,
  the column offset (+0 .. +7) is written on top: id = 384 + 8 * row + column.
- `context.json` - names of switches, variables, items, actors, common events, maps, ... (id -> name).
  Use these ids in event commands and reuse existing switches/variables where it makes sense.

## map.json

- `@data.layers[layer][y]` is a string of `width` tile ids separated by spaces (3 layers, 0 = bottom).
  0 = empty, 48-383 = autotiles (48 ids per autotile, the editor fixes the autotile shape on paint),
  384+ = tileset tiles (see tileset.png). (If `@data.values` is used instead, it is one flat array,
  index = x + y * width + layer * width * height.)
- Do not add an `@events` key here, events live in the `events` folder.

## events/

- Each file contains one event. The event id is `@id` inside the file (the file name is only for
  orientation, use `EV<id with 3 digits>.json` for new files).
- New event: create a new file with an unused `@id`. Delete an event: delete its file.
- `@x`/`@y` must be inside the map, at most one event per tile.
- Each event has `@name` and `@pages`; each page has `@condition`, `@graphic`, `@trigger`
  (0 action button, 1 player touch, 2 event touch, 3 autorun, 4 parallel) and `@list`, the command list.
  Missing fields of a page are filled with defaults on import.
- A command is `{"@code": c, "@indent": i, "@parameters": [...]}`. `@indent` is the nesting depth
  inside conditional branches / choices / loops. The list must end with `{"@code": 0, "@indent": 0}`.
  Frequent codes: 101 show text (first line, `[text]`), 401 further text lines, 102 show choices,
  402 when [choice n], 404 branch end, 111 conditional branch, 411 else, 412 branch end,
  121 control switches `[from, to, 0=on/1=off]`, 122 control variables, 123 control self switch,
  201 transfer player `[0, map_id, x, y, direction, fade]`, 209 set move route, 210 wait for move,
  106 wait `[frames]`, 117 call common event `[id]`, 355 script (655 further lines), 108 comment.
  Copy the structure of existing events when in doubt.

## How to make changes

The editor watches this folder: edit `map.json` and the files in `events/` directly and save them.
Every change is imported automatically (keep the files valid JSON). Afterwards `map.png` and
`map_ascii.txt` are regenerated, look at them to check your result.
Do not add keys that do not start with `@` (except `RXClass`); they are ignored on import.
This folder is temporary: it is deleted when the editor stops watching.
)";
    return s;
}
