#include "godotexporter.h"
#include "pbsparser.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/autotileset.h"
#include "RXIO2/fileopener.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QPainter>
#include <QRegularExpression>
#include <QtEndian>
#include <algorithm>

static const int TILE = 32;
//A tileset image is cut into blocks of this many rows, placed side by side: the images of
//RPG Maker XP are 8 tiles wide and can be very tall (Essentials "Outside": 16064 pixels),
//taller than the textures of many graphics cards. Tile (x, y) of the tileset is at
//(x + 8 * (y / BLOCK), y % BLOCK) in the exported image. character.gd has the same number.
static const int TILESET_BLOCK_ROWS = 64;
//RPG Maker XP changes the autotile frame every 16 frames at 40 fps
static const double AUTOTILE_FRAME_SECONDS = 0.4;

GodotExporter::GodotExporter(RPGDB *db, Options options) : db(db), opt(options)
{
    this->opt.target = QDir::cleanPath(this->opt.target);
}

QString GodotExporter::abs(QString rel_path)
{
    return QDir(this->opt.target).filePath(rel_path);
}

void GodotExporter::warn(QString message)
{
    this->warnings++;
    if (this->log) this->log("Warning: " + message);
}

void GodotExporter::step()
{
    this->done++;
    if (this->progress) this->progress(this->done, this->total);
}

bool GodotExporter::write_file(QString rel_path, QByteArray content)
{
    QString path = this->abs(rel_path);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    //unchanged files are not written again, so Godot does not reimport them
    if (file.exists() && file.size() == content.size() && file.open(QIODevice::ReadOnly))
    {
        bool same = file.readAll() == content;
        file.close();
        if (same) return true;
    }
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size())
    {
        warn("Could not write " + rel_path);
        return false;
    }
    file.close();
    return true;
}

bool GodotExporter::write_json(QString rel_path, QJsonValue value)
{
    QJsonDocument doc = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    return this->write_file(rel_path, doc.toJson(QJsonDocument::Compact));
}

static QString quoted(QString s)
{
    s.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n");
    return "\"" + s + "\"";
}

QString GodotExporter::game_title(QString project_dir)
{
    QDir dir(project_dir);
    for (const QString &name : dir.entryList(QDir::Files))
    {
        if (name.compare("Game.ini", Qt::CaseInsensitive) != 0) continue;
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly)) break;
        QByteArray content = file.readAll();
        QString text = QString::fromUtf8(content);
        if (text.toUtf8() != content) text = QString::fromLatin1(content);
        bool in_game = false;
        for (QString line : text.split(QRegularExpression("\\r?\\n")))
        {
            line = line.trimmed();
            if (line.startsWith('['))
                in_game = line.compare("[Game]", Qt::CaseInsensitive) == 0;
            else if (in_game && line.section('=', 0, 0).trimmed().compare("Title", Qt::CaseInsensitive) == 0)
                return line.section('=', 1).trimmed();
        }
    }
    return QString();
}


// ---------------------------------------------------------------------------
// main

bool GodotExporter::run()
{
    if (this->opt.target.isEmpty())
    {
        if (this->log) this->log("Error: no target folder.");
        return false;
    }
    if (QDir(this->opt.target).absolutePath() == QDir(this->db->project_dir).absolutePath())
    {
        if (this->log) this->log("Error: the target folder must not be the RPG Maker project.");
        return false;
    }
    if (!QDir().mkpath(this->opt.target))
    {
        if (this->log) this->log("Error: could not create " + QDir::toNativeSeparators(this->opt.target));
        return false;
    }

    int map_count = 0;
    QJsonObject mapinfos = this->db->get_mapinfos()->object();
    for (auto it = mapinfos.begin(); it != mapinfos.end(); ++it)
        if (it.key() != "RXClass") map_count++;
    this->total = 6 + (this->opt.maps ? map_count : 0);
    this->done = 0;

    this->index_assets();

    if (this->opt.scripts)
    {
        if (this->log) this->log("Writing runtime scripts (yarxp/) ...");
        if (!this->write_scripts()) return false;
    }
    if (!this->write_project_file()) return false;
    step();

    if (this->opt.graphics)
    {
        if (this->log) this->log("Copying Graphics and Fonts ...");
        this->copy_folder("Graphics", {});
        this->copy_folder("Fonts", {});
    }
    step();
    if (this->opt.audio)
    {
        if (this->log) this->log("Copying Audio (MIDI is skipped, Godot cannot play it) ...");
        this->copy_folder("Audio", {".mid", ".midi"});
    }
    step();

    if (this->opt.pbs)
    {
        if (this->log) this->log("Converting PBS files ...");
        this->export_pbs();
    }
    step();

    if (this->opt.maps)
    {
        if (this->log) this->log("Exporting maps and tilesets ...");
        if (!this->export_maps()) return false;
    }
    this->write_system();
    this->write_common_events();
    step();

    //asset index for the runtime (case-insensitive lookups)
    QJsonObject index;
    for (auto it = this->assets.begin(); it != this->assets.end(); ++it)
        index.insert(it.key(), it.value());
    this->write_json("data/assets.json", index);
    step();

    if (this->log)
        this->log(QString("Done (%1 warnings). Open %2 in Godot 4.7 and press F5.")
                  .arg(this->warnings).arg(QDir::toNativeSeparators(this->abs("project.godot"))));
    return true;
}


