#ifndef MAPVIEW_H
#define MAPVIEW_H

#include <QObject>
#include <QWidget>
#include <QGraphicsView>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QDebug>
#include <QRect>
#include <QJsonObject>
#include <QJsonArray>
#include <QSettings>
#include <QSet>

#include <QAction>
#include <QMenu>
#include <QInputDialog>

#include "mapselectrectangle.h"
#include "maptile.h"
#include "undodb.h"

#include "RXIO2/rpgmapcontroller.h"
#include "RXIO2/rpgdb.h"

class MapSelectRectangle;
class MapRectangle;
class MapTile;


struct tile_options {
    int mode;
    int layer;
    bool current_and_below;
    //bool dim;
    QPoint marked_tile; //events

    //looked up once per paint of the view instead of once per tile
    //(scene()->render() does not set them: the tiles look up themselves)
    bool cached = false;
    bool has_tiles = false;
    QJsonArray values;
    int width = 0;
    int height = 0;
    QSet<int> event_tiles; //x + y * 65536
    QPoint party_start;
};

class MapView : public QGraphicsView
{
    Q_OBJECT
public:
    MapView(QWidget *parent);

    enum modes { PEN, SELECT, EVENT, FLOOD };

    void setDB(RPGDB *db);

    void set_mode(int mode);
    void set_map(int id);
    void set_layer(int layer);
    void set_current_and_below(bool val);

    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

    tile_options opt;


    //map tools
    enum {LEFT, RIGHT, UP, DOWN};
    void shift(int dir, int n)
    {
        if (!mc.current_map_is_valid()) return;
        this->commit_selection(); //the tiles of a floating selection would be lost
        this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
        if (dir == LEFT || dir == RIGHT) this->mc.shift_map(dir==LEFT ? -n : n,0);
        else if (dir == UP || dir == DOWN) this->mc.shift_map(0,dir==UP ? -n : n);
        this->redraw();
    }
    void extend(int dir,int n)
    {
        if (!mc.current_map_is_valid()) return;
        this->commit_selection(); //the tiles of a floating selection would be lost
        this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
        if (dir == RIGHT) this->mc.set_size(this->mc.get_width()+n,this->mc.get_height());
        else if (dir == DOWN) this->mc.set_size(this->mc.get_width(),this->mc.get_height()+n);
        else if (dir == LEFT) {this->mc.set_size(this->mc.get_width()+n,this->mc.get_height()); this->mc.shift_map(n,0);}
        else if (dir == UP) {this->mc.set_size(this->mc.get_width(),this->mc.get_height()+n); this->mc.shift_map(0,n);}
        this->redraw();
    }
    void crop(int dir, int n)
    {
        if (!mc.current_map_is_valid()) return;
        this->commit_selection(); //the tiles of a floating selection would be lost
        //at least one row/column has to remain
        if ((dir == LEFT || dir == RIGHT) && n >= this->mc.get_width()) return;
        if ((dir == UP || dir == DOWN) && n >= this->mc.get_height()) return;
        this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
        if (dir == RIGHT) this->mc.set_size(this->mc.get_width()-n,this->mc.get_height());
        else if (dir == DOWN) this->mc.set_size(this->mc.get_width(),this->mc.get_height()-n);
        else if (dir == LEFT) {this->mc.shift_map(-n,0); this->mc.set_size(this->mc.get_width()-n,this->mc.get_height()); }
        else if (dir == UP) {this->mc.shift_map(0,-n); this->mc.set_size(this->mc.get_width(),this->mc.get_height()-n);}
        this->redraw();
    }




    QList<int> get_brush() const { return this->brush; } //width, height, tile ids
    RPGMapController *get_mc() { return &this->mc; } //for editor dialog event handling in troops and common events

    //json export/import of a whole map (see JsonDialog); works for any map of the project,
    //not only the one which is currently open (changes can be undone when the map is opened)
    QJsonObject export_map_json(int map_id);
    QString import_map_json(int map_id, QJsonObject imported); //returns an error message, empty on success

    //the image of a tileset was edited: new images, new tile ids in the undo steps, the brush and the clipboard
    void tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping);

    //forget the current map (e.g. when it gets deleted or another project is opened)
    void close_map(bool clear_undo);
    //called before a map gets deleted
    void forget_map(int id)
    {
        if (mc.get_current_map_id() == id && mc.current_map_is_valid())
            this->close_map(false);
        this->undo.clear(id); //id might be reused for a new map
    }
