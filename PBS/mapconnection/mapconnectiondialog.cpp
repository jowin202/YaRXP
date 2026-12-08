#include "mapconnectiondialog.h"
#include "ui_mapconnectiondialog.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgmapinfocontroller.h"
#include "RXIO2/rpgmapcontroller.h"

#include "RXIO2/parser.h"
#include "RXIO2/writer.h"
#include "RXIO2/fileopener.h"
#include "RXIO2/rxexception.h"

#include <QComboBox>
#include <QSpinBox>
#include <QInputDialog>
#include <QSaveFile>
#include <QtMath>
#include <QFileInfo>
#include <QDateTime>
#include <QDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QCompleter>
#include <QHeaderView>
#include <algorithm>

#include "../pbsfactory.h"
#include "mapgraphicsitem.h"

static const QStringList SIDES = {"N", "E", "S", "W"};
static const QStringList SIDE_NAMES = {"North", "East", "South", "West"};

static QString opposite(const QString &dir)
{
    return SIDES.at((SIDES.indexOf(dir) + 2) % 4);
}

//"North" and "N" are both allowed in Essentials
static QString side_of(const QJsonValue &v)
{
    QString s = v.toString().left(1).toUpper();
    return SIDES.contains(s) ? s : QString("N");
}

MapConnectionDialog::MapConnectionDialog(RPGDB *db, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::MapConnectionDialog)
{
    ui->setupUi(this);
    this->db = db;
    this->setAttribute(Qt::WA_DeleteOnClose);

    QString filepath_connections = FileOpener(db->data_dir,"map_connections.dat").get_existing_file();
    QString pbs_path = FileOpener(FileOpener(db->project_dir, "PBS").get_existing_directory(), "map_connections.txt").get_existing_file();
    bool create_new = false;
    try
    {
        if (filepath_connections.isEmpty())
            throw RXException("Data/map_connections.dat does not exist.");
        Parser parser(&connection_file, filepath_connections, false, true);
        if (!connection_file.isArray())
            throw RXException("Data/map_connections.dat does not contain a list of connections.");
    }
    catch (const RXException &e)
    {
        //missing or corrupted: offer to create it (from the PBS file if there is one)
        QString question = e.message() + "\n\nCreate a new Data/map_connections.dat?";
        question += pbs_path.isEmpty() ? QString("\nIt will be empty.") : QString("\nIt will be filled from PBS/map_connections.txt.");
        if (!filepath_connections.isEmpty())
            question += "\nThe old file is kept as map_connections.dat.bak.";
        if (QMessageBox::question(this, "Map Connections", question) != QMessageBox::Yes)
        {
            QTimer::singleShot(0, this, &QWidget::close);
            return;
        }
        if (!filepath_connections.isEmpty())
        {
            QFile::remove(filepath_connections + ".bak");
            QFile::rename(filepath_connections, filepath_connections + ".bak");
        }
        filepath_connections = db->data_dir + "map_connections.dat";
        connection_file.setArray(QJsonArray());
        create_new = true;
    }

    //Essentials compiles the .dat from PBS/map_connections.txt if the text file is newer: then the text file counts
    if (!pbs_path.isEmpty() && (create_new || QFileInfo(pbs_path).lastModified() > QFileInfo(filepath_connections).lastModified()))
    {
        QJsonArray array;
        QFile f(pbs_path);
        if (f.open(QIODevice::ReadOnly))
        {
            for (QString line : QString::fromUtf8(f.readAll()).split('\n'))
            {
                line = line.remove(QChar(0xFEFF)).section('#', 0, 0).trimmed();
                QStringList v = line.split(',');
                if (v.count() < 6) continue;
                QJsonArray conn;
                conn << v.at(0).trimmed().toInt() << side_of(v.at(1).trimmed()) << v.at(2).trimmed().toInt()
                     << v.at(3).trimmed().toInt() << side_of(v.at(4).trimmed()) << v.at(5).trimmed().toInt();
                array.append(conn);
            }
            connection_file.setArray(array);
            if (!create_new)
                this->setWindowTitle(this->windowTitle() + " (from PBS/map_connections.txt, it is newer than the .dat)");
        }
    }
    if (create_new)
    {
        try
        {
            Writer writer(&connection_file, filepath_connections, false, true);
        }
        catch (const RXException &e)
        {
            QMessageBox::critical(this, "Map Connections", "Could not create the file: " + e.message());
            QTimer::singleShot(0, this, &QWidget::close);
            return;
        }
    }

    this->ui->graphicsView->setScene(new QGraphicsScene(this));
    this->ui->graphicsView->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    this->ui->graphicsView->setResizeAnchor(QGraphicsView::AnchorUnderMouse);
    this->ui->graphicsView->setBackgroundBrush(QColor(60, 60, 60));
    connect(this->ui->graphicsView, &ConnectedMapView::zoom_in, this, [=](){ this->ui->horizontalSlider->setValue(this->ui->horizontalSlider->value()+10);});
    connect(this->ui->graphicsView, &ConnectedMapView::zoom_out, this, [=](){ this->ui->horizontalSlider->setValue(this->ui->horizontalSlider->value()-10);});
    this->on_horizontalSlider_valueChanged(this->ui->horizontalSlider->value());

    this->ui->table_connections->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    this->ui->splitter->setStretchFactor(1, 1);
    this->ui->splitter->setSizes({220, 700, 330});
    this->ui->button_add->setEnabled(false);
    this->ui->button_remove->setEnabled(false);

    this->list_maps();
    this->mark_maps();
    this->ui->treeWidget->hideColumn(1);
    this->ui->treeWidget->hideColumn(2);
}

