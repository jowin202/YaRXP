#include "rpgdb.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include "parser.h"
#include "writer.h"
#include "rpgeditorcontroller.h"
#include "rpgmapinfocontroller.h"
#include "factory.h"
#include "fileopener.h"
#include "rxexception.h"
#include "PBS/essentialsmapfiles.h" //## POKEMON ESSENTIALS ONLY

RPGDB::RPGDB(QObject *parent)
    : QObject(parent)
{
}

RPGDB::~RPGDB()
{
    this->close_project();
}

namespace {
//returns the existing file (case insensitive match) or the default path if it does not exist yet
QString data_file_path(const QString &data_dir, const QString &name)
{
    QString existing = FileOpener(data_dir, name).get_existing_file();
    return existing.isEmpty() ? data_dir + name : existing;
}

QString map_file_name(int id)
{
    return QString("Map%1.rxdata").arg(id,3,10,QChar('0'));
}
}

void RPGDB::load_project(QString dir)
{
    if (!dir.endsWith(QDir::separator()))
    {
        dir += QDir::separator();
    }

    QString new_data_dir = FileOpener(dir, "Data").get_existing_directory();
    if (new_data_dir.isEmpty())
        throw RXException("No Data directory found in " + dir);

    //parse everything into temporary documents first,
    //so a broken file does not leave a half loaded project behind
    auto parse = [](QJsonDocument *doc, const QString &path, bool base64 = false) { Parser parser(doc, path, base64); };

    QJsonDocument new_actor_file, new_animation_file, new_armor_file, new_class_file, new_common_event_file,
            new_enemy_file, new_item_file, new_skill_file, new_state_file, new_system_file, new_tileset_file,
            new_troop_file, new_weapon_file, new_script_file, new_mapinfo_file;

    parse(&new_actor_file,         data_file_path(new_data_dir, "Actors.rxdata"));
    parse(&new_animation_file,     data_file_path(new_data_dir, "Animations.rxdata"));
    parse(&new_armor_file,         data_file_path(new_data_dir, "Armors.rxdata"));
    parse(&new_class_file,         data_file_path(new_data_dir, "Classes.rxdata"));
    parse(&new_common_event_file,  data_file_path(new_data_dir, "CommonEvents.rxdata"));
    parse(&new_enemy_file,         data_file_path(new_data_dir, "Enemies.rxdata"));
    parse(&new_item_file,          data_file_path(new_data_dir, "Items.rxdata"));
    parse(&new_skill_file,         data_file_path(new_data_dir, "Skills.rxdata"));
    parse(&new_state_file,         data_file_path(new_data_dir, "States.rxdata"));
    parse(&new_system_file,        data_file_path(new_data_dir, "System.rxdata"));
    parse(&new_tileset_file,       data_file_path(new_data_dir, "Tilesets.rxdata"));
    parse(&new_troop_file,         data_file_path(new_data_dir, "Troops.rxdata"));
    parse(&new_weapon_file,        data_file_path(new_data_dir, "Weapons.rxdata"));
    parse(&new_script_file,        data_file_path(new_data_dir, "Scripts.rxdata"), true); //base64
    parse(&new_mapinfo_file,       data_file_path(new_data_dir, "MapInfos.rxdata"));

    QMap<int,QJsonDocument*> new_map_files;
    try
    {
        foreach (const QString& key, new_mapinfo_file.object().keys())
        {
            if (key == "RXClass") continue;
            int i = key.toInt();
            QString map_path = FileOpener(new_data_dir, map_file_name(i)).get_existing_file();
            if (!map_path.isEmpty())
            {
                QJsonDocument *doc = new QJsonDocument;
                new_map_files.insert(i,doc);
                Parser map_parser(doc, map_path);
            }
            else
            {
                qDebug() << new_data_dir + map_file_name(i) << "does not exist";
            }
        }
    }
    catch (const RXException &)
    {
        qDeleteAll(new_map_files);
        throw;
    }

    //everything parsed successfully, replace the current project
    this->close_project();

    this->actor_file = new_actor_file;
    this->animation_file = new_animation_file;
    this->armor_file = new_armor_file;
    this->class_file = new_class_file;
    this->common_event_file = new_common_event_file;
    this->enemy_file = new_enemy_file;
    this->item_file = new_item_file;
    this->skill_file = new_skill_file;
    this->state_file = new_state_file;
    this->system_file = new_system_file;
    this->tileset_file = new_tileset_file;
    this->troop_file = new_troop_file;
    this->weapon_file = new_weapon_file;
    this->script_file = new_script_file;
    this->mapinfo_file = new_mapinfo_file;
    this->map_files = new_map_files;
    this->saved_hash = this->state_hash();

    this->project_dir = dir;
    this->data_dir = new_data_dir;
    this->audio_dir = FileOpener(this->project_dir, "Audio").get_existing_directory_or_create_it();

    this->bgm_dir = FileOpener(this->audio_dir, "BGM").get_existing_directory_or_create_it();
    this->bgs_dir = FileOpener(this->audio_dir, "BGS").get_existing_directory_or_create_it();
    this->me_dir = FileOpener(this->audio_dir, "ME").get_existing_directory_or_create_it();
    this->se_dir = FileOpener(this->audio_dir, "SE").get_existing_directory_or_create_it();
    this->graphics_dir = FileOpener(this->project_dir, "Graphics").get_existing_directory_or_create_it();
    this->tileset_dir = FileOpener(this->graphics_dir, "Tilesets").get_existing_directory_or_create_it();
    this->autotiles_dir = FileOpener(this->graphics_dir, "Autotiles").get_existing_directory_or_create_it();
    this->character_dir = FileOpener(this->graphics_dir, "Characters").get_existing_directory_or_create_it();
    this->battler_dir = FileOpener(this->graphics_dir, "Battlers").get_existing_directory_or_create_it();
    this->battleback_dir = FileOpener(this->graphics_dir, "Battlebacks").get_existing_directory_or_create_it();
    this->animations_dir = FileOpener(this->graphics_dir, "Animations").get_existing_directory_or_create_it();
    this->icons_dir = FileOpener(this->graphics_dir, "Icons").get_existing_directory_or_create_it();
    this->pictures_dir = FileOpener(this->graphics_dir, "Pictures").get_existing_directory_or_create_it();
    this->windowskins_dir = FileOpener(this->graphics_dir, "Windowskins").get_existing_directory_or_create_it();
    this->transitions_dir = FileOpener(this->graphics_dir, "Transitions").get_existing_directory_or_create_it();
    this->panoramas_dir = FileOpener(this->graphics_dir, "Panoramas").get_existing_directory_or_create_it();
    this->fogs_dir = FileOpener(this->graphics_dir, "Fogs").get_existing_directory_or_create_it();
    this->titles_dir = FileOpener(this->graphics_dir, "Titles").get_existing_directory_or_create_it();
    this->gameovers_dir = FileOpener(this->graphics_dir, "Gameovers").get_existing_directory_or_create_it();
}

