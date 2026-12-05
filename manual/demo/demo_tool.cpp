/*
 * Helper for the Greenvale demo project (manual/demo).
 *
 *   demo_tool dump <templates.json>       default objects of the Factory (used by make_data.py)
 *   demo_tool build <data dir> <project>  converts the JSON files of make_data.py into .rxdata files
 *                                         and calculates the autotile shapes of all maps
 */
#include <QApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QFile>
#include <QDir>
#include <cstdio>
#include "RXIO2/factory.h"
#include "RXIO2/writer.h"
#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgmapcontroller.h"
#include "RXIO2/autotileset.h"
#include "events/eventdslserializer.h"

//"@script" (event script text, see EventDslSerializer) -> "@list"
static QJsonObject convert_script(QJsonObject obj, QString where)
{
    if (!obj.contains("@script")) return obj;
    bool ok = false;
    QString error;
    QJsonArray list = EventDslSerializer::fromScript(obj.value("@script").toString(), &ok, &error);
    if (!ok) { fprintf(stderr, "%s: %s\n", qPrintable(where), qPrintable(error)); exit(1); }
    obj.remove("@script");
    obj.insert("@list", list);
    return obj;
}

static QJsonArray convert_pages(QJsonArray pages, QString where)
{
    for (int i = 0; i < pages.count(); i++)
        pages[i] = convert_script(pages.at(i).toObject(), where);
    return pages;
}

static QJsonDocument read(QString path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { fprintf(stderr, "cannot read %s\n", qPrintable(path)); exit(1); }
    return QJsonDocument::fromJson(f.readAll());
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QString mode = argv[1];
    if (mode == "dump")
    {
        Factory f;
        QJsonObject t;
        t.insert("actor", f.create_new_actor(1));
        t.insert("class", f.create_new_class(1, 6, 4));
        t.insert("skill", f.create_new_skill(1));
        t.insert("item", f.create_new_item(1));
        t.insert("weapon", f.create_new_weapon(1));
        t.insert("armor", f.create_new_armor(1));
        t.insert("enemy", f.create_new_enemy(1, 6, 4));
        t.insert("troop", f.create_new_troop(1));
        t.insert("troop_member", f.create_troop_member(1, false, false, 320, 240));
        t.insert("state", f.create_new_state(1));
        t.insert("animation", f.create_new_animation(1));
        t.insert("tileset", f.create_new_tileset(1));
        t.insert("commonevent", f.create_new_commonevent(1));
        t.insert("event", f.create_event(1, 0, 0));
        t.insert("mapinfo", f.create_map_info(false, "", 1, 0, 0, 0));
        t.insert("audio", f.create_audiofile("", 100, 100));
        t.insert("move_route", f.create_move_route(false, true));
        QJsonDocument *map = f.create_new_map();
        t.insert("map", map->object());
        delete map;
        QFile out(argv[2]);
        out.open(QIODevice::WriteOnly);
        out.write(QJsonDocument(t).toJson());
        return 0;
    }

    // build
    QString in = QString(argv[2]) + "/";
    QString project = QString(argv[3]) + "/";
    QDir().mkpath(project + "Data");
    const char *files[] = {"Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "Troops", "States",
                           "Animations", "Tilesets", "CommonEvents", "System", "MapInfos"};
    for (const char *name : files)
    {
        QJsonDocument doc = read(in + name + ".json");
        if (QString(name) == "CommonEvents" || QString(name) == "Troops")
        {
            QJsonArray array = doc.array();
            for (int i = 0; i < array.count(); i++)
            {
                if (!array.at(i).isObject()) continue;
                QJsonObject o = convert_script(array.at(i).toObject(), name);
                if (o.contains("@pages")) o.insert("@pages", convert_pages(o.value("@pages").toArray(), name));
                array[i] = o;
            }
            doc.setArray(array);
        }
        Writer w(&doc, project + "Data/" + name + ".rxdata");
    }
    {
        QJsonDocument doc = read(in + "Scripts.json");
        Writer w(&doc, project + "Data/Scripts.rxdata", true);
    }
    QJsonObject infos = read(in + "MapInfos.json").object();
    for (const QString &key : infos.keys())
    {
        if (key == "RXClass") continue;
        QString name = QString("Map%1").arg(key.toInt(), 3, 10, QChar('0'));
        QJsonDocument doc = read(in + name + ".json");
        QJsonObject map = doc.object();
        QJsonObject events = map.value("@events").toObject();
        for (const QString &k : events.keys())
        {
            if (k == "RXClass") continue;
            QJsonObject ev = events.value(k).toObject();
            ev.insert("@pages", convert_pages(ev.value("@pages").toArray(), name + " event " + k));
            events.insert(k, ev);
        }
        map.insert("@events", events);
        doc.setObject(map);
        Writer w(&doc, project + "Data/" + name + ".rxdata");
    }

    // autotile shapes
    RPGDB db;
    db.load_project(project);
    for (const QString &key : infos.keys())
    {
        if (key == "RXClass") continue;
        RPGMapController mc;
        mc.setDB(&db);
        mc.setMap(key.toInt());
        QJsonObject map = mc.current_map()->object();
        QJsonObject data = map.value("@data").toObject();
        QJsonArray values = data.value("values").toArray();
        int w = mc.get_width(), h = mc.get_height();
        for (int l = 0; l < 3; l++)
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    int i = mc.array_position(QPoint(x, y), l);
                    int id = values.at(i).toInt();
                    if (id >= 48 && id < 384)
                        values[i] = id / 48 * 48 + Autotileset().get_id_by_neighbourhood(mc.get_autotile_nn(QPoint(x, y), l));
                }
        data.insert("values", values);
        map.insert("@data", data);
        mc.current_map()->setObject(map);
    }
    db.save_project();
    printf("built %s\n", qPrintable(project));
    return 0;
}
