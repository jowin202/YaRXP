#include "mapview.h"
#include "maprectangle.h"
#include "maptile.h"
#include "mapselectrectangle.h"
#include "events/eventdialog.h"
#include "dialogs/jsondialog.h"


#include "RXIO2/rpgdb.h"

MapView::MapView(QWidget *parent) : QGraphicsView(parent)
{
    this->setScene(new QGraphicsScene);
    this->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    this->setResizeAnchor(QGraphicsView::AnchorUnderMouse);

    this->opt.layer = 0;
    this->opt.current_and_below = false;
    //this->opt.dim = true;
    this->opt.mode = PEN;

    this->action_newevent.setText("New Event");
    this->action_newevent.setShortcut(Qt::Key_Enter);
    connect(&this->action_newevent, &QAction::triggered, [=]{ if (opt.mode == EVENT) this->edit_event_on_pos(opt.marked_tile,0);});
    this->action_editevent.setText("Edit Event");
    this->action_editevent.setShortcut(Qt::Key_Return);
    connect(&this->action_editevent, &QAction::triggered, [=]{ if (opt.mode == EVENT) this->edit_event_on_pos(opt.marked_tile,0);});
    this->addAction(&this->action_editevent); //return should work
    this->action_cut.setText("Cut");
    this->action_cut.setShortcut(QKeySequence(tr("Ctrl+X")));
    connect(&this->action_cut, SIGNAL(triggered()), this, SLOT(do_cut()));
    this->action_copy.setText("Copy");
    this->action_copy.setShortcut(QKeySequence(tr("Ctrl+C")));
    connect(&this->action_copy, SIGNAL(triggered()), this, SLOT(do_copy()));
    this->action_paste.setText("Paste");
    this->action_paste.setShortcut(QKeySequence(tr("Ctrl+V")));
    connect(&this->action_paste, SIGNAL(triggered()), this, SLOT(do_paste()));
    this->action_delete.setText("Delete");
    this->action_delete.setShortcut(Qt::Key_Delete); //also backspace from MainWindow
    connect(&this->action_delete, SIGNAL(triggered()), this, SLOT(do_delete()));
    this->action_set_start.setText("Set Starting Position");
    connect(&this->action_set_start, SIGNAL(triggered()), this, SLOT(do_set_start()));
    this->action_follow_teleport.setText("Follow Teleport");
    this->action_follow_teleport.setShortcut(Qt::Key_F12);
    this->addAction(&this->action_follow_teleport);
    connect(&this->action_follow_teleport, &QAction::triggered, [=]()
    {
        QJsonObject event = this->mc.event_on_pos(opt.marked_tile);
        for (int p = 0; p < event.value("@pages").toArray().count(); p++)
        {
            for (int c = 0; c < event.value("@pages").toArray().at(p).toObject().value("@list").toArray().count(); c++)
            {
                if (event.value("@pages").toArray().at(p).toObject().value("@list").toArray().at(c).toObject().value("@code").toInt() == 201
                        && event.value("@pages").toArray().at(p).toObject().value("@list").toArray().at(c).toObject().value("@parameters").toArray().at(0).toInt() == 0)
                {
                    //qDebug() << "Page" << p+1 << "Line" << c << event.value("@pages").toArray().at(p).toObject().value("@list").toArray().at(c).toObject().value("@parameters").toArray();
                    this->opt.marked_tile = QPoint(event.value("@pages").toArray().at(p).toObject().value("@list").toArray().at(c).toObject().value("@parameters").toArray().at(2).toInt(),
                                                   event.value("@pages").toArray().at(p).toObject().value("@list").toArray().at(c).toObject().value("@parameters").toArray().at(3).toInt());
                    emit jump_to_map(event.value("@pages").toArray().at(p).toObject().value("@list").toArray().at(c).toObject().value("@parameters").toArray().at(1).toInt());
                    return;
                }
            }
        }
    });
    this->action_goto_event.setText("Jump to Event");
    this->action_goto_event.setShortcut(QKeySequence(tr("Ctrl+E")));
    this->addAction(&this->action_goto_event);
    connect(&this->action_goto_event, &QAction::triggered, [=]()
    {
        bool ok;
        int val = QInputDialog::getInt(this, "Jump to Event", "Enter Event ID:", 1, 1, 9999,1,&ok);
        if (ok)
        {
            this->goto_event(val,false,0);
        }
    });

    connect(this, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(prepare_context_menu(QPoint)));

}