// ---------------------------------------------------------------------------
// project, scripts, assets

bool GodotExporter::write_scripts()
{
    QDirIterator it(":/godot/template/yarxp", QDir::Files, QDirIterator::Subdirectories);
    int count = 0;
    while (it.hasNext())
    {
        QString path = it.next();
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        QString rel = "yarxp/" + path.mid(QString(":/godot/template/yarxp/").length());
        if (!this->write_file(rel, file.readAll())) return false;
        count++;
    }
    if (count == 0)
    {
        if (this->log) this->log("Error: the runtime scripts are missing in this build of YaRXP.");
        return false;
    }
    return true;
}

bool GodotExporter::write_project_file()
{
    if (QFile::exists(this->abs("project.godot")) && !this->opt.overwrite_project)
    {
        if (this->log) this->log("project.godot exists and is kept.");
        return true;
    }
    QFile file(":/godot/template/project.godot");
    if (!file.open(QIODevice::ReadOnly))
    {
        if (this->log) this->log("Error: the project template is missing in this build of YaRXP.");
        return false;
    }
    QString text = QString::fromUtf8(file.readAll());
    QString title = game_title(this->db->project_dir);
    if (title.isEmpty()) title = this->db->get_system().value("@game_title").toString();
    if (title.isEmpty()) title = QDir(this->db->project_dir).dirName();
    QString escaped = quoted(title);
    text.replace("\"%TITLE%\"", escaped);
    text.replace("%WIDTH%", QString::number(this->opt.screen_width));
    text.replace("%HEIGHT%", QString::number(this->opt.screen_height));
    text.replace("%WINDOW_WIDTH%", QString::number(this->opt.screen_width * 2));
    text.replace("%WINDOW_HEIGHT%", QString::number(this->opt.screen_height * 2));
    return this->write_file("project.godot", text.toUtf8());
}

//top level folder of the project, case-insensitive ("" if missing)
static QString project_folder(QString project_dir, QString name)
{
    QDir dir(project_dir);
    for (const QString &d : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (d.compare(name, Qt::CaseInsensitive) == 0)
            return dir.filePath(d);
    return QString();
}

void GodotExporter::index_assets()
{
    this->assets.clear();
    for (const QString &top : {QString("Graphics"), QString("Audio")})
    {
        QString source = project_folder(this->db->project_dir, top);
        if (source.isEmpty()) continue;
        QStringList files;
        QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) files.append(it.next());
        //png before other formats with the same name
        std::sort(files.begin(), files.end(), [](const QString &a, const QString &b) {
            bool pa = a.endsWith(".png", Qt::CaseInsensitive), pb = b.endsWith(".png", Qt::CaseInsensitive);
            return pa != pb ? pa : a < b;
        });
        for (const QString &f : files)
        {
            QString suffix = QFileInfo(f).suffix().toLower();
            if (suffix == "mid" || suffix == "midi") continue;
            QString rel = top + "/" + QDir(source).relativeFilePath(f);
            QString key = (rel.left(rel.length() - QFileInfo(f).suffix().length() - 1)).toLower();
            if (!this->assets.contains(key))
                this->assets.insert(key, "res://" + rel);
        }
    }
}