signals:
    void mode_changed(int mode); //also when the view switches by itself (picking a tile switches to the pen)
    void zoom_in();
    void zoom_out();
    void one_tile_selected(int);
    void mouse_over_coordinates(int,int);
    void jump_to_map(int);

public slots:
    void goto_event(int id, bool open_dialog, int page);
    void redraw();
    void set_brush(QList<int> data);
    void do_copy()
    {
        if (!mc.current_map_is_valid()) return;
        if (opt.mode == SELECT && this->select_rectangle != 0)
        {
            QJsonArray array;
            for (int i = 0; i < this->select_rectangle->brush.length(); i++)
                array.append(this->select_rectangle->brush.at(i));
            QJsonDocument doc(array);
            QSettings settings;
            settings.setValue("copied_map_part", doc.toJson(QJsonDocument::Compact));
        }
        else if (opt.mode == EVENT)
        {
            QJsonObject ev = this->mc.event_on_pos(opt.marked_tile);
            if (ev.contains("RXClass"))
            {
                QJsonDocument doc(ev);
                QSettings settings;
                settings.setValue("copied_event", doc.toJson(QJsonDocument::Compact));
            }
        }
    }
    void do_cut()
    {
        this->do_copy();
        this->do_delete();
    }
    void do_delete()
    {
        if (!mc.current_map_is_valid()) return;
        if (opt.mode == EVENT)
        {
            QJsonObject ev = this->mc.event_on_pos(opt.marked_tile);
            if (ev.contains("RXClass"))
            {
                this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
                mc.remove_event_by_id(ev.value("@id").toInt());
            }

            MapTile *tile;
            if ( (tile = ((MapTile*)this->scene()->itemAt(32*opt.marked_tile,QTransform()))) != 0)
                tile->update();
        }
        else if (opt.mode == SELECT && this->select_rectangle != 0)
        {
            this->kill_select_rectangle();
        }
    }
    void do_paste()
    {
        if (!mc.current_map_is_valid()) return;
        if (opt.mode == SELECT || opt.mode == PEN)
        {
            QSettings settings;
            QJsonParseError err;
            QByteArray json = settings.value("copied_map_part").toByteArray();
            QJsonDocument doc = QJsonDocument::fromJson(json, &err);
            if (err.error != QJsonParseError::NoError) return;

            QList<int> data;
            const QJsonArray array = doc.array();
            for (const QJsonValue &v : array)
                data.append(v.toInt());
            //width, height and 3 layers of tiles
            if (data.length() < 2 || data.at(0) <= 0 || data.at(1) <= 0 || data.length() != 3*data.at(0)*data.at(1)+2)
                return;

            this->commit_selection(); //its undo step was made when it was lifted
            //the pasted tiles float until they are put down: one undo step for the paste
            this->undo.push(mc.get_current_map_id(),mc.current_map()->object());

            this->set_mode(SELECT);
            this->select_rectangle = new MapSelectRectangle(&this->mc,0,0);
            this->select_rectangle->setSize(data.at(0),data.at(1));
            this->select_rectangle->set_brush(data, &opt);
            this->select_rectangle->setPos(32*this->last_pos);
            this->scene()->addItem(this->select_rectangle);
        }
        else if (opt.mode == EVENT)
        {
            QSettings settings;
            QJsonDocument doc = QJsonDocument::fromJson(settings.value("copied_event").toByteArray());
            if (!doc.object().contains("RXClass"))
                return; //nothing (valid) copied
            if (!mc.event_on_pos(opt.marked_tile).contains("RXClass"))
            {
                int id = mc.get_next_event_id();
                QJsonObject ev = doc.object();
                ev.insert("@x", opt.marked_tile.x());
                ev.insert("@y", opt.marked_tile.y());
                ev.insert("@id", id);
                this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
                mc.set_event_by_id(id, ev);
                MapTile *tile;
                if ( (tile = ((MapTile*)this->scene()->itemAt(32*opt.marked_tile,QTransform()))) != 0)
                    tile->update();
            }
        }
    }
    //a floating selection (lifted or pasted tiles) is put down into the map,
    //before the map data is used (saving, map tools)
    void commit_selection()
    {
        if (this->select_rectangle == 0 || !mc.current_map_is_valid()) return;
        this->select_rectangle->save_to_map();
        this->kill_select_rectangle();
        //selected and put down at the same place: nothing to undo
        this->undo.drop_if_top(mc.get_current_map_id(), mc.current_map()->object());
        this->scene()->update();
    }
    void do_set_start()
    {
        if (!mc.current_map_is_valid() || this->db == nullptr) return;
        if (opt.mode != EVENT) return; //marked tile only exists in event mode
        if (opt.marked_tile.x() < 0 || opt.marked_tile.x() >= mc.get_width()) return;
        if (opt.marked_tile.y() < 0 || opt.marked_tile.y() >= mc.get_height()) return;
        this->db->set_start_position(mc.get_current_map_id(), opt.marked_tile.x(), opt.marked_tile.y());
        this->scene()->update(); //old marker (if on this map) and new marker
    }
    void do_undo()
    {
        if (!mc.current_map_is_valid()) return;
        QJsonObject obj = undo.pop(mc.get_current_map_id());
        if (obj.isEmpty())
            return;

        //a floating selection belongs to the state that is undone
        if (this->select_rectangle != 0)
            this->kill_select_rectangle();

        int old_width = mc.get_width();
        int old_height = mc.get_height();
        mc.current_map()->setObject(obj);
        if (old_width != mc.get_width() || old_height != mc.get_height())
            this->redraw(); //tiles have to be recreated
        else
            this->scene()->update();
    }
    void prepare_context_menu(QPoint pos)
    {
        if (!mc.current_map_is_valid()) return;
        if (mapToScene(pos).x() <= 0 || mapToScene(pos).x() >= 32*mc.get_width()) return;
        if (mapToScene(pos).y() <= 0 || mapToScene(pos).y() >= 32*mc.get_height()) return;
        if (opt.mode == EVENT)
        {
            QMenu menu;
            if (mc.event_on_pos(opt.marked_tile).contains("RXClass"))
                menu.addAction(&this->action_editevent);
            else
                menu.addAction(&this->action_newevent);
            menu.addSeparator();
            menu.addAction(&this->action_cut);
            menu.addAction(&this->action_copy);
            menu.addAction(&this->action_paste);
            menu.addAction(&this->action_delete);
            menu.addSeparator();
            menu.addAction(&this->action_set_start);
            menu.addAction(&this->action_follow_teleport);
            menu.addAction(&this->action_goto_event);
            menu.exec(this->mapToGlobal(pos));
        }
    }
    void edit_event_on_pos(QPoint pos, int page);