void RPGDB::save_project()
{
    if (this->project_dir.isEmpty())
        return; //nothing loaded

    auto write = [](QJsonDocument *doc, const QString &path, bool base64 = false) { Writer writer(doc, path, base64); };

    write(&actor_file,         data_file_path(this->data_dir, "Actors.rxdata"));
    write(&animation_file,     data_file_path(this->data_dir, "Animations.rxdata"));
    write(&armor_file,         data_file_path(this->data_dir, "Armors.rxdata"));
    write(&class_file,         data_file_path(this->data_dir, "Classes.rxdata"));
    write(&common_event_file,  data_file_path(this->data_dir, "CommonEvents.rxdata"));
    write(&enemy_file,         data_file_path(this->data_dir, "Enemies.rxdata"));
    write(&item_file,          data_file_path(this->data_dir, "Items.rxdata"));
    write(&skill_file,         data_file_path(this->data_dir, "Skills.rxdata"));
    write(&state_file,         data_file_path(this->data_dir, "States.rxdata"));
    write(&system_file,        data_file_path(this->data_dir, "System.rxdata"));
    write(&tileset_file,       data_file_path(this->data_dir, "Tilesets.rxdata"));
    write(&troop_file,         data_file_path(this->data_dir, "Troops.rxdata"));
    write(&weapon_file,        data_file_path(this->data_dir, "Weapons.rxdata"));
    write(&script_file,        data_file_path(this->data_dir, "Scripts.rxdata"), true); //base64

    write(&mapinfo_file,       data_file_path(this->data_dir, "MapInfos.rxdata"));

    for (auto it = map_files.constBegin(); it != map_files.constEnd(); ++it)
        write(it.value(), data_file_path(this->data_dir, map_file_name(it.key())));

    //######################## POKEMON ESSENTIALS ONLY: begin ########################
    //its PBS files get the positions of the maps whose size was changed. In any other project
    //pbs_moves is empty
    if (!this->pbs_moves.isEmpty())
    {
        EssentialsMapFiles files(this->project_dir, this->data_dir);
        for (const QPair<MapMove,int> &move : this->pbs_moves)
            files.move(move.first, move.second);
        files.save();
        this->pbs_moves.clear();
    }
    //######################## POKEMON ESSENTIALS ONLY: end ##########################

    this->saved_hash = this->state_hash();
}