QString GodotExporter::asset_path(QString folder, QString name)
{
    if (name.isEmpty()) return QString();
    QString key = (folder + "/" + name).toLower();
    if (this->assets.contains(key)) return this->assets.value(key);
    QString without_ext = (folder + "/" + QFileInfo(name).completeBaseName()).toLower();
    if (this->assets.contains(without_ext)) return this->assets.value(without_ext);
    if (!this->missing_assets.contains(key))
    {
        this->missing_assets.insert(key);
        warn(folder + "/" + name + " not found");
    }
    return QString();
}

void GodotExporter::copy_folder(QString folder, QStringList skip_suffixes)
{
    QString source = project_folder(this->db->project_dir, folder);
    if (source.isEmpty())
    {
        if (this->log) this->log(folder + " not found in the project, skipped.");
        return;
    }
    int copied = 0, skipped = 0, unchanged = 0;
    QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        QString src = it.next();
        QFileInfo info(src);
        if (skip_suffixes.contains("." + info.suffix().toLower()))
        {
            skipped++;
            continue;
        }
        QString dest = this->abs(folder + "/" + QDir(source).relativeFilePath(src));
        QFileInfo dest_info(dest);
        if (dest_info.exists() && dest_info.size() == info.size() && dest_info.lastModified() >= info.lastModified())
        {
            unchanged++;
            continue;
        }
        QDir().mkpath(dest_info.absolutePath());
        QFile::remove(dest);
        if (QFile::copy(src, dest))
            copied++;
        else
            warn("Could not copy " + QDir::toNativeSeparators(src));
    }
    if (this->log)
    {
        QString msg = QString("%1: %2 copied, %3 unchanged").arg(folder).arg(copied).arg(unchanged);
        if (skipped > 0) msg += QString(", %1 skipped").arg(skipped);
        this->log(msg);
    }
}


// ---------------------------------------------------------------------------
// PBS

bool GodotExporter::export_pbs()
{
    QString pbs_dir = project_folder(this->db->project_dir, "PBS");
    if (pbs_dir.isEmpty())
    {
        warn("The project has no PBS folder: no Pokémon data, encounters or map connections.");
        return false;
    }
    QStringList problems;
    QJsonObject files = PBSParser::parse_directory(pbs_dir, &problems);
    for (const QString &p : problems) warn(p);

    QJsonArray names;
    for (auto it = files.begin(); it != files.end(); ++it)
    {
        this->write_json("data/pbs/" + it.key() + ".json", it.value());
        names.append(it.key());
        QJsonObject f = it.value().toObject();
        int count = f.contains("connections") ? f.value("connections").toArray().count() : f.value("entries").toObject().count();
        if (this->log) this->log(QString("  PBS/%1: %2 entries").arg(f.value("sources").toArray().first().toString()).arg(count));
    }
    this->write_json("data/pbs/index.json", names);
    return true;
}


// ---------------------------------------------------------------------------
// tilesets

//frames of an autotile side by side, each frame an 8x6 atlas of the 48 combinations
QJsonObject GodotExporter::write_autotile(QString name)
{
    if (this->autotiles.contains(name)) return this->autotiles.value(name);

    QImage source = FileOpener(this->db->autotiles_dir, name).get_image();
    if (source.isNull())
    {
        warn("Autotile " + name + " not found");
        this->autotiles.insert(name, QJsonObject());
        return QJsonObject();
    }
    source = source.convertToFormat(QImage::Format_ARGB32);

    int frames = 1;
    QList<QImage> frame_images;
    if (source.height() == 32) //single tile, frames side by side (32 px each)
    {
        frames = qMax(1, source.width() / 32);
        for (int i = 0; i < frames; i++)
            frame_images.append(Autotileset(source.copy(32 * i, 0, 32, 32)).get_full_tileset());
    }
    else
    {
        frames = qMax(1, source.width() / 96);
        for (int i = 0; i < frames; i++)
            frame_images.append(Autotileset(source.copy(96 * i, 0, 96, 128)).get_full_tileset());
    }

    QImage result(256 * frames, 192, QImage::Format_ARGB32);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    for (int i = 0; i < frames; i++)
        painter.drawImage(256 * i, 0, frame_images.at(i));
    painter.end();

    QString rel = "generated/tilesets/autotiles/" + name + ".png";
    QDir().mkpath(QFileInfo(this->abs(rel)).absolutePath());
    if (!result.save(this->abs(rel), "PNG"))
    {
        warn("Could not write " + rel);
        this->autotiles.insert(name, QJsonObject());
        return QJsonObject();
    }
    QJsonObject info;
    info.insert("path", "res://" + rel);
    info.insert("frames", frames);
    this->autotiles.insert(name, info);
    return info;
}