MapConnectionDialog::~MapConnectionDialog()
{
    delete ui;
}

void MapConnectionDialog::closeEvent(QCloseEvent *e)
{
    if (this->modified)
    {
        QMessageBox::StandardButton answer = QMessageBox::question(this, "Map Connections", "Save the changed map connections?",
                                                                   QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel)
        {
            e->ignore();
            return;
        }
        if (answer == QMessageBox::Save)
        {
            this->on_button_ok_clicked();
            if (this->modified) //saving failed
            {
                e->ignore();
                return;
            }
        }
    }
    QWidget::closeEvent(e);
}

void MapConnectionDialog::list_maps()
{
    RPGMapInfoController mic = RPGMapInfoController(db);
    QJsonArray toplevel_maps = mic.get_toplevel_maps();
    QJsonArray non_toplevel_maps = mic.get_child_maps();

    for (int i = 0; i < toplevel_maps.count(); i++)
    {
        QStringList columns;
        columns << toplevel_maps.at(i).toObject().value("@name").toString();
        columns << QString::number(toplevel_maps.at(i).toObject().value("@order").toInt()).rightJustified(3,'0');
        columns << QString::number(toplevel_maps.at(i).toObject().value("id").toInt());
        QTreeWidgetItem *item = new QTreeWidgetItem(columns);
        this->ui->treeWidget->addTopLevelItem(item);
        this->id_map.insert(toplevel_maps.at(i).toObject().value("id").toInt(), item);
        this->ui->treeWidget->expandItem(item);
    }


    while(non_toplevel_maps.count() > 0)
    {
        int cnt1 = non_toplevel_maps.count();
        for (int i = 0; i < non_toplevel_maps.count(); i++)
        {
            if (this->id_map.contains(non_toplevel_maps.at(i).toObject().value("@parent_id").toInt()))
            {
                QStringList columns;
                columns << non_toplevel_maps.at(i).toObject().value("@name").toString();
                columns << QString::number(non_toplevel_maps.at(i).toObject().value("@order").toInt()).rightJustified(3,'0');
                columns << QString::number(non_toplevel_maps.at(i).toObject().value("id").toInt());
                QTreeWidgetItem *item = new QTreeWidgetItem(columns);
                this->id_map.value(non_toplevel_maps.at(i).toObject().value("@parent_id").toInt())->addChild(item);
                this->id_map.insert(non_toplevel_maps.at(i).toObject().value("id").toInt(), item);
                this->ui->treeWidget->expandItem(item);
                non_toplevel_maps.removeAt(i--); //do this at the end

            }
        }
        int cnt2 = non_toplevel_maps.count();
        if (cnt1 == cnt2)
            break; //break here if parent_id loop
    }
    this->ui->treeWidget->sortItems(1,Qt::SortOrder::AscendingOrder);
}