QByteArray RPGDB::state_hash() const
{
    QCryptographicHash hash(QCryptographicHash::Sha1);
    for (const QJsonDocument *doc : this->files)
        hash.addData(doc->toJson(QJsonDocument::Compact));
    hash.addData(this->mapinfo_file.toJson(QJsonDocument::Compact));
    for (auto it = this->map_files.constBegin(); it != this->map_files.constEnd(); ++it)
    {
        hash.addData(QByteArray::number(it.key()));
        hash.addData(it.value()->toJson(QJsonDocument::Compact));
    }
    //## POKEMON ESSENTIALS ONLY: PBS files that are not written yet are unsaved changes too
    for (const QPair<MapMove,int> &move : this->pbs_moves)
        hash.addData(QJsonDocument(move.first.to_json()).toJson(QJsonDocument::Compact) + QByteArray::number(move.second));
    return hash.result();
}

bool RPGDB::is_modified() const
{
    if (this->project_dir.isEmpty()) return false;
    return this->state_hash() != this->saved_hash;
}

bool RPGDB::save_scripts(QJsonArray scripts)
{
    if (this->project_dir.isEmpty())
        return false;
    bool was_saved = this->state_hash() == this->saved_hash;
    this->script_file = QJsonDocument(scripts);
    Writer writer(&script_file, data_file_path(this->data_dir, "Scripts.rxdata"), true); //base64
    if (was_saved) this->saved_hash = this->state_hash(); //nothing else unsaved
    return true;
}

void RPGDB::close_project()
{
    qDeleteAll(this->map_files);
    this->map_files.clear();

    //all data and paths of the project
    for (QJsonDocument *doc : this->files)
        *doc = QJsonDocument();
    this->mapinfo_file = QJsonDocument();
    this->pbs_moves.clear(); //## POKEMON ESSENTIALS ONLY
    this->saved_hash.clear();
    for (QString *dir : {&project_dir, &data_dir, &audio_dir, &bgm_dir, &bgs_dir, &me_dir, &se_dir, &graphics_dir,
                         &tileset_dir, &autotiles_dir, &character_dir, &battler_dir, &battleback_dir, &animations_dir,
                         &icons_dir, &pictures_dir, &windowskins_dir, &transitions_dir, &panoramas_dir, &fogs_dir,
                         &titles_dir, &gameovers_dir})
        dir->clear();
}

RPGEditorController* RPGDB::prepare_data_editor()
{
    RPGEditorController* ec = new RPGEditorController(this);
    ec->set_files(this->actor_file, this->animation_file, this->armor_file, this->class_file, this->common_event_file,
                        this->enemy_file, this->item_file, this->skill_file, this->state_file, this->system_file, this->tileset_file, this->troop_file, this->weapon_file, this->script_file);

    return ec;
}