QString GodotExporter::write_tileset(int tileset_id)
{
    if (this->tileset_paths.contains(tileset_id)) return this->tileset_paths.value(tileset_id);

    QJsonObject ts = this->db->get_tileset_by_id(tileset_id);
    QString image_name = ts.value("@tileset_name").toString();
    QJsonArray passages = ts.value("@passages").toObject().value("values").toArray();
    QJsonArray priorities = ts.value("@priorities").toObject().value("values").toArray();
    QJsonArray terrain = ts.value("@terrain_tags").toObject().value("values").toArray();
    QJsonArray autotile_names = ts.value("@autotile_names").toArray();

    QString ext; //ext_resource lines
    QString sub; //sub_resource blocks
    QString res; //[resource] properties
    int ext_count = 0, sub_count = 0;

    //one tile of an atlas: custom data, priority (y-sorted with the characters)
    auto tile_lines = [&](int x, int y, int tile_id) {
        QString prefix = QString("%1:%2/0").arg(x).arg(y);
        QString out = prefix + " = 0\n";
        int pass = passages.at(tile_id).toInt();
        int prio = priorities.at(tile_id).toInt();
        int tag = terrain.at(tile_id).toInt();
        if (pass != 0) out += prefix + QString("/custom_data_0 = %1\n").arg(pass);
        if (prio != 0)
        {
            //above characters standing up to prio rows further down (RPG Maker XP: tile z = y + 32 * priority)
            out += prefix + "/z_index = 1\n";
            out += prefix + QString("/y_sort_origin = %1\n").arg(TILE * prio - TILE / 2 + 1);
            out += prefix + QString("/custom_data_1 = %1\n").arg(prio);
        }
        if (tag != 0) out += prefix + QString("/custom_data_2 = %1\n").arg(tag);
        return out;
    };

    //main tileset: tiles 384+
    QString image_res;
    int rows = 0;
    QImage image = FileOpener(this->db->tileset_dir, image_name).get_image();
    if (image_name.isEmpty() || image.isNull())
    {
        if (!image_name.isEmpty()) warn("Tileset graphic " + image_name + " not found");
    }
    else
    {
        QString rel = "generated/tilesets/images/" + image_name + ".png";
        QDir().mkpath(QFileInfo(this->abs(rel)).absolutePath());
        rows = qMin(image.height() / TILE, (int(passages.count()) - 384 + 7) / 8);
        int cols = qMin(8, image.width() / TILE);
        int blocks = (rows + TILESET_BLOCK_ROWS - 1) / TILESET_BLOCK_ROWS;
        if (blocks > 1)
        {
            //blocks of rows side by side (see TILESET_BLOCK_ROWS)
            QImage wide(blocks * 8 * TILE, TILESET_BLOCK_ROWS * TILE, QImage::Format_ARGB32);
            wide.fill(Qt::transparent);
            QPainter painter(&wide);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            for (int b = 0; b < blocks; b++)
                painter.drawImage(QPoint(b * 8 * TILE, 0), image,
                                  QRect(0, b * TILESET_BLOCK_ROWS * TILE, 8 * TILE, TILESET_BLOCK_ROWS * TILE));
            painter.end();
            image = wide;
        }
        image.save(this->abs(rel), "PNG");
        image_res = "res://" + rel;

        ext += QString("[ext_resource type=\"Texture2D\" path=%1 id=\"tex_0\"]\n").arg(quoted(image_res));
        ext_count++;
        sub += "[sub_resource type=\"TileSetAtlasSource\" id=\"atlas_0\"]\n";
        sub += "texture = ExtResource(\"tex_0\")\n";
        sub += "texture_region_size = Vector2i(32, 32)\n";
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++)
                if (384 + 8 * y + x < passages.count())
                    sub += tile_lines(x + 8 * (y / TILESET_BLOCK_ROWS), y % TILESET_BLOCK_ROWS, 384 + 8 * y + x);
        sub += "\n";
        sub_count++;
        res += "sources/0 = SubResource(\"atlas_0\")\n";
    }

    //autotiles: source k+1 for the tile ids 48*(k+1) ... 48*(k+1)+47
    QJsonArray autotile_sources;
    for (int k = 0; k < 7; k++)
    {
        QString name = autotile_names.at(k).toString();
        QJsonObject info = name.isEmpty() ? QJsonObject() : this->write_autotile(name);
        autotile_sources.append(!info.isEmpty());
        if (info.isEmpty()) continue;
        int frames = info.value("frames").toInt();
        QString tex_id = QString("tex_%1").arg(k + 1);
        QString atlas_id = QString("atlas_%1").arg(k + 1);
        ext += QString("[ext_resource type=\"Texture2D\" path=%1 id=\"%2\"]\n").arg(quoted(info.value("path").toString()), tex_id);
        ext_count++;
        sub += QString("[sub_resource type=\"TileSetAtlasSource\" id=\"%1\"]\n").arg(atlas_id);
        sub += QString("texture = ExtResource(\"%1\")\n").arg(tex_id);
        sub += "texture_region_size = Vector2i(32, 32)\n";
        for (int i = 0; i < 48; i++)
        {
            int x = i % 8, y = i / 8;
            if (frames > 1)
            {
                //frames are 8 tiles apart
                QString prefix = QString("%1:%2/").arg(x).arg(y);
                sub += prefix + QString("animation_columns = %1\n").arg(frames);
                sub += prefix + "animation_separation = Vector2i(7, 0)\n";
                for (int f = 0; f < frames; f++)
                    sub += prefix + QString("animation_frame_%1/duration = %2\n").arg(f).arg(AUTOTILE_FRAME_SECONDS);
            }
            sub += tile_lines(x, y, 48 * (k + 1) + i);
        }
        sub += "\n";
        sub_count++;
        res += QString("sources/%1 = SubResource(\"%2\")\n").arg(k + 1).arg(atlas_id);
    }

    QString text = QString("[gd_resource type=\"TileSet\" load_steps=%1 format=3]\n\n").arg(ext_count + sub_count + 1);
    text += ext + "\n" + sub;
    text += "[resource]\n";
    text += "tile_size = Vector2i(32, 32)\n";
    text += "custom_data_layer_0/name = \"passage\"\n";
    text += "custom_data_layer_0/type = 2\n";
    text += "custom_data_layer_1/name = \"priority\"\n";
    text += "custom_data_layer_1/type = 2\n";
    text += "custom_data_layer_2/name = \"terrain_tag\"\n";
    text += "custom_data_layer_2/type = 2\n";
    text += res;

    QString rel = QString("generated/tilesets/Tileset%1.tres").arg(tileset_id, 3, 10, QChar('0'));
    if (!this->write_file(rel, text.toUtf8())) return QString();

    //for the runtime: tile events and own scripts
    auto ints = [](const QJsonArray &a) {
        QJsonArray out;
        for (const QJsonValue &v : a) out.append(v.toInt());
        return out;
    };
    QJsonObject info;
    info.insert("name", ts.value("@name").toString());
    info.insert("image", image_res);
    info.insert("rows", rows);
    info.insert("block_rows", TILESET_BLOCK_ROWS);
    info.insert("autotiles", autotile_sources);
    info.insert("passages", ints(passages));
    info.insert("priorities", ints(priorities));
    info.insert("terrain_tags", ints(terrain));
    info.insert("scene", "res://" + rel);
    this->tilesets_json.insert(QString::number(tileset_id), info);

    this->tileset_paths.insert(tileset_id, "res://" + rel);
    return "res://" + rel;
}


