#include "eventreferencecheck.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/fileopener.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>

EventReferenceCheck::EventReferenceCheck(RPGDB *source, RPGDB *target)
{
    this->source = source;
    this->target = target;
}

void EventReferenceCheck::add_issue(const QString &category, const QString &text, const QString &where)
{
    this->issues[category][text].insert(where);
}

static QString places(const QSet<QString> &set);

static QString quoted(const QString &name)
{
    return name.isEmpty() ? QString("(no name)") : "\"" + name + "\"";
}

void EventReferenceCheck::ref_object(int type, int id, const QString &where)
{
    if (id <= 0) return;
    static const QMap<int, QString> categories = {
        {RPGDB::ACTORS, "Actor"}, {RPGDB::CLASSES, "Class"}, {RPGDB::SKILLS, "Skill"},
        {RPGDB::ITEMS, "Item"}, {RPGDB::WEAPONS, "Weapon"}, {RPGDB::ARMORS, "Armor"},
        {RPGDB::ENEMIES, "Enemy"}, {RPGDB::TROOPS, "Troop"}, {RPGDB::STATES, "State"},
        {RPGDB::ANIMATIONS, "Animation"}, {RPGDB::COMMONEVENTS, "Common Event"}
    };
    QString category = categories.value(type, "Object");

    QString source_name = id < source->get_object_count(type) ? source->get_object_name(type, id) : QString();
    if (id >= target->get_object_count(type))
        add_issue(category + "s", QString("%1 %2 %3 does not exist here").arg(category).arg(id).arg(quoted(source_name)), where);
    else if (target->get_object_name(type, id) != source_name)
        add_issue(category + "s", QString("%1 %2: %3 there, %4 here").arg(category).arg(id)
                  .arg(quoted(source_name), quoted(target->get_object_name(type, id))), where);
}

void EventReferenceCheck::ref_switch(int id, const QString &where)
{
    if (id <= 0) return;
    QJsonArray s = source->get_switch_names(), t = target->get_switch_names();
    if (id >= t.count())
        add_issue("Switches", QString("Switch %1 %2 does not exist here").arg(id).arg(quoted(s.at(id).toString())), where);
    else if (s.at(id).toString() != t.at(id).toString())
        add_issue("Switches", QString("Switch %1: %2 there, %3 here").arg(id).arg(quoted(s.at(id).toString()), quoted(t.at(id).toString())), where);
}

void EventReferenceCheck::ref_variable(int id, const QString &where)
{
    if (id <= 0) return;
    QJsonArray s = source->get_variable_names(), t = target->get_variable_names();
    if (id >= t.count())
        add_issue("Variables", QString("Variable %1 %2 does not exist here").arg(id).arg(quoted(s.at(id).toString())), where);
    else if (s.at(id).toString() != t.at(id).toString())
        add_issue("Variables", QString("Variable %1: %2 there, %3 here").arg(id).arg(quoted(s.at(id).toString()), quoted(t.at(id).toString())), where);
}

void EventReferenceCheck::ref_map(int id, const QString &where)
{
    if (id <= 0) return;
    if (this->imported_maps.contains(id)) return; //imported together, the transfer gets the new id
    //map ids of two projects (almost) never mean the same map
    QString source_name = source->get_mapinfos()->object().value(QString::number(id)).toObject().value("@name").toString();
    QJsonObject target_info = target->get_mapinfos()->object().value(QString::number(id)).toObject();
    if (target_info.isEmpty())
        add_issue("Transfers", QString("Transfer to map %1 %2, which does not exist here").arg(id).arg(quoted(source_name)), where);
    else if (target_info.value("@name").toString() != source_name)
        add_issue("Transfers", QString("Transfer to map %1: %2 there, %3 here").arg(id)
                  .arg(quoted(source_name), quoted(target_info.value("@name").toString())), where);
}

void EventReferenceCheck::ref_image(const QString &source_dir, const QString &target_dir, const QString &name, const QString &where)
{
    if (name.isEmpty()) return;
    if (!FileOpener(target_dir, name).get_image_path().isEmpty()) return;
    QString path = FileOpener(source_dir, name).get_image_path();
    if (path.isEmpty()) return; //missing in both projects (e.g. RTP), nothing we can do
    this->missing_files.insert(path, target_dir);
    this->missing_file_places[path].insert(where);
    this->missing_file_names.insert(path, name);
}

void EventReferenceCheck::ref_audio(const QString &source_dir, const QString &target_dir, const QJsonValue &audio, const QString &where)
{
    QString name = audio.toObject().value("@name").toString();
    if (name.isEmpty()) return;
    if (!FileOpener(target_dir, name).get_audio().isEmpty()) return;
    QString path = FileOpener(source_dir, name).get_audio();
    if (path.isEmpty()) return;
    this->missing_files.insert(path, target_dir);
    this->missing_file_places[path].insert(where);
    this->missing_file_names.insert(path, name);
    this->missing_audio.insert(path);
}

