#ifndef ESSENTIALSMAPFILES_H
#define ESSENTIALSMAPFILES_H

#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QList>
#include <QJsonDocument>
#include <functional>

#include "RXIO2/mapmove.h"

//##################################################################################
//## POKEMON ESSENTIALS ONLY: the whole file, like everything in the PBS folder.
//## Pokemon Essentials is not a part of RPG Maker XP.
//##################################################################################

/*
 * EssentialsMapFiles – the files of Pokemon Essentials with positions on maps:
 * PBS/map_connections.txt with its compiled Data/map_connections.dat, Home and HealingSpot
 * in PBS/metadata.txt and PBS/map_metadata.txt, and the fly targets in PBS/town_map.txt
 * (and the names these files had in older versions). Only the numbers are replaced, the
 * rest of the files stays as it is.
 *
 * Used by RPGDB when a map gets a new size (MapSizeDialog), and only in a project of
 * Pokemon Essentials (RPGDB::is_essentials_project). A project without a PBS folder and
 * without Data/map_connections.dat has none of these files: nothing is read and nothing
 * is written then.
 */
class EssentialsMapFiles
{
public:
    EssentialsMapFiles(const QString &project_dir, const QString &data_dir);
    bool isEmpty() const { return texts.isEmpty() && !has_dat; }

    void move(const MapMove &move, int kinds);
    //the positions on this map. map_name: the name of a map for the texts
    QList<MapReference> references(int map_id, const std::function<QString(int)> &map_name) const;
    //writes the files that were changed, all of them or none (throws RXException)
    void save();

private:
    enum FileKind { CONNECTION_FILE, METADATA_FILE, TOWN_MAP_FILE };
    struct TextFile
    {
        QString path;
        int kind;
        QByteArray original;
        bool bom;          //the file starts with a byte order mark
        QStringList lines; //with their line ends

        QByteArray content() const;
    };
    QList<TextFile> texts;
    QString dat_path;
    QJsonDocument dat, dat_original;
    bool has_dat = false;

    void read(const QString &pbs_dir, const QStringList &names, int kind);
    //moves the positions of one line, or lists them (found)
    static QString line(const QString &line, int kind, const MapMove &move, int kinds,
                        QList<MapReference> *found, const std::function<QString(int)> &map_name);
};

#endif // ESSENTIALSMAPFILES_H