// ---------------------------------------------------------------------------
// maps

QJsonValue GodotExporter::convert(QJsonValue v)
{
    if (v.isArray())
    {
        QJsonArray out;
        for (const QJsonValue &e : v.toArray()) out.append(this->convert(e));
        return out;
    }
    if (!v.isObject()) return v;

    QJsonObject obj = v.toObject();
    QString cls = obj.value("RXClass").toString();
    if (cls == "symbol") return obj.value("symbol_value");

    QJsonObject out;
    for (auto it = obj.begin(); it != obj.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QString key = it.key().startsWith('@') ? it.key().mid(1) : it.key();
        out.insert(key, this->convert(it.value()));
    }
    if (!cls.isEmpty() && cls != "dictionary") out.insert("class", cls);
    return out;
}

QJsonObject GodotExporter::convert_event(QJsonObject event)
{
    QJsonObject out = this->convert(event).toObject();
    QJsonArray pages = out.value("pages").toArray();
    for (int i = 0; i < pages.count(); i++)
    {
        QJsonObject page = pages.at(i).toObject();
        QJsonObject graphic = page.value("graphic").toObject();
        QString name = graphic.value("character_name").toString();
        if (!name.isEmpty())
            graphic.insert("character_path", this->asset_path("Graphics/Characters", name));
        page.insert("graphic", graphic);
        pages.replace(i, page);
    }
    out.insert("pages", pages);
    return out;
}