QJsonObject RPGDB::get_tileset_by_id(int id)
{
    QJsonArray arr = this->tileset_file.array();
    if (id < 0 || id >= arr.size())
        return QJsonObject();
    return arr.at(id).toObject();
}

void RPGDB::set_tileset(int id, QJsonObject tileset)
{
    QJsonArray array = this->tileset_file.array();
    if (id <= 0 || id >= array.count()) return;
    array.replace(id, tileset);
    this->tileset_file.setArray(array);
}

int RPGDB::add_tileset(QJsonObject tileset)
{
    QJsonArray array = this->tileset_file.array();
    array.append(tileset);
    this->tileset_file.setArray(array);
    return array.count()-1; //returns new tileset id
}

QList<int> RPGDB::get_tilesets_with_image(const QString &image_path)
{
    QList<int> result;
    const QJsonArray tilesets = this->tileset_file.array();
    for (int i = 1; i < tilesets.count(); i++)
    {
        QString name = tilesets.at(i).toObject().value("@tileset_name").toString();
        if (!name.isEmpty() && FileOpener(this->tileset_dir, name).get_image_path() == image_path)
            result.append(i);
    }
    return result;
}

QList<int> RPGDB::get_maps_with_tileset(const QList<int> &tilesets) const
{
    QList<int> result;
    for (auto it = this->map_files.constBegin(); it != this->map_files.constEnd(); ++it)
        if (tilesets.contains(it.value()->object().value("@tileset_id").toInt()))
            result.append(it.key());
    return result;
}

QList<TilesetMapUse> RPGDB::get_tileset_uses(const QList<int> &tilesets, int tile_count)
{
    QList<TilesetMapUse> result;
    const QJsonObject infos = this->mapinfo_file.object();
    const QList<int> maps = this->get_maps_with_tileset(tilesets);
    for (int id : maps)
        result.append(TilesetMapUse::of_map(id, infos.value(QString::number(id)).toObject().value("@name").toString(),
                                            this->map_files.value(id)->object(), tile_count));
    return result;
}

QStringList RPGDB::data_files() const
{
    QStringList files;
    for (const char *name : {"Actors", "Animations", "Armors", "Classes", "CommonEvents", "Enemies", "Items", "Skills",
                             "States", "System", "Tilesets", "Troops", "Weapons", "Scripts", "MapInfos"})
        files.append(data_file_path(this->data_dir, QString(name) + ".rxdata"));
    for (auto it = this->map_files.constBegin(); it != this->map_files.constEnd(); ++it)
        files.append(data_file_path(this->data_dir, map_file_name(it.key())));
    return files;
}

