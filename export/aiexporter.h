#ifndef AIEXPORTER_H
#define AIEXPORTER_H

#include <QString>
#include <QImage>
#include <QJsonObject>
#include <QByteArray>

class RPGMapController;
class RPGDB;

/*
 * AIExporter – writes an "AI package" of the current map into a directory,
 * so an AI can see and understand the map:
 *
 *   README.md          explanation of all files and how to answer
 *   map.json, events/  written by JsonDialog (map without events, one file per event)
 *   map.png            rendered map with coordinate grid and event ids
 *   map_ascii.txt      passability as text (# blocked, . free, E event)
 *   tileset*.png       tileset with row/column labels to look up tile ids (split if big)
 *   context.json       names of switches, variables, items, maps, ...
 */
class AIExporter
{
public:
    explicit AIExporter(RPGMapController *mc);

    //writes images, text files and README (map.json and events/ are written by JsonDialog)
    //returns an error message, empty on success
    QString export_package(QString dir);

    QImage render_map();
    QImage tileset_image();
    QImage render_tileset(QImage tiles, int first_row, int rows);
    QString passability_ascii();
    QJsonObject context();
    QString readme();

private:
    bool is_passable(int x, int y, bool *partial);
    QImage event_graphic(QJsonObject event);

    RPGMapController *mc;
    RPGDB *db;
};

#endif // AIEXPORTER_H