static void append_u16(QString &out, int value)
{
    quint16 v = quint16(value);
    out += QString::number(v & 0xFF) + ", " + QString::number(v >> 8) + ", ";
}

//node names must not contain . : @ / " %
static QString node_name(QString s)
{
    s.replace(QRegularExpression("[^A-Za-z0-9_ \\-]"), "_");
    return s.trimmed().left(40);
}

bool GodotExporter::write_map(int map_id, QJsonObject mapinfo)
{
    QJsonDocument *doc = this->db->get_mapfile_by_id(map_id);
    if (doc == nullptr)
    {
        warn(QString("Map %1 has no map file").arg(map_id));
        return false;
    }
    QJsonObject map = doc->object();
    int width = map.value("@width").toInt();
    int height = map.value("@height").toInt();
    int tileset_id = map.value("@tileset_id").toInt();
    QJsonArray values = map.value("@data").toObject().value("values").toArray();
    if (width <= 0 || height <= 0 || values.count() < width * height * 3)
    {
        warn(QString("Map %1 has invalid tile data").arg(map_id));
        return false;
    }

    QString tileset_res = this->write_tileset(tileset_id);
    QJsonObject ts_info = this->tilesets_json.value(QString::number(tileset_id)).toObject();
    int rows = ts_info.value("rows").toInt();
    QJsonArray autotile_sources = ts_info.value("autotiles").toArray();

    //tile layers: TileMapLayer.tile_map_data, format 0: per cell x, y, source, atlas x, atlas y, alternative (int16 LE)
    QString layers;
    for (int z = 0; z < 3; z++)
    {
        QString bytes = "0, 0, ";
        int cells = 0;
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
            {
                int id = values.at(x + y * width + z * width * height).toInt();
                int source, ax, ay;
                if (id < 48) continue;
                if (id < 384)
                {
                    source = id / 48;
                    if (!autotile_sources.at(source - 1).toBool()) continue;
                    ax = (id % 48) % 8;
                    ay = (id % 48) / 8;
                }
                else
                {
                    source = 0;
                    ax = (id - 384) % 8;
                    ay = (id - 384) / 8;
                    if (ay >= rows) continue;
                    ax += 8 * (ay / TILESET_BLOCK_ROWS);
                    ay %= TILESET_BLOCK_ROWS;
                }
                append_u16(bytes, x);
                append_u16(bytes, y);
                append_u16(bytes, source);
                append_u16(bytes, ax);
                append_u16(bytes, ay);
                append_u16(bytes, 0);
                cells++;
            }
        bytes.chop(2);
        layers += QString("\n[node name=\"Layer%1\" type=\"TileMapLayer\" parent=\".\"]\n").arg(z + 1);
        layers += "y_sort_enabled = true\n";
        if (cells > 0) layers += "tile_map_data = PackedByteArray(" + bytes + ")\n";
        if (!tileset_res.isEmpty()) layers += "tile_set = ExtResource(\"tileset\")\n";
    }

    //events: nodes with a preview graphic, data in the json
    QString ext;
    int ext_count = 3;
    QString event_nodes;
    QHash<QString, QString> texture_ids;
    auto texture_id = [&](QString path) {
        if (!texture_ids.contains(path))
        {
            QString id = QString("tex_%1").arg(texture_ids.count() + 1);
            texture_ids.insert(path, id);
            ext += QString("[ext_resource type=\"Texture2D\" path=%1 id=\"%2\"]\n").arg(quoted(path), id);
            ext_count++;
        }
        return texture_ids.value(path);
    };

    QJsonObject events_json;
    QJsonObject events = map.value("@events").toObject();
    QList<int> ids;
    for (auto it = events.begin(); it != events.end(); ++it)
        if (it.key() != "RXClass" && it.key().toInt() > 0) ids.append(it.key().toInt());
    std::sort(ids.begin(), ids.end());
    for (int id : ids)
    {
        QJsonObject event = this->convert_event(events.value(QString::number(id)).toObject());
        events_json.insert(QString::number(id), event);

        //preview: the last page without conditions (active when all switches are off)
        QJsonArray pages = event.value("pages").toArray();
        QJsonObject preview;
        for (const QJsonValue &pv : pages)
        {
            QJsonObject c = pv.toObject().value("condition").toObject();
            if (!c.value("switch1_valid").toBool() && !c.value("switch2_valid").toBool()
                    && !c.value("variable_valid").toBool() && !c.value("self_switch_valid").toBool())
                preview = pv.toObject();
        }
        if (preview.isEmpty() && !pages.isEmpty()) preview = pages.first().toObject();
        QJsonObject g = preview.value("graphic").toObject();

        int x = event.value("x").toInt(), y = event.value("y").toInt();
        QString name = node_name(event.value("name").toString());
        event_nodes += QString("\n[node name=\"EV%1%2\" type=\"Node2D\" parent=\"Events\"]\n")
                .arg(id, 3, 10, QChar('0')).arg(name.isEmpty() ? QString() : " " + name);
        event_nodes += QString("position = Vector2(%1, %2)\n").arg(x * TILE + TILE / 2).arg(y * TILE + TILE);
        event_nodes += "script = ExtResource(\"event\")\n";
        event_nodes += QString("event_id = %1\n").arg(id);
        int tile_id = g.value("tile_id").toInt();
        QString character = g.value("character_path").toString();
        if (tile_id >= 384 && !ts_info.value("image").toString().isEmpty())
        {
            event_nodes += QString("preview_texture = ExtResource(\"%1\")\n").arg(texture_id(ts_info.value("image").toString()));
            event_nodes += QString("preview_tile_id = %1\n").arg(tile_id);
        }
        else if (!character.isEmpty())
        {
            event_nodes += QString("preview_texture = ExtResource(\"%1\")\n").arg(texture_id(character));
            event_nodes += QString("preview_direction = %1\n").arg(g.value("direction").toInt(2));
            event_nodes += QString("preview_pattern = %1\n").arg(g.value("pattern").toInt());
        }
    }

    QString scene;
    scene += QString("[gd_scene load_steps=%1 format=3]\n\n").arg(ext_count + 1);
    scene += "[ext_resource type=\"Script\" path=\"res://yarxp/map.gd\" id=\"map\"]\n";
    scene += "[ext_resource type=\"Script\" path=\"res://yarxp/event.gd\" id=\"event\"]\n";
    if (!tileset_res.isEmpty())
        scene += QString("[ext_resource type=\"TileSet\" path=%1 id=\"tileset\"]\n").arg(quoted(tileset_res));
    scene += ext;
    scene += QString("\n[node name=\"Map%1\" type=\"Node2D\"]\n").arg(map_id, 3, 10, QChar('0'));
    scene += "y_sort_enabled = true\n";
    scene += "script = ExtResource(\"map\")\n";
    scene += QString("map_id = %1\n").arg(map_id);
    scene += QString("map_size = Vector2i(%1, %2)\n").arg(width).arg(height);
    scene += QString("tileset_id = %1\n").arg(tileset_id);
    scene += layers;
    scene += "\n[node name=\"Events\" type=\"Node2D\" parent=\".\"]\n";
    scene += "y_sort_enabled = true\n";
    scene += event_nodes;

    QString number = QString("%1").arg(map_id, 3, 10, QChar('0'));
    if (!this->write_file("generated/maps/Map" + number + ".tscn", scene.toUtf8())) return false;

    QJsonObject json;
    json.insert("id", map_id);
    json.insert("name", mapinfo.value("@name").toString());
    json.insert("width", width);
    json.insert("height", height);
    json.insert("tileset_id", tileset_id);
    for (const QString &key : {"autoplay_bgm", "bgm", "autoplay_bgs", "bgs", "encounter_step", "encounter_list"})
        json.insert(key, this->convert(map.value("@" + QString(key))));
    json.insert("events", events_json);
    return this->write_json("data/maps/Map" + number + ".json", json);
}