//maps with connections are shown in bold
void MapConnectionDialog::mark_maps()
{
    QSet<int> maps;
    for (const QJsonValue &v : connection_file.array())
        maps << v.toArray().at(0).toInt() << v.toArray().at(3).toInt();
    for (auto it = id_map.constBegin(); it != id_map.constEnd(); ++it)
    {
        QFont font = it.value()->font(0);
        font.setBold(maps.contains(it.key()));
        it.value()->setFont(0, font);
    }
}

QList<MapConnectionDialog::Side> MapConnectionDialog::connections_of(int map_id)
{
    QList<Side> result;
    QJsonArray array = connection_file.array();
    for (int i = 0; i < array.count(); i++)
    {
        QJsonArray conn = array.at(i).toArray();
        if (conn.count() < 6) continue;
        if (conn.at(0).toInt() == map_id)
            result.append({i, side_of(conn.at(1)), conn.at(3).toInt(), conn.at(2).toInt(), conn.at(5).toInt()});
        else if (conn.at(3).toInt() == map_id)
            result.append({i, side_of(conn.at(4)), conn.at(0).toInt(), conn.at(5).toInt(), conn.at(2).toInt()});
    }
    return result;
}

//sets connection index (-1: new) seen from map_id: the neighbour is on side dir, moved by shift tiles along the edge
void MapConnectionDialog::set_connection(int index, int map_id, QString dir, int neighbour, int shift)
{
    QJsonArray array = connection_file.array();
    QJsonArray old = index >= 0 ? array.at(index).toArray() : QJsonArray();
    //keep the position on this map, the neighbour position follows from the shift
    int pos_self = 0;
    bool map_first = true;
    if (old.count() >= 6)
    {
        map_first = old.at(0).toInt() == map_id;
        pos_self = map_first ? old.at(2).toInt() : old.at(5).toInt();
    }
    int pos_neighbour = pos_self - shift;

    QJsonArray conn;
    if (map_first)
        conn << map_id << dir << pos_self << neighbour << opposite(dir) << pos_neighbour;
    else
        conn << neighbour << opposite(dir) << pos_neighbour << map_id << dir << pos_self;
    if (index >= 0)
        array.replace(index, conn);
    else
        array.append(conn);
    connection_file.setArray(array);
    this->modified = true;
}

//a neighbour of the current map was dragged along the edge
void MapConnectionDialog::shift_neighbour(int neighbour, int tiles)
{
    for (const Side &s : connections_of(current_id))
    {
        if (s.neighbour != neighbour) continue;
        this->set_connection(s.index, current_id, s.dir, neighbour, s.pos_self - s.pos_neighbour + tiles);
        break;
    }
    this->update_table();
    this->display_maps(current_id, false);
}