private:
    RPGDB *db = nullptr;
    RPGMapController mc;
    //int current_layer = 0;


    //draw rectangle
    MapRectangle *rectangle = 0;
    QList<int> brush;
    QPoint last_pos;
    QPoint draw_from_pos;
    QPoint rightclick_from_pos;
    QPoint rectangle_offset = QPoint(0,0);
    QPoint last_valid_pos_in_draw_rectangle; //needed for calculating rectangle offset
    bool left_button_clicked = false;
    bool right_button_clicked = false;


    //event mode
    QPoint event_moving_from_pos = QPoint(-1,-1);
    bool event_left_button_for_moving = false;


    //select rectangle
    MapSelectRectangle *select_rectangle = 0;
    QPoint select_click = QPoint(0,0);
    QPoint select_rectangle_offset = QPoint(0,0);
    bool select_mouse_button_pressed = false;
    bool is_moving = false;

    void kill_select_rectangle()
    {
        this->is_moving = false;
        this->scene()->removeItem(this->select_rectangle);
        this->scene()->update(this->select_rectangle->pos().x()-32,this->select_rectangle->pos().y()-32,32*this->select_rectangle->size().width()+64,32*this->select_rectangle->size().height()+64);
        //this->select_rectangle->update();
        delete this->select_rectangle;
        this->select_rectangle = 0;
    }

    QAction action_newevent;
    QAction action_editevent;
    QAction action_cut;
    QAction action_copy;
    QAction action_paste;
    QAction action_delete;
    QAction action_set_start;
    QAction action_follow_teleport;
    QAction action_goto_event;


    UndoDB undo;
};

#endif // MAPVIEW_H
