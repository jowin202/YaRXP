#ifndef MAPSIZEDIALOG_H
#define MAPSIZEDIALOG_H

#include <QDialog>
#include <QImage>
#include <QJsonObject>
#include <QHash>

#include "RXIO2/mapmove.h"

namespace Ui {
class MapSizeDialog;
}

/*
 * MapSizeDialog – adds or removes columns and rows at the four sides of a map. Tiles at the
 * left or top give everything on the map a new position: the dialog lists the positions on
 * this map that are stored in other places (starting position, Transfer Player, ...) and
 * what happens to them. Moving them along is a choice.
 */
class MapSizeDialog : public QDialog
{
    Q_OBJECT
public:
    //map: the data of the map. references: RPGDB::get_map_references. image: a small picture of the map (may be empty)
    MapSizeDialog(int map_id, const QString &map_name, const QJsonObject &map, const QList<MapReference> &references,
                  const QImage &image, QWidget *parent = nullptr);
    ~MapSizeDialog();

    MapMove move() const;
    //MapReferences::Kind: what moves with the map (0: nothing)
    int kinds() const;

    static const int MAX_SIZE = 500; //of a map in RPG Maker XP

private slots:
    void update_all();

private:
    Ui::MapSizeDialog *ui;
    int map_id;
    int width, height;
    QList<QPoint> events;
    QList<MapReference> references;
    QImage image;
    QHash<int,bool> unchecked; //kinds the user does not want to move
    bool updating = false;

    bool is_valid(const MapMove &move) const;
    //true if the position changes or is not on the map anymore
    bool is_affected(const MapReference &reference, const MapMove &move) const;
    bool is_lost(const MapReference &reference, const MapMove &move) const;
    void update_tree(const MapMove &move);
    void update_preview(const MapMove &move);
    void update_notes(const MapMove &move);
};

#endif // MAPSIZEDIALOG_H
