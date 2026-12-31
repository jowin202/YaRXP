#ifndef RPGDB_H
#define RPGDB_H

#include <QObject>
#include <QPoint>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>

#include <QColor>
#include <QImage>
#include <QDir>
#include <QMap>

#include <QListWidget>
#include <QComboBox>


#include "factory.h"
#include "tilesetmapping.h"
#include "mapmove.h"

class RPGEditorController;
class RPGMapController;

class RPGDB : public QObject
{
    Q_OBJECT
public:
    explicit RPGDB(QObject *parent = nullptr);
    ~RPGDB();

    RPGMapController *mc = nullptr;
    //all three throw RXException on failure
    void load_project(QString dir);
    void save_project();
    void close_project();
    //true if anything differs from the state after the last load/save
    bool is_modified() const;

    enum {ACTORS, CLASSES, SKILLS, ITEMS, WEAPONS, ARMORS, ENEMIES, TROOPS, STATES, ANIMATIONS, TILESETS, COMMONEVENTS, SYSTEM, SCRIPTS};

    enum {CLASSES_WEAPONS = 1024, CLASSES_SHIELD, CLASSES_HELMET, CLASSES_BODY, CLASSES_ACCESSORY, ELEMENTS };

    //input output for data editor
    RPGEditorController *prepare_data_editor();

    //tileset_readonly
    QJsonObject get_tileset_by_id(int id);
    int add_tileset(QJsonObject tileset);
    void set_tileset(int id, QJsonObject tileset);
    QJsonArray get_tilesets() { return this->tileset_file.array(); } //including the empty entry 0
    void set_tilesets(QJsonArray tilesets) { this->tileset_file.setArray(tilesets); }

    //editing the image of a tileset (TilesetImageDialog)
    //the tilesets (ids) that use this image file, and what the maps with one of them use of it
    QList<int> get_tilesets_with_image(const QString &image_path);
    QList<TilesetMapUse> get_tileset_uses(const QList<int> &tilesets, int tile_count);
    //overwrites the image, moves the flags of the tilesets and the tiles of their maps and
    //events, and saves the project: image and data only fit together. Either everything is
    //written or nothing (throws RXException). Copies of the old files go to backup_dir (if given)
    void apply_tileset_image(const QString &image_path, const QImage &image, const TilesetMapping &mapping,
                             const QList<int> &tilesets, const QString &backup_dir);

    //a map gets columns or rows at its left or top side (MapSizeDialog): positions on it are stored
    //in other places too
    //all of them
    QList<MapReference> get_map_references(int map_id);
    //moves them (kinds: MapReferences::Kind). skip_map: a map that has the moved positions already
    void move_map_references(const MapMove &move, int kinds, int skip_map = 0);

    //######################## POKEMON ESSENTIALS ONLY: begin ########################
    //Pokemon Essentials is not a part of RPG Maker XP. In a project without it nothing of it
    //is read, shown or written (search for POKEMON ESSENTIALS ONLY to find all places).
    //a project of Pokemon Essentials: it has a PBS folder, or compiled PBS data (Data/*.dat)
    bool is_essentials_project() const;
    //the two functions above include the positions in its PBS files. A move does not write
    //these files: they follow when the project is saved, like the data. Until then:
    bool has_unsaved_pbs_moves() const { return !this->pbs_moves.isEmpty(); }
    //######################## POKEMON ESSENTIALS ONLY: end ##########################

    //mapinfo changeable
    QJsonDocument *get_mapinfos() { return &this->mapinfo_file; }

    //map files changeable
    QJsonDocument *get_mapfile_by_id(int id) {
        if (this->map_files.contains(id))
            return this->map_files.value(id);
        else return nullptr;
    }
    void remove_map_file_by_id(int id){
        if (this->map_files.contains(id)){
            delete this->map_files.value(id);
            this->map_files.remove(id);
        }
    }
    QJsonDocument *create_mapfile_with_id(int id) {
        if (this->map_files.contains(id))
        {
            qDebug() << "Error: ID already exists";
            return nullptr;
        }
        this->map_files.insert(id, Factory().create_new_map());
        return this->map_files.value(id);
    }
    QJsonDocument *create_mapfile_from_object_with_id(int id, QJsonObject map) {
        if (this->map_files.contains(id))
        {
            qDebug() << "Error: ID already exists";
            return nullptr;
        }
        this->map_files.insert(id, new QJsonDocument(map));
        return this->map_files.value(id);
    }

    //switches and variables
    QJsonArray get_switch_names();
    QJsonArray get_variable_names();
    QString get_switch_name(int n) { return this->get_switch_names().at(n).toString();}
    QString get_variable_name(int n) { return this->get_variable_names().at(n).toString();}