void RPGDB::apply_tileset_image(const QString &image_path, const QImage &image, const TilesetMapping &mapping,
                                const QList<int> &tilesets, const QString &backup_dir)
{
    const QList<int> maps = this->get_maps_with_tileset(tilesets);

    auto read = [](const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            throw RXException("Could not read " + path + ": " + file.errorString());
        return file.readAll();
    };
    auto write = [](const QString &path, const QByteArray &content) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
            throw RXException("Could not write " + path + ": " + file.errorString());
    };

    //the files as they are now: for the backup, and to go back if something fails on the way
    QMap<QString, QByteArray> old_files;
    const QStringList files = this->data_files();
    for (const QString &path : files)
        if (QFileInfo::exists(path)) //not for a map that was never saved
            old_files.insert(path, read(path));

    if (!backup_dir.isEmpty())
    {
        if (!QDir().mkpath(backup_dir))
            throw RXException("Could not create the backup folder " + backup_dir);
        QStringList backup = { data_file_path(this->data_dir, "Tilesets.rxdata") };
        for (int id : maps)
            backup.append(data_file_path(this->data_dir, map_file_name(id)));
        for (const QString &path : backup)
            if (old_files.contains(path))
                write(backup_dir + "/" + QFileInfo(path).fileName(), old_files.value(path));
        write(backup_dir + "/" + QFileInfo(image_path).fileName(), read(image_path));
    }

    //written to a temporary file, replaces the image at the very end
    QSaveFile image_file(image_path);
    if (!image_file.open(QIODevice::WriteOnly) || !image.save(&image_file, "PNG"))
        throw RXException("Could not write " + image_path + ": " + image_file.errorString());

    const QJsonDocument old_tilesets = this->tileset_file;
    QMap<int, QJsonDocument> old_maps;
    for (int id : maps)
        old_maps.insert(id, *this->map_files.value(id));

    try
    {
        for (int id : tilesets)
            this->set_tileset(id, mapping.tileset(this->get_tileset_by_id(id)));
        if (!mapping.is_identity())
            for (int id : maps)
                this->map_files.value(id)->setObject(mapping.map(this->map_files.value(id)->object()));

        QByteArray old_hash = this->saved_hash;
        this->save_project();
        if (!image_file.commit())
        {
            this->saved_hash = old_hash;
            throw RXException("Could not write " + image_path + ": " + image_file.errorString());
        }
    }
    catch (const RXException &e)
    {
        this->tileset_file = old_tilesets;
        for (int id : maps)
            *this->map_files.value(id) = old_maps.value(id);

        QStringList failed;
        for (const QString &path : files)
        {
            try
            {
                if (!old_files.contains(path)) QFile::remove(path); //was created by this attempt
                else if (read(path) != old_files.value(path)) write(path, old_files.value(path));
            }
            catch (const RXException &) { failed.append(QFileInfo(path).fileName()); }
        }
        if (failed.isEmpty()) throw;
        throw RXException(e.message() + "\n\nThese files could not be restored: " + failed.join(", "));
    }

    emit tileset_image_changed(tilesets, mapping);
}

//######################## POKEMON ESSENTIALS ONLY: begin ########################
bool RPGDB::is_essentials_project() const
{
    if (this->project_dir.isEmpty()) return false;
    if (!FileOpener(this->project_dir, "PBS").get_existing_directory().isEmpty()) return true;
    //a game without its PBS folder: RPG Maker XP itself has only .rxdata files there
    return !this->data_dir.isEmpty() && !QDir(this->data_dir).entryList({"*.dat"}, QDir::Files).isEmpty();
}
//######################## POKEMON ESSENTIALS ONLY: end ##########################

QList<MapReference> RPGDB::get_map_references(int map_id)
{
    RPGMapInfoController mic(this);
    auto number = [](int id) { return QString("%1").arg(id, 3, 10, QChar('0')); };
    QList<MapReference> result;
    auto add = [&](const MapReferences::Place &place, const QString &where) {
        MapReference reference;
        reference.kind = place.kind;
        reference.what = place.what;
        reference.pos = place.pos;
        reference.where = where;
        result.append(reference);
    };

    for (const MapReferences::Place &place : MapReferences::find_in_system(this->system_file.object(), map_id))
        add(place, "System");
    for (auto it = this->map_files.constBegin(); it != this->map_files.constEnd(); ++it)
        for (const MapReferences::Place &place : MapReferences::find_in_map(it.value()->object(), it.key(), map_id))
            add(place, QString("Map %1: %2, event %3 (%4), page %5, line %6").arg(number(it.key()), mic.get_name(it.key()),
                                                                               number(place.id), place.name)
                                                                          .arg(place.page).arg(place.line));
    for (const MapReferences::Place &place : MapReferences::find_in_common_events(this->common_event_file.array(), map_id))
        add(place, QString("Common event %1 (%2), line %3").arg(number(place.id), place.name).arg(place.line));
    for (const MapReferences::Place &place : MapReferences::find_in_troops(this->troop_file.array(), map_id))
        add(place, QString("Troop %1 (%2), battle event page %3, line %4").arg(number(place.id), place.name).arg(place.page).arg(place.line));

    //######################## POKEMON ESSENTIALS ONLY: begin ########################
    //the positions in its PBS files, as they will be: with the moves that are not written yet
    if (this->is_essentials_project())
    {
        EssentialsMapFiles files(this->project_dir, this->data_dir);
        for (const QPair<MapMove,int> &move : this->pbs_moves)
            files.move(move.first, move.second);
        result.append(files.references(map_id, [&](int id) { return mic.get_name(id); }));
    }
    //######################## POKEMON ESSENTIALS ONLY: end ##########################
    return result;
}

