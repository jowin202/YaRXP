#ifndef GODOTEXPORTER_H
#define GODOTEXPORTER_H

#include <QString>
#include <QStringList>
#include <QHash>
#include <QSet>
#include <QJsonObject>
#include <QJsonArray>
#include <QImage>
#include <functional>

class RPGDB;

/*
 * GodotExporter – exports an RPG Maker XP / Pokémon Essentials project as a Godot 4.7 project.
 *
 *   project.godot                    only if missing (or overwrite_project)
 *   yarxp/                           runtime scripts from the template (PBS/godot/template)
 *   generated/tilesets/TilesetNNN.tres   TileSet with custom data passage, priority, terrain_tag
 *   generated/tilesets/images/, autotiles/  tileset images, autotiles as 8x6 atlases (frames side by side)
 *   generated/maps/MapNNN.tscn       Layer1-3 (TileMapLayer) + Events
 *   data/maps/MapNNN.json            map settings and events with all pages and commands
 *   data/system.json, mapinfos.json, tilesets.json, assets.json
 *   data/pbs/<file>.json             PBS files (see PBSParser)
 *   Graphics/, Audio/, Fonts/        copied (only changed files; MIDI is skipped)
 *
 * The runtime is documented in yarxp/README.md of the exported project.
 */
class GodotExporter
{
public:
    struct Options {
        QString target;
        bool maps = true;
        bool pbs = true;
        bool graphics = true;
        bool audio = true;
        bool scripts = true;
        bool overwrite_project = false;
        int screen_width = 512;  //Essentials default
        int screen_height = 384;
    };

    GodotExporter(RPGDB *db, Options options);

    //called with every message and with the progress (done, total)
    std::function<void(QString)> log;
    std::function<void(int, int)> progress;

    //returns false on a fatal error (message in log)
    bool run();

    int warning_count() const { return warnings; }

    //res:// path of a graphic/sound (case-insensitive name without extension), "" if missing
    QString asset_path(QString folder, QString name);
    //Game.ini [Game] Title=
    static QString game_title(QString project_dir);

private:
    bool write_scripts();
    bool write_project_file();
    void copy_folder(QString folder, QStringList skip_suffixes);
    void index_assets();
    bool export_pbs();
    bool export_maps();
    bool write_system();
    bool write_common_events();
    QString write_tileset(int tileset_id); //returns the res:// path, "" on failure
    QJsonObject write_autotile(QString name); //{ path, frames }, empty on failure
    bool write_map(int map_id, QJsonObject mapinfo);

    QJsonValue convert(QJsonValue v); //RPG Maker json ("@key", RXClass, symbols) -> plain json
    QJsonObject convert_event(QJsonObject event);

    bool write_file(QString rel_path, QByteArray content);
    bool write_json(QString rel_path, QJsonValue value);
    QString abs(QString rel_path);
    void warn(QString message);
    void step();

    RPGDB *db;
    Options opt;
    int warnings = 0;
    int done = 0;
    int total = 0;

    QHash<QString, QString> assets; //"graphics/characters/name" -> "res://Graphics/Characters/Name.png"
    QHash<int, QString> tileset_paths; //tileset id -> res:// path of the .tres
    QHash<QString, QJsonObject> autotiles; //name -> { path, frames }
    QJsonObject tilesets_json; //data/tilesets.json
    QSet<QString> missing_assets;
};

#endif // GODOTEXPORTER_H