void EventReferenceCheck::check_move_route(const QJsonObject &route, const QString &where)
{
    for (const QJsonValue &v : route.value("@list").toArray())
    {
        QJsonObject cmd = v.toObject();
        QJsonArray p = cmd.value("@parameters").toArray();
        switch (cmd.value("@code").toInt())
        {
        case 27: case 28: ref_switch(p.at(0).toInt(), where); break; //switch on/off
        case 41: ref_image(source->character_dir, target->character_dir, p.at(0).toString(), where); break; //change graphic
        case 44: ref_audio(source->se_dir, target->se_dir, p.at(0), where); break; //play SE
        case 45: add_issue("Scripts", "Script in a move route (not checked)", where); break;
        }
    }
}

void EventReferenceCheck::check_list(const QJsonArray &list, const QString &where)
{
    for (const QJsonValue &v : list)
    {
        QJsonObject cmd = v.toObject();
        QJsonArray p = cmd.value("@parameters").toArray();
        switch (cmd.value("@code").toInt())
        {
        case 103: ref_variable(p.at(0).toInt(), where); break; //input number
        case 111: //conditional branch
            switch (p.at(0).toInt())
            {
            case 0: ref_switch(p.at(1).toInt(), where); break;
            case 1: ref_variable(p.at(1).toInt(), where); if (p.at(2).toInt() == 1) ref_variable(p.at(3).toInt(), where); break;
            case 4: ref_object(RPGDB::ACTORS, p.at(1).toInt(), where); break;
            case 8: ref_object(RPGDB::ITEMS, p.at(1).toInt(), where); break;
            case 9: ref_object(RPGDB::WEAPONS, p.at(1).toInt(), where); break;
            case 10: ref_object(RPGDB::ARMORS, p.at(1).toInt(), where); break;
            case 12: add_issue("Scripts", "Script condition (not checked)", where); break;
            }
            break;
        case 117: ref_object(RPGDB::COMMONEVENTS, p.at(0).toInt(), where); break;
        case 121: //control switches (range)
            for (int i = p.at(0).toInt(); i <= p.at(1).toInt() && i - p.at(0).toInt() < 100; i++) ref_switch(i, where);
            break;
        case 122: //control variables (range, operand)
            for (int i = p.at(0).toInt(); i <= p.at(1).toInt() && i - p.at(0).toInt() < 100; i++) ref_variable(i, where);
            if (p.at(3).toInt() == 1) ref_variable(p.at(4).toInt(), where);
            if (p.at(3).toInt() == 3) ref_object(RPGDB::ITEMS, p.at(4).toInt(), where);
            if (p.at(3).toInt() == 4) ref_object(RPGDB::ACTORS, p.at(4).toInt(), where);
            break;
        case 126: ref_object(RPGDB::ITEMS, p.at(0).toInt(), where); break;
        case 127: ref_object(RPGDB::WEAPONS, p.at(0).toInt(), where); break;
        case 128: ref_object(RPGDB::ARMORS, p.at(0).toInt(), where); break;
        case 129: ref_object(RPGDB::ACTORS, p.at(0).toInt(), where); break;
        case 131: ref_image(source->windowskins_dir, target->windowskins_dir, p.at(0).toString(), where); break;
        case 132: ref_audio(source->bgm_dir, target->bgm_dir, p.at(0), where); break;
        case 133: ref_audio(source->me_dir, target->me_dir, p.at(0), where); break;
        case 201: //transfer player
            if (p.at(0).toInt() == 0) ref_map(p.at(1).toInt(), where);
            else { ref_variable(p.at(1).toInt(), where); ref_variable(p.at(2).toInt(), where); ref_variable(p.at(3).toInt(), where); }
            break;
        case 207: ref_object(RPGDB::ANIMATIONS, p.at(1).toInt(), where); break;
        case 209: check_move_route(p.at(1).toObject(), where); break;
        case 231: ref_image(source->pictures_dir, target->pictures_dir, p.at(1).toString(), where); break;
        case 241: ref_audio(source->bgm_dir, target->bgm_dir, p.at(0), where); break;
        case 245: ref_audio(source->bgs_dir, target->bgs_dir, p.at(0), where); break;
        case 249: ref_audio(source->me_dir, target->me_dir, p.at(0), where); break;
        case 250: ref_audio(source->se_dir, target->se_dir, p.at(0), where); break;
        case 301: if (p.at(0).toInt() > 0) ref_object(RPGDB::TROOPS, p.at(0).toInt(), where); break;
        case 302: case 605: //shop goods: [type, id]
            ref_object(p.at(0).toInt() == 0 ? RPGDB::ITEMS : p.at(0).toInt() == 1 ? RPGDB::WEAPONS : RPGDB::ARMORS, p.at(1).toInt(), where);
            break;
        case 303: ref_object(RPGDB::ACTORS, p.at(0).toInt(), where); break;
        case 311: case 312: case 313: case 314: case 315: case 316: case 317: case 318: case 319: case 320:
            ref_object(RPGDB::ACTORS, p.at(0).toInt(), where);
            break;
        case 321: ref_object(RPGDB::ACTORS, p.at(0).toInt(), where); ref_object(RPGDB::CLASSES, p.at(1).toInt(), where); break;
        case 322: //change actor graphic
            ref_object(RPGDB::ACTORS, p.at(0).toInt(), where);
            ref_image(source->character_dir, target->character_dir, p.at(1).toString(), where);
            ref_image(source->battler_dir, target->battler_dir, p.at(3).toString(), where);
            break;
        case 355: add_issue("Scripts", "Script call (not checked)", where); break;
        }
    }
}