void MapView::setDB(RPGDB *db)
{
    this->db = db;
    this->mc.setDB(db);
    connect(db, &RPGDB::tileset_edit_started, this, &MapView::commit_selection);
    connect(db, &RPGDB::tileset_image_changed, this, &MapView::tileset_image_changed);
}

void MapView::tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping)
{
    bool is_current = mc.current_map_is_valid()
            && tilesets.contains(mc.get_jsonvalue("@tileset_id").toInt());

    if (!mapping.is_identity())
    {
        //an undo step can have another tileset than the map has now
        this->undo.transform([&](int, const QJsonObject &map) {
            return tilesets.contains(map.value("@tileset_id").toInt()) ? mapping.map(map) : map; });

        if (is_current)
            for (int i = 2; i < this->brush.length(); i++)
                this->brush[i] = mapping.id(this->brush.at(i));

        QSettings settings;
        //a copied map of this project knows its tileset: it gets the new tile ids like the other maps
        if (settings.value("copied_map_project").toString() == this->db->project_dir)
        {
            QJsonParseError error;
            const QJsonObject map = QJsonDocument::fromJson(settings.value("copied_map").toByteArray(), &error).object();
            if (error.error == QJsonParseError::NoError && tilesets.contains(map.value("@tileset_id").toInt()))
                settings.setValue("copied_map", QJsonDocument(mapping.map(map)).toJson(QJsonDocument::Compact));
        }

        //copied tiles do not know their tileset: drop them instead of pasting wrong tiles
        const QJsonArray tiles = QJsonDocument::fromJson(settings.value("copied_map_part").toByteArray()).array();
        for (int i = 2; i < tiles.count(); i++)
            if (mapping.id(tiles.at(i).toInt()) != tiles.at(i).toInt())
            {
                settings.remove("copied_map_part");
                break;
            }
        const QJsonArray pages = QJsonDocument::fromJson(settings.value("copied_event").toByteArray()).object().value("@pages").toArray();
        for (const QJsonValue &page : pages)
        {
            int id = page.toObject().value("@graphic").toObject().value("@tile_id").toInt();
            if (mapping.id(id) != id)
            {
                settings.remove("copied_event");
                break;
            }
        }
    }

    if (is_current)
    {
        mc.setMap(mc.get_current_map_id()); //loads the images
        this->scene()->update();
    }
}

void MapView::resize_map(const MapMove &move, int kinds)
{
    if (!mc.current_map_is_valid() || this->db == nullptr || move.map_id != mc.get_current_map_id()) return;
    if (move.old_width != mc.get_width() || move.old_height != mc.get_height()) return;
    if (move.width <= 0 || move.height <= 0 || (!move.moves() && !move.changes_size())) return;
    this->commit_selection(); //the tiles of a floating selection would be lost

    this->undo.push(move.map_id, mc.current_map()->object());
    this->mc.resize(move.dx, move.dy, move.width - move.old_width - move.dx, move.height - move.old_height - move.dy);
    if (kinds != 0 && move.moves())
    {
        this->move_references(move, kinds, 0);
        this->undo.set_also_changed(move.map_id, QJsonObject({{"move", move.to_json()}, {"kinds", kinds}}));
    }
    //the marked tile (events) stays on its event
    if (move.inside(move.moved(this->opt.marked_tile)))
        this->opt.marked_tile = move.moved(this->opt.marked_tile);
    this->redraw();
}

void MapView::move_references(const MapMove &move, int kinds, int skip_map)
{
    this->db->move_map_references(move, kinds, skip_map);
    //an older state of another map would bring the old positions back. The steps of the map
    //itself are states with its old size: they keep its old positions
    this->undo.transform([&](int map_id, const QJsonObject &map) {
        return map_id == move.map_id ? map : MapReferences::map(map, map_id, move, kinds); });
    this->scene()->update(); //the starting position
}