void MapConnectionDialog::update_table()
{
    RPGMapInfoController mic(db);
    QTableWidget *table = this->ui->table_connections;
    table->setRowCount(0);
    if (current_id < 0) return;
    this->ui->label_title->setText(QString("<b>%1 (%2)</b> is connected to:").arg(mic.get_name(current_id)).arg(current_id));

    QList<int> map_ids = id_map.keys();
    std::sort(map_ids.begin(), map_ids.end());

    QList<Side> sides = connections_of(current_id);
    table->setRowCount(sides.count());
    for (int r = 0; r < sides.count(); r++)
    {
        const Side s = sides.at(r);

        QComboBox *combo_side = new QComboBox;
        combo_side->addItems(SIDE_NAMES);
        combo_side->setCurrentIndex(SIDES.indexOf(s.dir));
        table->setCellWidget(r, 0, combo_side);

        QComboBox *combo_map = new QComboBox;
        for (int id : map_ids)
            if (id != current_id)
                combo_map->addItem(QString("%1 (%2)").arg(mic.get_name(id)).arg(id), id);
        combo_map->setCurrentIndex(combo_map->findData(s.neighbour));
        if (combo_map->currentIndex() < 0) //map does not exist anymore
        {
            combo_map->addItem(QString("missing map (%1)").arg(s.neighbour), s.neighbour);
            combo_map->setCurrentIndex(combo_map->count() - 1);
        }
        table->setCellWidget(r, 1, combo_map);

        QSpinBox *spin_shift = new QSpinBox;
        spin_shift->setRange(-999, 999);
        spin_shift->setValue(s.pos_self - s.pos_neighbour);
        spin_shift->setToolTip(s.dir == "N" || s.dir == "S" ? "Tiles the connected map is moved to the right" : "Tiles the connected map is moved down");
        table->setCellWidget(r, 2, spin_shift);

        //rebuilding the table deletes these widgets: apply changes after the signal
        auto apply = [=]() {
            QString dir = SIDES.at(combo_side->currentIndex());
            int neighbour = combo_map->currentData().toInt();
            int shift = spin_shift->value();
            QTimer::singleShot(0, this, [=]() {
                this->set_connection(s.index, current_id, dir, neighbour, shift);
                this->mark_maps();
                this->update_table();
                this->ui->table_connections->selectRow(r);
                this->display_maps(current_id, false);
            });
        };
        connect(combo_side, &QComboBox::currentIndexChanged, this, apply);
        connect(combo_map, &QComboBox::currentIndexChanged, this, apply);
        connect(spin_shift, &QSpinBox::editingFinished, this, [=]() { if (spin_shift->value() != s.pos_self - s.pos_neighbour) apply(); });
    }
    table->resizeColumnToContents(0);
    table->resizeColumnToContents(2);
    this->ui->button_remove->setEnabled(sides.count() > 0);
    if (sides.isEmpty())
        this->ui->label_title->setText(QString("<b>%1 (%2)</b> has no connections yet. Click \"Add Connection...\" to connect it to a neighbouring map.").arg(mic.get_name(current_id)).arg(current_id));
}

void MapConnectionDialog::display_maps(int id, bool center)
{
    this->ui->graphicsView->scene()->clear();

    MapGraphicsItem *new_map = 0;
    MapGraphicsItem *selected_map = this->render_map(id);
    if (selected_map == 0) return;
    selected_map->setPos(0,0);
    selected_map->set_highlight(true);
    this->ui->graphicsView->scene()->addItem(selected_map);

    //direct neighbours can be dragged along the shared edge
    QHash<int,int> neighbour_axis;
    for (const Side &s : connections_of(id))
        neighbour_axis.insert(s.neighbour, (s.dir == "N" || s.dir == "S") ? MapGraphicsItem::AXIS_X : MapGraphicsItem::AXIS_Y);

    QMap<int,QRect> processed_maps;
    processed_maps.insert(id, QRect(0,0,selected_map->width(),selected_map->height()));

    bool changed = false;
    do
    {
        changed = false;
        for (int i = 0; i < connection_file.array().count(); i++)
        {
            QJsonArray conn = connection_file.array().at(i).toArray();
            if (conn.count() < 6) continue;
            int new_map_id;
            int delta;
            QRect neightbour;
            QString direction;
            if (processed_maps.contains(conn.at(0).toInt()) && !processed_maps.contains(conn.at(3).toInt()))
            {
                direction = side_of(conn.at(1));
                new_map_id = conn.at(3).toInt();
                neightbour = processed_maps.value(conn.at(0).toInt());
                delta = 32*(conn.at(2).toInt()-conn.at(5).toInt());
            }
            else if (!processed_maps.contains(conn.at(0).toInt()) && processed_maps.contains(conn.at(3).toInt()))
            {
                direction = side_of(conn.at(4));
                new_map_id = conn.at(0).toInt();
                neightbour = processed_maps.value(conn.at(3).toInt());
                delta = 32*(conn.at(5).toInt()-conn.at(2).toInt());
            }
            else continue;
            changed = true;

            new_map = this->render_map(new_map_id);
            if (new_map == 0)
            {
                processed_maps.insert(new_map_id, QRect()); //missing map, do not try again
                continue;
            }

            QPoint pos;
            if (direction == "N")
                pos = QPoint(neightbour.left()+delta, neightbour.top()-new_map->height());
            else if (direction == "W")
                pos = QPoint(neightbour.left()-new_map->width(), neightbour.top()+delta);
            else if (direction == "E")
                pos = QPoint(neightbour.left()+neightbour.width(), neightbour.top()+delta);
            else
                pos = QPoint(neightbour.left()+delta, neightbour.top()+neightbour.height());

            new_map->setPos(pos);
            new_map->set_drag_axis(neighbour_axis.value(new_map_id, MapGraphicsItem::AXIS_NONE));
            processed_maps.insert(new_map_id, QRect(pos,QSize(new_map->width(),new_map->height())));

            this->ui->graphicsView->scene()->addItem(new_map);
        }
    }
    while (changed);

    QRect scene_rect;
    for (const QRect &r : processed_maps)
        if (!r.isNull()) scene_rect = scene_rect.united(r);
    this->ui->graphicsView->scene()->setSceneRect(scene_rect.adjusted(-320, -320, 320, 320));
    this->ui->graphicsView->scene()->update();
    if (center)
    {
        QTimer::singleShot(1, this, [=](){
            this->ui->graphicsView->centerOn(selected_map->width()/2, selected_map->height()/2);
        });
    }
}