void EventReferenceCheck::check_map(QJsonObject map)
{
    if (map.value("@autoplay_bgm").toBool()) ref_audio(source->bgm_dir, target->bgm_dir, map.value("@bgm"), "map music");
    if (map.value("@autoplay_bgs").toBool()) ref_audio(source->bgs_dir, target->bgs_dir, map.value("@bgs"), "map sound");
    for (const QJsonValue &troop : map.value("@encounter_list").toArray())
        ref_object(RPGDB::TROOPS, troop.toInt(), "encounters");

    QJsonObject events = map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QString where = QString("EV%1").arg(event.value("@id").toInt(), 3, 10, QChar('0'));

        for (const QJsonValue &v : event.value("@pages").toArray())
        {
            QJsonObject page = v.toObject();
            QJsonObject condition = page.value("@condition").toObject();
            if (condition.value("@switch1_valid").toBool()) ref_switch(condition.value("@switch1_id").toInt(), where);
            if (condition.value("@switch2_valid").toBool()) ref_switch(condition.value("@switch2_id").toInt(), where);
            if (condition.value("@variable_valid").toBool()) ref_variable(condition.value("@variable_id").toInt(), where);

            ref_image(source->character_dir, target->character_dir,
                      page.value("@graphic").toObject().value("@character_name").toString(), where);
            check_move_route(page.value("@move_route").toObject(), where);
            check_list(page.value("@list").toArray(), where);
        }
    }
}

static QString places(const QSet<QString> &set)
{
    QStringList list = set.values();
    list.sort();
    if (list.count() > 8)
        return list.mid(0, 8).join(", ") + QString(", ... (%1 in total)").arg(list.count());
    return list.join(", ");
}

QList<ImportFile> EventReferenceCheck::missing() const
{
    QList<ImportFile> list;
    for (auto it = this->missing_files.constBegin(); it != this->missing_files.constEnd(); ++it)
    {
        ImportFile f;
        f.source_path = it.key();
        f.target_dir = it.value();
        f.name = this->missing_file_names.value(it.key());
        f.graphic = !this->missing_audio.contains(it.key());
        f.places = places(this->missing_file_places.value(it.key()));
        list.append(f);
    }
    return list;
}

static QJsonValue rename_name(const QHash<QString,QString> &renames, const QString &dir, const QJsonValue &value)
{
    QString key = dir + "\n" + value.toString();
    return renames.contains(key) ? QJsonValue(renames.value(key)) : value;
}

//an RPG::AudioFile (@name)
static QJsonValue rename_audio(const QHash<QString,QString> &renames, const QString &dir, const QJsonValue &value)
{
    if (!value.isObject()) return value;
    QJsonObject audio = value.toObject();
    audio.insert("@name", rename_name(renames, dir, audio.value("@name")));
    return audio;
}

//one move command: change graphic (41), play SE (44)
static QJsonObject rename_move_command(QJsonObject cmd, RPGDB *target, const QHash<QString,QString> &renames)
{
    int code = cmd.value("@code").toInt();
    if (code != 41 && code != 44) return cmd;
    QJsonArray p = cmd.value("@parameters").toArray();
    if (code == 41) p[0] = rename_name(renames, target->character_dir, p.at(0));
    else p[0] = rename_audio(renames, target->se_dir, p.at(0));
    cmd.insert("@parameters", p);
    return cmd;
}