QImage MapView::map_image(int max_size)
{
    if (!mc.current_map_is_valid() || max_size <= 0) return QImage();
    const QRectF rect(0, 0, 32 * mc.get_width(), 32 * mc.get_height());
    const QSize size = rect.size().toSize().scaled(max_size, max_size, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    //all layers in full color, without the grid of the event mode and without the brush
    const int layer = this->opt.layer;
    const int mode = this->opt.mode;
    const bool brush_visible = this->rectangle != 0 && this->rectangle->isVisible();
    this->opt.layer = 2;
    this->opt.mode = PEN;
    if (this->rectangle != 0) this->rectangle->setVisible(false);
    this->scene()->render(&painter, QRectF(QPointF(0, 0), QSizeF(size)), rect);
    if (this->rectangle != 0) this->rectangle->setVisible(brush_visible);
    this->opt.layer = layer;
    this->opt.mode = mode;
    return image;
}

void MapView::set_mode(int mode)
{
    if (mode != SELECT)
        this->commit_selection(); //restore select rectangle to map
    bool changed = this->opt.mode != mode;
    this->opt.mode = mode;
    this->redraw();
    if (changed)
        emit mode_changed(mode);
}

void MapView::set_map(int id)
{
    //do not delete selection when changing map: put it down in the map it belongs to
    this->commit_selection();
    this->mc.setMap(id);
    this->redraw();
    this->undo.push(mc.get_current_map_id(),mc.current_map()->object(), true); //isFirst=true (only first load)
}

void MapView::close_map(bool clear_undo)
{
    //drop a floating selection without writing it back, the map might not exist anymore
    if (this->select_rectangle != 0)
    {
        this->scene()->removeItem(this->select_rectangle);
        delete this->select_rectangle;
        this->select_rectangle = 0;
    }
    this->is_moving = false;
    this->select_mouse_button_pressed = false;
    this->left_button_clicked = false;
    this->right_button_clicked = false;
    this->event_left_button_for_moving = false;

    this->mc.unset_map();
    this->scene()->clear();
    this->rectangle = 0;
    this->scene()->setSceneRect(0,0,0,0);
    if (clear_undo)
        this->undo.clear();
}

void MapView::set_layer(int layer)
{
    this->opt.layer = layer;
    this->scene()->update();
    //this->redraw();
    //TODO choose pen when leaving event mode
}

void MapView::set_current_and_below(bool val)
{
    this->opt.current_and_below = val;
    this->scene()->update();
}

void MapView::set_brush(QList<int> data)
{
    if (this->opt.mode != PEN && this->opt.mode != FLOOD) //flood fill keeps its mode, the brush is what it fills with
        this->set_mode(PEN);
    this->brush = data;
    this->rectangle_offset = QPoint(0,0);
    if (this->rectangle == 0)
        return;
    if (data.length() > 2)
        this->rectangle->setSize(data.at(0), data.at(1));
    this->rectangle->update();
}

void MapView::edit_event_on_pos(QPoint pos, int page)
{
    if (!mc.current_map_is_valid()) return;
    QJsonObject event = this->mc.event_on_pos(pos);
    if (event.keys().count() > 1)
    {
        EventDialog *dialog = new EventDialog(&this->mc, event);
        dialog->set_page(page);
        dialog->show();

        connect(dialog, &EventDialog::ok_clicked, this, [=](){ //emitted before the event is changed
            this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
        });
    }
    else
    {
        QJsonObject event_to_create = Factory().create_event(mc.get_next_event_id(),pos.x(),pos.y());
        EventDialog *dialog = new EventDialog(&this->mc, event_to_create); //create event
        dialog->show();

        connect(dialog, &EventDialog::ok_clicked, [=](){ //show created event
            this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
            MapTile *tile;
            if ( (tile = ((MapTile*)this->scene()->itemAt(32*opt.marked_tile,QTransform()))) != 0)
                tile->update();
        });
    }
}

void MapView::mouseMoveEvent(QMouseEvent *event)
{
    if (!mc.current_map_is_valid()) return;
    if (mapToScene(event->pos()).x() <= 0 || mapToScene(event->pos()).x() >= 32*mc.get_width()) return;
    if (mapToScene(event->pos()).y() <= 0 || mapToScene(event->pos()).y() >= 32*mc.get_height()) return;

    QPointF posf = mapToScene(event->pos());
    QPoint pos = QPoint((int)posf.x()/32, (int)posf.y()/32);
    if (pos == last_pos) return;
    this->last_pos = pos;

    emit mouse_over_coordinates(pos.x(), pos.y());

    if ((opt.mode == PEN || opt.mode == FLOOD) && this->rectangle != 0)
    {
        if (this->left_button_clicked && opt.mode == PEN)
        {
            QPoint rel_pos = pos - this->draw_from_pos;
            this->mc.put_elements_from_list(pos+rectangle_offset, rel_pos, this->brush, this->opt.layer, this->opt.layer);
        }
        else if (this->right_button_clicked)
        {
            QPoint topleft = QPoint(qMin(pos.x(),this->rightclick_from_pos.x()),qMin(pos.y(),this->rightclick_from_pos.y()));
            QPoint bottomright = QPoint(qMax(pos.x(),this->rightclick_from_pos.x()),qMax(pos.y(),this->rightclick_from_pos.y()));
            this->set_brush(this->mc.get_elements_in_rectangle(QRect(topleft,bottomright),opt.layer,opt.layer));
            last_valid_pos_in_draw_rectangle = pos;
            pos = topleft; //overwrite pos to topleft. rectangle should not move while rightclick
        }

        QPointF oldpos = rectangle->pos();
        rectangle->setPos(32*(pos+rectangle_offset));
        rectangle->update();
        //updates old position of rectangle (for scrolling)
        //-32 and +64 for autotiles (which updates tiles next to the current)
        this->scene()->update(oldpos.x()-32, oldpos.y()-32,rectangle->boundingRect().width()+64, rectangle->boundingRect().height()+64);
    }
    else if (opt.mode == SELECT)
    {
        if (this->select_rectangle == 0) return;

        if (!is_moving && this->select_mouse_button_pressed)
        {
            QPoint topleft = QPoint(qMin(pos.x(),this->select_click.x()),qMin(pos.y(),this->select_click.y()));
            this->select_rectangle->setSize(1+qAbs(pos.x()-this->select_click.x()),1+qAbs(pos.y()-this->select_click.y()));
            this->select_rectangle->setPos(32*topleft);
            this->select_rectangle->update();
        }
        else if (is_moving && this->select_mouse_button_pressed)
        {
            this->select_rectangle->setPos(32*(pos+select_rectangle_offset));
            this->select_rectangle->update();
        }
    }
}

void MapView::paintEvent(QPaintEvent *event)
{
    //the tiles use the map data, the events and the start position looked up
    //once here (each tile looked them up again: a scan of all events per tile)
    opt.has_tiles = mc.paint_data(&opt.values, &opt.width, &opt.height);
    opt.event_tiles = (opt.mode == EVENT) ? mc.event_tiles() : QSet<int>();
    opt.party_start = mc.party_start();
    opt.cached = true;
    QGraphicsView::paintEvent(event);
    opt.cached = false;
    opt.values = QJsonArray(); //no reference to the data between paints (copy on write)
}

void MapView::mousePressEvent(QMouseEvent *event)
{
    if (!mc.current_map_is_valid()) return;
    QPointF posf = mapToScene(event->pos());
    QPoint pos = QPoint((int)posf.x()/32, (int)posf.y()/32);


    if (opt.mode == SELECT && event->button() == Qt::RightButton)
        this->set_mode(PEN); //jump to pen if right click

    if (opt.mode == PEN || opt.mode == FLOOD)
    {
        if (mapToScene(event->pos()).x() <= 0 || mapToScene(event->pos()).x() >= 32*mc.get_width()) return;
        if (mapToScene(event->pos()).y() <= 0 || mapToScene(event->pos()).y() >= 32*mc.get_height()) return;

        if (this->rectangle == 0)
            return;
        if (event->button() == Qt::LeftButton && opt.mode == FLOOD)
        {
            QJsonObject before = mc.current_map()->object();
            if (this->mc.flood_fill(pos, this->brush, this->opt.layer))
            {
                this->undo.push(mc.get_current_map_id(), before);
                this->scene()->update();
            }
        }
        else if (event->button() == Qt::LeftButton)
        {
            this->left_button_clicked = true;
            this->draw_from_pos = pos;
            this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
            this->mc.put_elements_from_list(pos+rectangle_offset, QPoint(0,0), this->brush, this->opt.layer, this->opt.layer);
            this->rectangle->update();
        }
        else if (event->button() == Qt::RightButton)
        {
            this->rectangle->setPos(32*pos);
            this->right_button_clicked = true;
            this->rightclick_from_pos = pos;
            last_valid_pos_in_draw_rectangle = pos;
            this->set_brush(this->mc.get_elements_in_rectangle(QRect(pos.x(),pos.y(),1,1),this->opt.layer,this->opt.layer));
            this->rectangle->update();
        }
    }
    else if (opt.mode == SELECT)
    {
        this->select_mouse_button_pressed = true;

        if (this->select_rectangle != 0 && this->select_rectangle->pos_is_in_rectangle(pos))
        {
            //allow move rectangle
            this->is_moving = true;
            this->select_rectangle_offset = QPoint(this->select_rectangle->x()/32, this->select_rectangle->y()/32) - pos;
        }
        else if (this->select_rectangle != 0)
        {
            //put down (the undo step was made when the tiles were lifted)
            this->commit_selection();
        }

        if (this->select_rectangle == 0)
        {
            //create rectangle
            this->select_click = pos;
            this->select_rectangle = new MapSelectRectangle(&this->mc,0,0);
            this->scene()->addItem(this->select_rectangle);
        }
    }
    else if (opt.mode == EVENT)
    { 
        if (mapToScene(event->pos()).x() <= 0 || mapToScene(event->pos()).x() >= 32*mc.get_width()) return;
        if (mapToScene(event->pos()).y() <= 0 || mapToScene(event->pos()).y() >= 32*mc.get_height()) return;

        //marked tile
        MapTile *tile;
        QPoint prev_marked_tile = opt.marked_tile;
        this->opt.marked_tile = pos;
        if ( (tile = ((MapTile*)this->scene()->itemAt(32*pos,QTransform()))) != 0)
            tile->update();
        if ( (tile = ((MapTile*)this->scene()->itemAt(32*prev_marked_tile,QTransform()))) != 0)
            tile->update();

        if (event->button() == Qt::LeftButton)
        {
            QJsonObject event = this->mc.event_on_pos(pos);
            if (event.contains("RXClass"))
            {
                this->event_left_button_for_moving = true;
                this->event_moving_from_pos.setX(event.value("@x").toInt());
                this->event_moving_from_pos.setY(event.value("@y").toInt());
            }
        }
    }
}

void MapView::mouseReleaseEvent(QMouseEvent *event)
{
    QPointF posf = mapToScene(event->pos());
    QPoint pos = QPoint((int)posf.x()/32, (int)posf.y()/32);

    //always do this
    if (event->button() == Qt::LeftButton)
        this->left_button_clicked = false;
    if (event->button() == Qt::RightButton)
        this->right_button_clicked = false;


    if ((opt.mode == PEN || opt.mode == FLOOD) && event->button() == Qt::RightButton)
    {
        //then check if pos is valid, not for selection
        if (mapToScene(event->pos()).x() <= 0 || mapToScene(event->pos()).x() >= 32*mc.get_width()) return;
        if (mapToScene(event->pos()).y() <= 0 || mapToScene(event->pos()).y() >= 32*mc.get_height()) return;

        if (this->rectangle != 0)
            this->rectangle_offset = QPoint(this->rectangle->pos().x()/32,this->rectangle->pos().y()/32)-last_valid_pos_in_draw_rectangle;

        if (this->brush.length() > 2 && this->brush.at(0) == 1 && this->brush.at(1) == 1 && this->brush.length() == 3)
            emit one_tile_selected(this->brush.at(2));
    }
    else if (opt.mode == SELECT && this->select_rectangle != 0 && this->select_mouse_button_pressed)
    {
        this->select_mouse_button_pressed = false;
        if (!is_moving && this->select_rectangle->size().isEmpty())
        {
            //a click without dragging selects nothing (it only put down the selection before)
            this->kill_select_rectangle();
        }
        else if (!is_moving)
        {
            //selection rectangle
            QPoint topleft = QPoint(this->select_rectangle->x()/32, this->select_rectangle->y()/32);

            this->select_rectangle->set_brush(this->mc.get_elements_in_rectangle(QRect(topleft,this->select_rectangle->size()),0,2), &this->opt);
            this->select_rectangle->update();
            //the tiles are lifted out of the map: undo goes back to before the selection
            //(moving, deleting, putting down are one step together)
            this->undo.push(mc.get_current_map_id(),mc.current_map()->object());
            this->mc.delete_elements_in_rectangle(QRect(topleft,this->select_rectangle->size()),0,2);
        }
        this->is_moving = false;
    }

    if (opt.mode == EVENT)
    {
        if (event->button() == Qt::LeftButton && event_left_button_for_moving && this->event_moving_from_pos != pos)
        {
            //check if pos is valid, only when dropping
            if (mapToScene(event->pos()).x() <= 0 || mapToScene(event->pos()).x() >= 32*mc.get_width()) return;
            if (mapToScene(event->pos()).y() <= 0 || mapToScene(event->pos()).y() >= 32*mc.get_height()) return;

            QJsonObject obj = mc.current_map()->object(); //copy object before move
            if (this->mc.move_event(this->event_moving_from_pos, pos))
                this->undo.push(mc.get_current_map_id(), obj); //backup old obj
            MapTile *tile;
            if ( (tile = ((MapTile*)this->scene()->itemAt(32*event_moving_from_pos,QTransform()))) != 0)
                tile->update();
            if ( (tile = ((MapTile*)this->scene()->itemAt(32*pos,QTransform()))) != 0)
                tile->update();

            //marked tile
            QPoint prev_marked_tile = opt.marked_tile;
            this->opt.marked_tile = pos;
            if ( (tile = ((MapTile*)this->scene()->itemAt(32*prev_marked_tile,QTransform()))) != 0)
                tile->update();
        }
        this->event_left_button_for_moving = false; //always do this
    }
}

void MapView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!mc.current_map_is_valid()) return;
    if (mapToScene(event->pos()).x() <= 0 || mapToScene(event->pos()).x() >= 32*mc.get_width()) return;
    if (mapToScene(event->pos()).y() <= 0 || mapToScene(event->pos()).y() >= 32*mc.get_height()) return;

    QPointF posf = mapToScene(event->pos());
    QPoint pos = QPoint((int)posf.x()/32, (int)posf.y()/32);

    if (opt.mode == EVENT)
    {
        this->edit_event_on_pos(pos,0);
    }
}