bool GodotExporter::export_maps()
{
    QJsonObject mapinfos = this->db->get_mapinfos()->object();
    QJsonObject infos_json;
    QList<int> ids;
    for (auto it = mapinfos.begin(); it != mapinfos.end(); ++it)
        if (it.key() != "RXClass") ids.append(it.key().toInt());
    std::sort(ids.begin(), ids.end());

    int written = 0;
    for (int id : ids)
    {
        QJsonObject info = mapinfos.value(QString::number(id)).toObject();
        if (this->write_map(id, info)) written++;
        step();

        QJsonObject entry;
        entry.insert("name", info.value("@name").toString());
        entry.insert("parent", info.value("@parent_id").toInt());
        entry.insert("order", info.value("@order").toInt());
        QJsonDocument *doc = this->db->get_mapfile_by_id(id);
        if (doc)
        {
            entry.insert("width", doc->object().value("@width").toInt());
            entry.insert("height", doc->object().value("@height").toInt());
        }
        entry.insert("scene", QString("res://generated/maps/Map%1.tscn").arg(id, 3, 10, QChar('0')));
        infos_json.insert(QString::number(id), entry);
    }
    this->write_json("data/mapinfos.json", infos_json);
    this->write_json("data/tilesets.json", this->tilesets_json);
    if (this->log) this->log(QString("%1 maps, %2 tilesets").arg(written).arg(this->tileset_paths.count()));
    return true;
}