static void rename_in_route(QJsonObject *route, RPGDB *target, const QHash<QString,QString> &renames)
{
    QJsonArray list = route->value("@list").toArray();
    for (int i = 0; i < list.count(); i++)
        list[i] = rename_move_command(list.at(i).toObject(), target, renames);
    route->insert("@list", list);
}

void EventReferenceCheck::rename_files(QJsonObject *map, RPGDB *target, const QHash<QString,QString> &renames)
{
    if (renames.isEmpty()) return;
    auto rename = [&](const QString &dir, QJsonValue value) -> QJsonValue { return rename_name(renames, dir, value); };
    auto audio = [&](const QString &dir, QJsonValue value) -> QJsonValue { return rename_audio(renames, dir, value); };

    //music and sound of the map
    map->insert("@bgm", audio(target->bgm_dir, map->value("@bgm")));
    map->insert("@bgs", audio(target->bgs_dir, map->value("@bgs")));

    QJsonObject events = map->value("@events").toObject();
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QJsonArray pages = event.value("@pages").toArray();
        for (int pi = 0; pi < pages.count(); pi++)
        {
            QJsonObject page = pages.at(pi).toObject();
            QJsonObject graphic = page.value("@graphic").toObject();
            graphic.insert("@character_name", rename(target->character_dir, graphic.value("@character_name")));
            page.insert("@graphic", graphic);

            QJsonObject route = page.value("@move_route").toObject();
            rename_in_route(&route, target, renames);
            page.insert("@move_route", route);

            QJsonArray list = page.value("@list").toArray();
            for (int i = 0; i < list.count(); i++)
            {
                QJsonObject cmd = list.at(i).toObject();
                QJsonArray p = cmd.value("@parameters").toArray();
                switch (cmd.value("@code").toInt())
                {
                case 131: p[0] = rename(target->windowskins_dir, p.at(0)); break;
                case 231: p[1] = rename(target->pictures_dir, p.at(1)); break;
                case 322: p[1] = rename(target->character_dir, p.at(1)); p[3] = rename(target->battler_dir, p.at(3)); break;
                case 209: { QJsonObject r = p.at(1).toObject(); rename_in_route(&r, target, renames); p[1] = r; break; }
                case 509: p[0] = rename_move_command(p.at(0).toObject(), target, renames); break; //shown lines of a move route
                case 132: case 241: p[0] = audio(target->bgm_dir, p.at(0)); break; //battle BGM, play BGM
                case 245: p[0] = audio(target->bgs_dir, p.at(0)); break;
                case 133: case 249: p[0] = audio(target->me_dir, p.at(0)); break; //battle end ME, play ME
                case 250: p[0] = audio(target->se_dir, p.at(0)); break;
                default: continue;
                }
                cmd.insert("@parameters", p);
                list[i] = cmd;
            }
            page.insert("@list", list);
            pages[pi] = page;
        }
        event.insert("@pages", pages);
        it.value() = event;
    }
    map->insert("@events", events);
}

QString EventReferenceCheck::summary() const
{
    QStringList lines;
    for (auto it = this->issues.constBegin(); it != this->issues.constEnd(); ++it)
        lines.append(QString("%1: %2 differences").arg(it.key()).arg(it.value().count()));
    if (!this->missing_files.isEmpty())
        lines.append(QString("Files: %1 graphic/audio files are missing in this project").arg(this->missing_files.count()));
    return lines.join("\n");
}

QString EventReferenceCheck::details() const
{
    QStringList lines;
    for (auto it = this->issues.constBegin(); it != this->issues.constEnd(); ++it)
    {
        lines.append("== " + it.key());
        for (auto jt = it.value().constBegin(); jt != it.value().constEnd(); ++jt)
            lines.append(jt.key() + "   [" + places(jt.value()) + "]");
        lines.append("");
    }
    if (!this->missing_files.isEmpty())
    {
        lines.append("== Missing files (can be copied)");
        for (auto it = this->missing_files.constBegin(); it != this->missing_files.constEnd(); ++it)
            lines.append(QDir(it.value()).dirName() + "/" + QFileInfo(it.key()).fileName()
                         + "   [" + places(this->missing_file_places.value(it.key())) + "]");
    }
    return lines.join("\n");
}

int EventReferenceCheck::copy_missing_files(QStringList *errors) const
{
    int copied = 0;
    for (auto it = this->missing_files.constBegin(); it != this->missing_files.constEnd(); ++it)
    {
        QString target_path = QDir(it.value()).filePath(QFileInfo(it.key()).fileName());
        if (QFile::exists(target_path)) continue;
        if (QFile::copy(it.key(), target_path)) copied++;
        else errors->append("Could not copy " + it.key());
    }
    return copied;
}
