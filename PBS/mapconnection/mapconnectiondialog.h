#ifndef MAPCONNECTIONDIALOG_H
#define MAPCONNECTIONDIALOG_H

#include <QWidget>
#include <QJsonArray>
#include <QTreeWidgetItem>
#include <QGraphicsPixmapItem>
#include <QPainter>
#include <QKeyEvent>
#include <QCloseEvent>

#include <QTimer>
#include <QJsonDocument>
#include <QMessageBox>

#include "link.h"

class RPGDB;
class MapGraphicsItem;


struct cached_map{
    QImage img;
    QList<link> links;
};


namespace Ui {
class MapConnectionDialog;
}

//edits the map connections of Pokemon Essentials (PBS/map_connections.txt, Data/map_connections.dat)
//a connection is [map1, side1, position1, map2, side2, position2]: position1 on side1 of map1 touches position2 on side2 of map2
class MapConnectionDialog : public QWidget
{
    Q_OBJECT

public:
    explicit MapConnectionDialog(RPGDB *db, QWidget *parent = nullptr);
    ~MapConnectionDialog();

    void keyPressEvent(QKeyEvent *e) override {
        if(e->key() == Qt::Key_Escape)
            this->close();
    }
    void closeEvent(QCloseEvent *e) override;

    void list_maps();
    void mark_maps();
    void display_maps(int id, bool center = true);
    void update_table();

    MapGraphicsItem *render_map(int id);

    //a connection seen from the current map
    struct Side { int index; QString dir; int neighbour; int pos_self; int pos_neighbour; };
    QList<Side> connections_of(int map_id);
    void set_connection(int index, int map_id, QString dir, int neighbour, int shift);
    void shift_neighbour(int neighbour, int tiles);
    QString write_pbs_file();


signals:

public slots:
    void jump_to_item(int val);

private slots:
    void on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
    void on_button_ok_clicked();
    void on_button_cancel_clicked();

    void on_horizontalSlider_valueChanged(int value);

    void on_button_refresh_clicked();

    void on_button_add_clicked();
    void on_button_remove_clicked();

private:
    Ui::MapConnectionDialog *ui;

    QMap<int,cached_map> cached_maps;

    QJsonDocument connection_file;
    RPGDB *db;
    QHash<int,QTreeWidgetItem*> id_map;
    int current_id = -1;
    bool modified = false;
};

#endif // MAPCONNECTIONDIALOG_H