void RPGDB::move_map_references(const MapMove &move, int kinds, int skip_map)
{
    if (!move.moves() || kinds == 0) return;
    this->system_file.setObject(MapReferences::system(this->system_file.object(), move, kinds));
    this->common_event_file.setArray(MapReferences::common_events(this->common_event_file.array(), move, kinds));
    this->troop_file.setArray(MapReferences::troops(this->troop_file.array(), move, kinds));
    for (auto it = this->map_files.constBegin(); it != this->map_files.constEnd(); ++it)
    {
        if (it.key() == skip_map) continue;
        const QJsonObject old_map = it.value()->object();
        const QJsonObject new_map = MapReferences::map(old_map, it.key(), move, kinds);
        if (new_map != old_map)
            it.value()->setObject(new_map);
    }

    //######################## POKEMON ESSENTIALS ONLY: begin ########################
    //its PBS files are not a part of the data in memory: the move is remembered, and
    //save_project() writes them. Nothing is remembered in any other project
    const int pbs_kinds = kinds & MapReferences::PBS;
    if (pbs_kinds == 0 || !this->is_essentials_project()) return;
    //the move back of a move that is not written yet: the files are right as they are
    if (!this->pbs_moves.isEmpty() && this->pbs_moves.last().second == pbs_kinds && this->pbs_moves.last().first == move.inverse())
        this->pbs_moves.removeLast();
    else
        this->pbs_moves.append(qMakePair(move, pbs_kinds));
    //######################## POKEMON ESSENTIALS ONLY: end ##########################
}

QJsonArray RPGDB::get_switch_names()
{
    return system_file.object().value("@switches").toArray();
}

QJsonArray RPGDB::get_variable_names()
{
    return system_file.object().value("@variables").toArray();
}

void RPGDB::set_start_position(int map_id, int x, int y)
{
    QJsonObject system_obj = system_file.object();
    system_obj.insert("@start_map_id", map_id);
    system_obj.insert("@start_x", x);
    system_obj.insert("@start_y", y);
    system_file.setObject(system_obj);
}

void RPGDB::change_switch_name(int i, QString name)
{
    QJsonArray array = system_file.object().value("@switches").toArray();
    array.removeAt(i);
    array.insert(i,name);

    QJsonObject system_obj = system_file.object();
    system_obj.insert("@switches", array);
    system_file.setObject(system_obj);
}

void RPGDB::change_variable_name(int i, QString name)
{
    QJsonArray array = system_file.object().value("@variables").toArray();
    array.removeAt(i);
    array.insert(i,name);

    QJsonObject system_obj = system_file.object();
    system_obj.insert("@variables", array);
    system_file.setObject(system_obj);
}

void RPGDB::set_max_switches(int n)
{
    QJsonArray array = system_file.object().value("@switches").toArray();

    while (array.count() > n+1) { array.removeLast(); }
    while (array.count() < n+1) { array.append(""); }

    QJsonObject system_obj = system_file.object();
    system_obj.insert("@switches", array);
    system_file.setObject(system_obj);
}

void RPGDB::set_max_variables(int n)
{
    QJsonArray array = system_file.object().value("@variables").toArray();

    while (array.count() > n+1) { array.removeLast(); }
    while (array.count() < n+1) { array.append(""); }

    QJsonObject system_obj = system_file.object();
    system_obj.insert("@variables", array);
    system_file.setObject(system_obj);
}