MapGraphicsItem *MapConnectionDialog::render_map(int id)
{
    QJsonDocument *map_doc = db->get_mapfile_by_id(id);
    if (map_doc == nullptr)
        return 0;
    QJsonObject map = map_doc->object();
    if (map.value("RXClass").toString() != "RPG::Map")
        return 0;

    QJsonObject tileset = db->get_tileset_by_id(map.value("@tileset_id").toInt());
    if (tileset.value("RXClass").toString() != "RPG::Tileset")
        return 0;

    MapGraphicsItem *result = new MapGraphicsItem();
    QImage img;

    if (cached_maps.contains(id))
    {
        img = cached_maps.value(id).img;
        for (int i = 0; i < cached_maps.value(id).links.count(); i++)
            result->addLink(cached_maps.value(id).links.at(i).rect,cached_maps.value(id).links.at(i).dest);
    }
    else
    {
        cached_map current_map;
        RPGMapController mc;
        mc.setDB(db);
        mc.setMap(id);

        QJsonObject map_events = map.value("@events").toObject();
        QJsonObject map_data = map.value("@data").toObject();
        int width = map_data.value("x").toInt();
        int height = map_data.value("y").toInt();

        img = QImage(width*32,height*32,QImage::Format_ARGB32_Premultiplied);
        QPainter painter;
        painter.begin(&img);
        painter.fillRect(0,0,img.width(), img.height(), Qt::black);
        for (int z = 0; z < 3; z++)
        {
            for (int y = 0; y < height; y++)
            {
                for (int x = 0; x < width; x++)
                {
                    int pos = x + y * width + height*width * z;
                    painter.drawImage(32*x,32*y,mc.get_tile_from_id(map_data.value("values").toArray().at(pos).toInt()));
                }
            }
        }

        //clickable links
        painter.setOpacity(0.5);
        foreach (const QString &key, map_events.keys()) {
            if (key == "RXClass") continue;
            QJsonObject event = map_events.value(key).toObject();
            QJsonArray pages = event.value("@pages").toArray();
            bool has_teleport = false;
            for (int p = 0; p < pages.count(); p++)
            {
                QJsonArray event_list = pages.at(p).toObject().value("@list").toArray();
                for (int e = 0; e < event_list.count(); e++)
                {
                    if (event_list.at(e).toObject().value("@code").toInt() == 201)
                    {
                        has_teleport = true;
                        result->addLink(QRect(32*event.value("@x").toInt(),32*event.value("@y").toInt(), 32,32),
                                        event_list.at(e).toObject().value("@parameters").toArray().at(1).toInt());
                        link l;
                        l.dest = event_list.at(e).toObject().value("@parameters").toArray().at(1).toInt();
                        l.rect = QRect(32*event.value("@x").toInt(),32*event.value("@y").toInt(), 32,32);
                        current_map.links.append(l);
                    }
                }
            }
            if (has_teleport)
            {
                painter.fillRect(32*event.value("@x").toInt(),32*event.value("@y").toInt(), 32,32, Qt::blue);
            }
        }
        painter.end();
        current_map.img = img;
        cached_maps.insert(id, current_map);
    }


    result->setImage(img, id);
    result->set_name(QString("%1 (%2)").arg(RPGMapInfoController(db).get_name(id)).arg(id));

    //queued: the item is deleted when the view is rebuilt
    connect(result, &MapGraphicsItem::mouse_clicked, this, &MapConnectionDialog::jump_to_item, Qt::QueuedConnection);
    connect(result, &MapGraphicsItem::dragged, this, &MapConnectionDialog::shift_neighbour, Qt::QueuedConnection);
    return result;
}