//the common events for the interpreter: index = id, entry 0 is null
bool GodotExporter::write_common_events()
{
    QJsonArray out;
    for (const QJsonValue &v : this->db->get_common_events())
    {
        if (!v.isObject())
        {
            out.append(QJsonValue());
            continue;
        }
        out.append(this->convert(v));
    }
    return this->write_json("data/common_events.json", out);
}

bool GodotExporter::write_system()
{
    QJsonObject system = this->db->get_system();
    QJsonObject out;
    QString title = game_title(this->db->project_dir);
    out.insert("title", title.isEmpty() ? system.value("@game_title").toString() : title);

    QJsonObject start;
    start.insert("map", system.value("@start_map_id").toInt());
    start.insert("x", system.value("@start_x").toInt());
    start.insert("y", system.value("@start_y").toInt());
    out.insert("start", start);
    out.insert("switches", system.value("@switches").toArray());
    out.insert("variables", system.value("@variables").toArray());
    //the sounds of cursor, confirm, cancel and buzzer (message boxes, choices)
    for (const QString &key : {"cursor_se", "decision_se", "cancel_se", "buzzer_se"})
        out.insert(key, this->convert(system.value("@" + key)));
    out.insert("windowskin", this->asset_path("Graphics/Windowskins", system.value("@windowskin_name").toString()));
    out.insert("title_graphic", this->asset_path("Graphics/Titles", system.value("@title_name").toString()));

    //fallback for the player graphic if PBS/metadata.txt has no WalkCharset
    QJsonArray party = system.value("@party_members").toArray();
    QJsonArray actors = this->db->get_actors();
    if (!party.isEmpty())
    {
        int actor_id = party.first().toInt();
        if (actor_id > 0 && actor_id < actors.count())
        {
            QString charset = actors.at(actor_id).toObject().value("@character_name").toString();
            if (!charset.isEmpty())
                out.insert("player_charset", this->asset_path("Graphics/Characters", charset));
        }
    }
    return this->write_json("data/system.json", out);
}