QJsonArray RPGDB::get_equipment_vars(int actor_id)
{
    QJsonArray result;
    QJsonArray actors = this->actor_file.array();
    if (actor_id < 0 || actor_id >= actors.size())
        return result;
    QJsonObject actor = actors.at(actor_id).toObject();
    int class_id = actor.value("@class_id").toInt();
    QJsonArray classes = this->class_file.array();
    if (class_id < 0 || class_id >= classes.size())
        return result;
    QJsonObject class_obj = classes.at(class_id).toObject();
    result.append(class_obj.value("@weapon_set").toArray());

    QJsonArray shield;
    QJsonArray helmet;
    QJsonArray armor;
    QJsonArray accessory;

    QJsonArray armor_file_arr = this->armor_file.array();
    for (int i = 0; i < class_obj.value("@armor_set").toArray().count(); i++)
    {
        int id = class_obj.value("@armor_set").toArray().at(i).toInt();
        if (id < 0 || id >= armor_file_arr.size())
            continue;
        QJsonObject obj = armor_file_arr.at(id).toObject();
        if (obj.value("@kind").toInt() == 0)
            shield.append(id);
        else if (obj.value("@kind").toInt() == 1)
            helmet.append(id);
        else if (obj.value("@kind").toInt() == 2)
            armor.append(id);
        else if (obj.value("@kind").toInt() == 3)
            accessory.append(id);
    }
    result.append(shield);
    result.append(helmet);
    result.append(armor);
    result.append(accessory);


    return result;
}

void RPGDB::set_files(QJsonDocument actor_file, QJsonDocument animation_file, QJsonDocument armor_file, QJsonDocument class_file, QJsonDocument common_event_file, QJsonDocument enemy_file, QJsonDocument item_file, QJsonDocument skill_file, QJsonDocument state_file, QJsonDocument system_file, QJsonDocument tileset_file, QJsonDocument troop_file, QJsonDocument weapon_file, QJsonDocument script_file)
{
    this->actor_file = actor_file;
    this->animation_file = animation_file;
    this->armor_file = armor_file;
    this->class_file = class_file;
    this->common_event_file = common_event_file;
    this->enemy_file = enemy_file;
    this->item_file = item_file;
    this->skill_file = skill_file;
    this->state_file = state_file;
    this->system_file = system_file;
    this->tileset_file = tileset_file;
    this->troop_file = troop_file;
    this->weapon_file = weapon_file;
    this->script_file = script_file;
}

void RPGDB::fill_list(QListWidget *list, int type, bool shownum, int chars)
{
    list->clear();
    for (int i = 1; i < files[type]->array().count(); i++)
        list->addItem(shownum ? QString("%1: " + files[type]->array().at(i).toObject().value("@name").toString())
                                .arg(i,chars,10,QChar('0')) :
                                files[type]->array().at(i).toObject().value("@name").toString());

}

void RPGDB::fill_combo(QComboBox *box, int type, bool shownum, int chars)
{
    box->clear();
    for (int i = 1; i < files[type]->array().count(); i++)
        box->addItem(shownum ? QString("%1: " + files[type]->array().at(i).toObject().value("@name").toString())
                                .arg(i,chars,10,QChar('0')) :
                               files[type]->array().at(i).toObject().value("@name").toString(),QVariant(i));
}

void RPGDB::select_id(QComboBox *box, int id, int leading)
{
    int index = id - 1 + leading;
    if (index >= box->count() && id <= 99999)
    {
        QStringList missing;
        for (int i = box->count() - leading + 1; i <= id; i++)
            missing << QString("%1: ").arg(i, 3, 10, QChar('0'));
        int first = box->count() - leading + 1;
        box->addItems(missing);
        for (int i = first; i <= id; i++)
            box->setItemData(i - 1 + leading, i);
    }
    box->setCurrentIndex(index < box->count() ? index : -1);
}

void RPGDB::select_event(QComboBox *box, int id)
{
    int index = box->findData(id);
    if (index < 0)
    {
        box->addItem(QString("%1: (not on this map)").arg(id, 3, 10, QChar('0')), id);
        index = box->count() - 1;
    }
    box->setCurrentIndex(index);
}

QString RPGDB::get_object_name(int type, int id)
{
    return files[type]->array().at(id).toObject().value("@name").toString();
}

int RPGDB::get_object_price(int type, int id)
{
    return files[type]->array().at(id).toObject().value("@price").toInt();
}