void MapConnectionDialog::jump_to_item(int val)
{
    QList<QTreeWidgetItem*> items = this->ui->treeWidget->findItems(QString::number(val),Qt::MatchExactly|Qt::MatchRecursive,2);
    if (items.length() > 0)
    {
        this->ui->treeWidget->setCurrentItem(items.at(0));
    }
}

void MapConnectionDialog::on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    Q_UNUSED(previous);
    if (current == nullptr) return;
    this->current_id = current->text(2).toInt();
    this->ui->button_add->setEnabled(true);
    this->update_table();
    this->display_maps(this->current_id);
}

//writes PBS/map_connections.txt like Pokemon Essentials does, returns its path ("" if there is no PBS folder)
QString MapConnectionDialog::write_pbs_file()
{
    QString pbs_path = FileOpener(db->project_dir, "PBS").get_existing_directory();
    if (pbs_path.isEmpty())
        return "";

    RPGMapInfoController mic(db);
    QString text = QString(QChar(0xFEFF)) + "# See the documentation on the wiki to learn how to edit this file.\r\n";
    text += "#-------------------------------\r\n";
    for (const QJsonValue &v : connection_file.array())
    {
        QJsonArray conn = v.toArray();
        if (conn.count() < 6) continue;
        text += QString("# %1 (%2) - %3 (%4)\r\n").arg(mic.get_name(conn.at(0).toInt())).arg(conn.at(0).toInt())
                                                   .arg(mic.get_name(conn.at(3).toInt())).arg(conn.at(3).toInt());
        text += QString("%1,%2,%3,%4,%5,%6\r\n").arg(conn.at(0).toInt()).arg(side_of(conn.at(1))).arg(conn.at(2).toInt())
                                                 .arg(conn.at(3).toInt()).arg(side_of(conn.at(4))).arg(conn.at(5).toInt());
    }

    QString path = QDir(pbs_path).filePath("map_connections.txt");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        throw RXException("Could not open " + path + " for writing: " + file.errorString());
    file.write(text.toUtf8());
    if (!file.commit())
        throw RXException("Could not write " + path + ": " + file.errorString());
    return path;
}