void MapView::wheelEvent(QWheelEvent *event)
{
    if ((event->modifiers() & Qt::Modifier::CTRL) != 0)
    {
        if (event->angleDelta().y() > 0)
            emit zoom_in();
        else emit zoom_out();

        return;
    }
    event->accept();
    QGraphicsView::wheelEvent(event);
}

void MapView::goto_event(int id, bool open_dialog, int page)
{
    QJsonObject event = this->mc.event_by_id(id);
    if (event.contains("@x") && event.contains("@y"))
    {
        QPoint newpos(event.value("@x").toInt(), event.value("@y").toInt());
        MapTile *tile;
        QPoint prev_marked_tile = opt.marked_tile;
        this->opt.marked_tile = newpos;
        if ( (tile = ((MapTile*)this->scene()->itemAt(32*newpos,QTransform()))) != 0)
            tile->update();
        if ( (tile = ((MapTile*)this->scene()->itemAt(32*prev_marked_tile,QTransform()))) != 0)
            tile->update();

        this->centerOn(32*newpos);
        if (open_dialog)
            this->edit_event_on_pos(newpos,page);

    }
}

void MapView::redraw()
{
    if (this->select_rectangle != 0)
    {
        delete this->select_rectangle;
        this->select_rectangle = 0;
    }
    this->scene()->clear();
    this->rectangle = 0; //deleted by clear()

    for (int y = 0; y < mc.get_height(); y++)
    {
        for (int x = 0; x < mc.get_width(); x++)
        {
            MapTile *tile = new MapTile(&this->mc, QPoint(x,y), &opt);
            tile->setPos(QPoint(32*x,32*y));
            this->scene()->addItem(tile);
        }
    }
    this->scene()->setSceneRect(0,0,32*mc.get_width(),32*mc.get_height());

    if (opt.mode == PEN || opt.mode == FLOOD)
    {
        this->rectangle_offset = QPoint(0,0);
        int w = 1;
        int h = 1;
        if (brush.length() > 2)
        {
            w = brush.at(0);
            h = brush.at(1);
        }
        this->rectangle = new MapRectangle(w,h);
        this->scene()->addItem(this->rectangle);
    }
}