    void change_switch_name(int i, QString name);
    void change_variable_name(int i, QString name);
    void set_max_switches(int n);
    void set_max_variables(int n);

    //starting position of the party (System: @start_map_id, @start_x, @start_y)
    int get_start_map_id() { return system_file.object().value("@start_map_id").toInt(); }
    QPoint get_start_pos() { return QPoint(system_file.object().value("@start_x").toInt(), system_file.object().value("@start_y").toInt()); }
    void set_start_position(int map_id, int x, int y);



    //Class Condition
    QJsonArray get_equipment_vars(int actor_id);



    QColor transparent = QColor(0x8a,0x16,0xa0);
    QString project_dir;
    QString data_dir;
    QString audio_dir;
    QString bgm_dir;
    QString bgs_dir;
    QString me_dir;
    QString se_dir;
    QString graphics_dir;
    QString tileset_dir;
    QString autotiles_dir;
    QString character_dir;
    QString battler_dir;
    QString battleback_dir;
    QString animations_dir;
    QString icons_dir;
    QString pictures_dir;
    QString windowskins_dir;
    QString transitions_dir;
    QString panoramas_dir;
    QString fogs_dir;
    QString titles_dir;
    QString gameovers_dir;


    void set_files(
            QJsonDocument actor_file,
            QJsonDocument animation_file,
            QJsonDocument armor_file,
            QJsonDocument class_file,
            QJsonDocument common_event_file,
            QJsonDocument enemy_file,
            QJsonDocument item_file,
            QJsonDocument skill_file,
            QJsonDocument state_file,
            QJsonDocument system_file,
            QJsonDocument tileset_file,
            QJsonDocument troop_file,
            QJsonDocument weapon_file,
            QJsonDocument script_file);


    void fill_list(QListWidget *list, int type, bool shownum, int chars);
    void fill_combo(QComboBox *box, int type, bool shownum, int chars);
    //selects id in a box filled by fill_combo: index id-1, or id-1+leading when
    //entries like "Entire Party" come first. An id past the end (an entry that
    //was deleted or a database that was made smaller) gets numbered placeholder
    //entries, so that it survives a dialog's OK instead of becoming 0
    static void select_id(QComboBox *box, int id, int leading = 0);
    //selects the entry whose data is id in a combo of the map's events; an event
    //that is not there (deleted, or of another map while a common event is
    //edited) gets an entry of its own, so that OK keeps it
    static void select_event(QComboBox *box, int id);
    QString get_object_name(int type, int id);
    int get_object_count(int type) { return files[type]->array().count(); } //including the empty entry 0
    QJsonObject get_system() { return system_file.object(); }
    QJsonArray get_actors() { return actor_file.array(); } //read only (Godot export)
    QJsonArray get_common_events() { return common_event_file.array(); } //read only (Web export)
    QJsonArray get_scripts() { return script_file.array(); }
    //replaces the scripts and writes Scripts.rxdata only (PBS Editor: Settings)
    bool save_scripts(QJsonArray scripts);
    int get_object_price(int type, int id);

private:
    QJsonDocument actor_file;
    QJsonDocument animation_file;
    QJsonDocument armor_file;
    QJsonDocument class_file;
    QJsonDocument common_event_file;
    QJsonDocument enemy_file;
    QJsonDocument item_file;
    QJsonDocument skill_file;
    QJsonDocument state_file;
    QJsonDocument system_file;
    QJsonDocument tileset_file;
    QJsonDocument troop_file;
    QJsonDocument weapon_file;
    QJsonDocument script_file;
    QJsonDocument *files[14] = {&actor_file, &class_file, &skill_file, &item_file, &weapon_file, &armor_file, &enemy_file, &troop_file, &state_file, &animation_file, &tileset_file, &common_event_file, &system_file, &script_file };

    QStringList data_files() const; //all files that save_project writes
    QList<int> get_maps_with_tileset(const QList<int> &tilesets) const;

    QJsonDocument mapinfo_file;
    QByteArray state_hash() const;
    QByteArray saved_hash; //state after load/save
    QMap<int,QJsonDocument*> map_files;
    //## POKEMON ESSENTIALS ONLY: the moves its PBS files do not have yet, with their kinds.
    //## Always empty in any other project
    QList<QPair<MapMove,int>> pbs_moves;





signals:
    //the image of a tileset is going to be edited: views write back what is not in the map data yet
    void tileset_edit_started();
    //the image was overwritten, all maps and tilesets have the new tile ids already
    void tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping);

};

#endif // RPGDB_H