void MapConnectionDialog::on_button_ok_clicked()
{
    //connections Essentials refuses
    QStringList problems;
    QSet<QPair<int,int>> pairs;
    for (const QJsonValue &v : connection_file.array())
    {
        QJsonArray conn = v.toArray();
        int a = conn.at(0).toInt(), b = conn.at(3).toInt();
        if (a == b)
            problems << QString("Map %1 is connected to itself").arg(a);
        if (!id_map.contains(a) || !id_map.contains(b))
            problems << QString("Map %1 or %2 does not exist").arg(a).arg(b);
        if (pairs.contains(qMakePair(qMin(a,b), qMax(a,b))))
            problems << QString("Maps %1 and %2 are connected twice").arg(a).arg(b);
        pairs.insert(qMakePair(qMin(a,b), qMax(a,b)));
    }
    if (!problems.isEmpty()
            && QMessageBox::warning(this, "Map Connections", problems.join("\n") + "\n\nSave anyway?", QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;

    try
    {
        //the PBS text file first: Essentials recompiles the .dat if a PBS file is newer
        QString pbs_path = this->write_pbs_file();
        Writer writer(&connection_file, db->data_dir + "map_connections.dat", false, true);
        this->modified = false;

        QString message = "Saved " + QDir::toNativeSeparators(db->data_dir + "map_connections.dat");
        if (!pbs_path.isEmpty())
            message += "\nand " + QDir::toNativeSeparators(pbs_path);
        QMessageBox::information(this, "Map Connections", message);
    }
    catch (const RXException &e)
    {
        QMessageBox::critical(this, "Map Connections", "Saving failed: " + e.message());
    }
}


void MapConnectionDialog::on_button_cancel_clicked()
{
    this->close();
}


void MapConnectionDialog::on_horizontalSlider_valueChanged(int value)
{
    qreal scale = qPow(qreal(2), (value - 250) / qreal(50));

    QTransform matrix;
    matrix.scale(scale,scale);
    this->ui->graphicsView->setTransform(matrix);
}


void MapConnectionDialog::on_button_refresh_clicked()
{
    this->cached_maps.clear();
    if (this->current_id > 0)
        this->display_maps(this->current_id, false); //dont center view
}


void MapConnectionDialog::on_button_add_clicked()
{
    if (current_id < 0) return;
    RPGMapInfoController mic(db);
    QList<int> map_ids = id_map.keys();
    std::sort(map_ids.begin(), map_ids.end());
    QStringList names;
    QList<int> ids;
    for (int id : map_ids)
        if (id != current_id)
        {
            names << QString("%1 (%2)").arg(mic.get_name(id)).arg(id);
            ids << id;
        }

    //side: the first free one
    QList<Side> sides = connections_of(current_id);
    QString dir = "N";
    for (const QString &d : SIDES)
    {
        bool used = false;
        for (const Side &s : sides) if (s.dir == d) used = true;
        if (!used) { dir = d; break; }
    }

    QDialog dialog(this);
    dialog.setWindowTitle("Add Connection");
    QFormLayout *form = new QFormLayout(&dialog);
    QComboBox *combo_map = new QComboBox;
    combo_map->addItems(names);
    combo_map->setEditable(true);
    combo_map->setInsertPolicy(QComboBox::NoInsert);
    combo_map->completer()->setFilterMode(Qt::MatchContains);
    combo_map->completer()->setCompletionMode(QCompleter::PopupCompletion);
    QComboBox *combo_side = new QComboBox;
    combo_side->addItems(SIDE_NAMES);
    combo_side->setCurrentIndex(SIDES.indexOf(dir));
    form->addRow(QString("Connect %1 to:").arg(mic.get_name(current_id)), combo_map);
    form->addRow("on its side:", combo_side);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || combo_map->findText(combo_map->currentText()) < 0)
        return;

    this->set_connection(-1, current_id, SIDES.at(combo_side->currentIndex()), ids.at(combo_map->findText(combo_map->currentText())), 0);
    this->mark_maps();
    this->update_table();
    this->ui->table_connections->selectRow(this->ui->table_connections->rowCount() - 1);
    this->display_maps(current_id, false);
}


void MapConnectionDialog::on_button_remove_clicked()
{
    int row = this->ui->table_connections->currentRow();
    QList<Side> sides = connections_of(current_id);
    if (row < 0 || row >= sides.count())
    {
        QMessageBox::information(this, "Remove Connection", "Select a connection in the table first.");
        return;
    }
    QJsonArray array = connection_file.array();
    array.removeAt(sides.at(row).index);
    connection_file.setArray(array);
    this->modified = true;
    this->mark_maps();
    this->update_table();
    this->display_maps(current_id, false);
}