QJsonObject MapView::export_map_json(int map_id)
{
    bool is_current = mc.current_map_is_valid() && mc.get_current_map_id() == map_id;
    if (!is_current)
    {
        QJsonDocument *doc = this->db ? this->db->get_mapfile_by_id(map_id) : nullptr;
        return doc ? doc->object() : QJsonObject();
    }

    //a floating selection is not part of the map data yet
    this->commit_selection();
    return mc.current_map()->object();
}

QString MapView::import_map_json(int map_id, QJsonObject imported)
{
    bool is_current = mc.current_map_is_valid() && mc.get_current_map_id() == map_id;
    QJsonDocument *doc = this->db ? this->db->get_mapfile_by_id(map_id) : nullptr;
    if (doc == nullptr) return QString("Map %1 does not exist.").arg(map_id);
    if (is_current && this->select_rectangle != 0) //write a floating selection back first
    {
        this->select_rectangle->save_to_map();
        this->kill_select_rectangle();
    }

    //merge: keys of the import replace the ones of the map, all others are kept
    QJsonObject old_map = doc->object();
    QJsonObject map = old_map;
    //keys like "_context" or "layers_format" are no RPG::Map attributes and must not end up in the map file
    for (auto it = imported.begin(); it != imported.end(); ++it)
        if (it.key().startsWith('@'))
            map.insert(it.key(), it.value());

    int width = map.value("@width").toInt();
    int height = map.value("@height").toInt();
    if (width <= 0 || height <= 0)
        return "@width and @height have to be positive.";

    QJsonObject data = map.value("@data").toObject();
    if (imported.contains("@data"))
    {
        //size given only in @data -> take it over
        if (!imported.contains("@width")) { width = data.value("x").toInt(); map.insert("@width", width); }
        if (!imported.contains("@height")) { height = data.value("y").toInt(); map.insert("@height", height); }
    }
    if (data.value("x").toInt() != width || data.value("y").toInt() != height)
        return QString("Size of @data (%1 x %2) does not match @width/@height (%3 x %4).")
                .arg(data.value("x").toInt()).arg(data.value("y").toInt()).arg(width).arg(height);
    if (data.value("z").toInt() != 3)
        return QString("@data needs 3 layers, found %1.").arg(data.value("z").toInt());
    if (data.value("values").toArray().count() != width*height*3)
        return QString("@data contains %1 tiles, expected %2 (%3 x %4 x 3).")
                .arg(data.value("values").toArray().count()).arg(width*height*3).arg(width).arg(height);

    if (!map.value("@events").isObject())
        return "@events has to be an object (event id -> event).";
    QJsonObject events = map.value("@events").toObject();
    QJsonObject fixed_events;
    fixed_events.insert("RXClass", "dictionary");
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        bool ok;
        int id = it.key().toInt(&ok);
        if (!ok || id <= 0)
            return QString("Invalid event key \"%1\", keys have to be the event id.").arg(it.key());
        QJsonObject event = it.value().toObject();
        if (event.contains("@id") && event.value("@id").toInt() != id)
            return QString("Event \"%1\" has @id %2, the key has to be the same as @id.").arg(it.key()).arg(event.value("@id").toInt());
        event.insert("@id", id);
        int x = event.value("@x").toInt(-1);
        int y = event.value("@y").toInt(-1);
        if (x < 0 || y < 0 || x >= width || y >= height)
            return QString("Event %1 is outside of the map (%2,%3).").arg(id).arg(x).arg(y);
        fixed_events.insert(it.key(), JsonDialog::normalize_event(event));
    }
    map.insert("@events", fixed_events);

    //maps which have never been opened have no undo stack yet -> the old state becomes its first entry
    this->undo.push(map_id, old_map, true);
    this->undo.push(map_id, old_map);
    doc->setObject(map);
    if (is_current)
    {
        mc.setMap(map_id); //reload tileset images, the tileset might have changed
        this->redraw();
    }
    return QString();
}
