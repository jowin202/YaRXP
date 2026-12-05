#include "importdialog.h"
#include "ui_importdialog.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/fileopener.h"
#include "RXIO2/rpgmapcontroller.h"
#include "RXIO2/rpgmapinfocontroller.h"
#include "RXIO2/rxexception.h"

#include "RXIO2/autotileset.h"

#include "tilesetcompare.h"
#include "tilepickerdialog.h"
#include "eventreferencecheck.h"

#include <QMenu>
#include <QMouseEvent>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QShortcut>

ImportDialog::ImportDialog(RPGDB *db, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ImportDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose);
    new QShortcut(QKeySequence(Qt::Key_Escape), this, this, &QWidget::close);
    this->db = db;
    this->db->fill_combo(this->ui->combo_tileset,RPGDB::TILESETS, true, 3);
    this->ui->combo_tileset->setCurrentIndex(0);
    connect(this->ui->combo_tileset, &QComboBox::currentIndexChanged, this, [=](){
        //an adjusted map only fits the tileset it was adjusted to
        this->reset_adjustment("Not adjusted yet: the right side shows the original tile ids with the selected tileset.");
        this->display_maps();
    });

    this->ui->treeWidget->hideColumn(1);
    this->ui->treeWidget->hideColumn(2);

    this->ui->splitter_2->setSizes(QList<int>() << 100 << 500);

    connect(this->ui->scrollArea->verticalScrollBar(), SIGNAL(valueChanged(int)), this->ui->scrollArea_2->verticalScrollBar(), SLOT(setValue(int)));
    connect(this->ui->scrollArea->horizontalScrollBar(), SIGNAL(valueChanged(int)), this->ui->scrollArea_2->horizontalScrollBar(), SLOT(setValue(int)));
    connect(this->ui->scrollArea_2->verticalScrollBar(), SIGNAL(valueChanged(int)), this->ui->scrollArea->verticalScrollBar(), SLOT(setValue(int)));
    connect(this->ui->scrollArea_2->horizontalScrollBar(), SIGNAL(valueChanged(int)), this->ui->scrollArea->horizontalScrollBar(), SLOT(setValue(int)));

    //click on the converted map -> choose a replacement tile
    this->ui->label_after->installEventFilter(this);
}

ImportDialog::~ImportDialog()
{
    delete ui;
    delete this->secondary_db;
}

int ImportDialog::target_tileset_id()
{
    return this->ui->combo_tileset->currentData().toInt();
}

void ImportDialog::list_maps()
{
    RPGMapInfoController mic = RPGMapInfoController(secondary_db);
    QJsonArray toplevel_maps = mic.get_toplevel_maps();
    QJsonArray non_toplevel_maps = mic.get_child_maps();

    for (int i = 0; i < toplevel_maps.count(); i++)
    {
        QStringList columns;
        columns << toplevel_maps.at(i).toObject().value("@name").toString();
        columns << QString::number(toplevel_maps.at(i).toObject().value("@order").toInt()).rightJustified(3,'0');
        columns << QString::number(toplevel_maps.at(i).toObject().value("id").toInt());
        QTreeWidgetItem *item = new QTreeWidgetItem(columns);
        //item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        //item->setCheckState(0, Qt::Unchecked);
        this->ui->treeWidget->addTopLevelItem(item);
        this->id_map.insert(toplevel_maps.at(i).toObject().value("id").toInt(), item);
        this->ui->treeWidget->expandItem(item);
        if (this->id == toplevel_maps.at(i).toObject().value("id").toInt())
        {
            this->ui->treeWidget->setCurrentItem(item);
            this->ui->treeWidget->scrollToItem(item);
            this->on_treeWidget_currentItemChanged(item, 0);
        }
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
                //item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                //item->setCheckState(0, Qt::Unchecked);
                this->id_map.value(non_toplevel_maps.at(i).toObject().value("@parent_id").toInt())->addChild(item);
                this->id_map.insert(non_toplevel_maps.at(i).toObject().value("id").toInt(), item);
                this->ui->treeWidget->expandItem(item);
                if (this->id == non_toplevel_maps.at(i).toObject().value("id").toInt())
                {
                    this->ui->treeWidget->setCurrentItem(item);
                    this->ui->treeWidget->scrollToItem(item);
                    this->on_treeWidget_currentItemChanged(item, 0);
                }
                non_toplevel_maps.removeAt(i--); //do this at the end

            }
        }
        int cnt2 = non_toplevel_maps.count();
        if (cnt1 == cnt2)
            break; //break here if parent_id loop
    }
    this->ui->treeWidget->sortItems(1,Qt::SortOrder::AscendingOrder);
    this->ui->treeWidget->resizeColumnToContents(0);
}

void ImportDialog::display_maps()
{
    if (secondary_db == 0)
        return;

    if (secondary_db->get_mapfile_by_id(id) == 0)
        return;
    if (map.value("RXClass").toString() != "RPG::Map")
        return;

    this->draw_map_to_label(secondary_db,this->ui->label_before,
                            secondary_db->get_tileset_by_id(map.value("@tileset_id").toInt()),
                            map);

    this->draw_map_to_label(db,this->ui->label_after,
                            db->get_tileset_by_id(this->target_tileset_id()),
                            adjusted_map, this->marks);
}

void ImportDialog::draw_map_to_label(RPGDB *currentdb, QLabel *target, QJsonObject tileset, QJsonObject map, QVector<int> marks)
{
    QJsonObject map_data = map.value("@data").toObject();
    int width = map_data.value("x").toInt(10);
    int height = map_data.value("y").toInt(10);
    QJsonArray values = map_data.value("values").toArray();

    QImage tileset_img = FileOpener(currentdb->tileset_dir,tileset.value("@tileset_name").toString()).get_image();
    QImage autotiles_img = this->get_autotiles_image(currentdb,tileset);


    QImage img(width*32,height*32,QImage::Format_ARGB32_Premultiplied);

    QPainter painter(&img);
    painter.fillRect(0,0,img.width(), img.height(), Qt::black);
    for (int z = 0; z < 3; z++)
    {
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                int pos = x + y * width + height*width * z;
                int id = values.at(pos).toInt();
                if (id < 0x180 && id >= 48)
                {
                    //autotiles
                    painter.drawImage(32*x,32*y,autotiles_img.copy(32*(id % 8), 32*(id / 8), 32, 32));
                }
                else if (id >= 0x180)
                {
                    id -= 0x180;
                    painter.drawImage(32*x,32*y,tileset_img.copy(32*(id % 8), 32*(id / 8), 32, 32));
                }
            }
        }
    }

    //events with a tile as graphic
    QJsonObject events = map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
    {
        QJsonObject event = it.value().toObject();
        int id = event.value("@pages").toArray().at(0).toObject().value("@graphic").toObject().value("@tile_id").toInt();
        if (id < 0x180) continue;
        id -= 0x180;
        painter.drawImage(32*event.value("@x").toInt(), 32*event.value("@y").toInt(),
                          tileset_img.copy(32*(id % 8), 32*(id / 8), 32, 32));
    }

    //yellow: similar but visibly different, blue: passability differs, red: no fitting tile
    if (marks.count() == width * height)
    {
        painter.setBrush(Qt::NoBrush);
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                int mark = marks.at(x + y * width);
                if (mark == MARK_NONE) continue;
                QColor color = mark == MARK_POOR ? QColor(255, 0, 0) : mark == MARK_PASSAGE ? QColor(0, 140, 255) : QColor(255, 200, 0);
                painter.setPen(QPen(color, 2, mark == MARK_PASSAGE ? Qt::DashLine : Qt::SolidLine));
                painter.drawRect(32 * x + 1, 32 * y + 1, 30, 30);
            }
        }
    }

    painter.end();
    target->setPixmap(QPixmap::fromImage(img));
}

QImage ImportDialog::get_autotiles_image(RPGDB *currentdb, QJsonObject tileset)
{
    QImage result(8*32,6*32*8, QImage::Format_ARGB32_Premultiplied);

    for (int y = 0; y < result.height(); y++)
        for (int x = 0; x < result.width(); x++)
            result.setPixelColor(x,y,QColor(0,0,0,0));

    QPainter painter(&result);

    QJsonArray autotile_names = tileset.value("@autotile_names").toArray();

    for (int i = 0; i < 7; i++)
    {
        painter.drawImage(0,6*32*(i+1),Autotileset(FileOpener(currentdb->autotiles_dir, autotile_names.at(i).toString()).get_image()).get_full_tileset());
    }
    painter.end();
    return result;
}

void ImportDialog::on_button_browse_clicked()
{
    QSettings settings;

    QString name = QFileDialog::getOpenFileName(this, "Choose Project", settings.value("import_path").toString(), "RPG Maker Project Files (*.rxproj);;Data Files(*.rxdata)");
    if (name == "")
        return;
    settings.setValue("import_path", name);

    QFileInfo fi(name);
    RPGDB *loaded = new RPGDB;
    try
    {
        loaded->load_project(fi.absoluteDir().path());
    }
    catch (const RXException &e)
    {
        delete loaded;
        QMessageBox::critical(this, "Import Map", "Could not open project:\n" + e.message());
        return;
    }

    delete this->secondary_db;
    this->secondary_db = loaded;
    this->ui->line_location->setText(name);

    //maps of the previous project
    this->ui->treeWidget->clear();
    this->id_map.clear();
    this->map = QJsonObject();
    this->adjusted_map = QJsonObject();
    this->ui->label_before->clear();
    this->ui->label_after->clear();
    this->reset_adjustment("Choose a map.");

    this->list_maps();
}


void ImportDialog::on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    Q_UNUSED(previous);
    if (current == nullptr || secondary_db == 0) return;
    this->id = current->text(2).toInt();
    if (secondary_db->get_mapfile_by_id(id) == 0) return;
    this->map = secondary_db->get_mapfile_by_id(id)->object();
    this->reset_adjustment("Not adjusted yet: the right side shows the original tile ids with the selected tileset.");
    this->display_maps();
}

void ImportDialog::reset_adjustment(QString text)
{
    this->adjusted = false;
    this->mapping.clear();
    this->scores.clear();
    this->overrides.clear();
    this->passage_mismatch.clear();
    this->marks.clear();
    this->adjusted_map = this->map;
    this->ui->button_add_missing->setEnabled(false);
    this->ui->label_result->setText(text);
}

int ImportDialog::effective_id(int source_id) const
{
    if (this->overrides.contains(source_id)) return this->overrides.value(source_id);
    if (this->adjusted && source_id >= 48) return this->mapping.value(source_id, source_id);
    return source_id;
}

int ImportDialog::effective_score(int source_id) const
{
    if (source_id < 48 || this->overrides.contains(source_id) || !this->adjusted) return 0;
    return this->scores.value(source_id, 0);
}

QList<int> ImportDialog::used_source_ids() const
{
    QSet<int> ids;
    for (const QJsonValue &v : this->map.value("@data").toObject().value("values").toArray())
        if (v.toInt() >= 48) ids.insert(v.toInt());
    QJsonObject events = this->map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
        for (const QJsonValue &page : it.value().toObject().value("@pages").toArray())
        {
            int id = page.toObject().value("@graphic").toObject().value("@tile_id").toInt();
            if (id >= 0x180) ids.insert(id);
        }
    QList<int> list = ids.values();
    std::sort(list.begin(), list.end());
    return list;
}

void ImportDialog::rebuild_adjusted()
{
    QJsonObject data = this->map.value("@data").toObject();
    QJsonArray values = data.value("values").toArray();
    for (int i = 0; i < values.count(); i++)
        values[i] = this->effective_id(values.at(i).toInt());
    data.insert("values", values);
    this->adjusted_map = this->map;
    this->adjusted_map.insert("@data", data);

    //tiles as event graphics
    QJsonObject events = this->map.value("@events").toObject();
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QJsonArray pages = event.value("@pages").toArray();
        for (int p = 0; p < pages.count(); p++)
        {
            QJsonObject page = pages.at(p).toObject();
            QJsonObject graphic = page.value("@graphic").toObject();
            if (graphic.value("@tile_id").toInt() < 0x180) continue;
            graphic.insert("@tile_id", this->effective_id(graphic.value("@tile_id").toInt()));
            page.insert("@graphic", graphic);
            pages[p] = page;
        }
        event.insert("@pages", pages);
        it.value() = event;
    }
    this->adjusted_map.insert("@events", events);

    //passability: compare the passage bits (4 directions) of source and target tile
    this->passage_mismatch.clear();
    QJsonArray source_passages = secondary_db->get_tileset_by_id(this->map.value("@tileset_id").toInt())
            .value("@passages").toObject().value("values").toArray();
    QJsonArray target_passages = db->get_tileset_by_id(this->target_tileset_id())
            .value("@passages").toObject().value("values").toArray();
    for (int source_id : this->used_source_ids())
    {
        int target_id = this->effective_id(source_id);
        if ((source_passages.at(source_id).toInt() & 0x0f) != (target_passages.at(target_id).toInt() & 0x0f))
            this->passage_mismatch.insert(source_id);
    }

    //marks and statistics per cell (worst layer counts)
    int width = data.value("x").toInt();
    int height = data.value("y").toInt();
    QJsonArray source_values = this->map.value("@data").toObject().value("values").toArray();
    this->marks = QVector<int>(width * height, MARK_NONE);
    int exact = 0, good = 0, rough = 0, poor = 0, manual = 0, passage = 0;
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            int mark = MARK_NONE;
            for (int z = 0; z < 3; z++)
            {
                int source_id = source_values.at(x + y * width + z * width * height).toInt();
                if (source_id < 48) continue;
                int score = this->effective_score(source_id);
                if (this->overrides.contains(source_id)) manual++;
                else if (score == 0) exact++;
                else if (score <= TilesetCompare::GOOD) good++;
                else if (score <= TilesetCompare::ROUGH) rough++;
                else poor++;

                if (score > TilesetCompare::ROUGH) mark = qMax(mark, (int)MARK_POOR);
                else if (this->passage_mismatch.contains(source_id)) { mark = qMax(mark, (int)MARK_PASSAGE); passage++; }
                else if (score > TilesetCompare::GOOD) mark = qMax(mark, (int)MARK_ROUGH);
            }
            this->marks[x + y * width] = mark;
        }
    }

    //counted per tile (a cell can have up to 3 layers)
    QString text = QString("Tiles: %1 identical, %2 very similar, %3 similar (yellow), %4 without fitting tile (red)")
            .arg(exact).arg(good).arg(rough).arg(poor);
    if (manual > 0) text += QString(", %1 chosen by hand").arg(manual);
    text += QString(", %1 with different passability (blue). Click a tile on the right to replace it.").arg(passage);
    this->ui->label_result->setText(text);
    this->ui->button_add_missing->setEnabled(poor > 0);
}

void ImportDialog::on_button_adjust_clicked()
{
    if (secondary_db == 0 || secondary_db->get_mapfile_by_id(id) == 0) return;
    if (map.value("RXClass").toString() != "RPG::Map")
        return;

    QJsonObject tileset_orig = secondary_db->get_tileset_by_id(map.value("@tileset_id").toInt());
    QJsonObject tileset_new = db->get_tileset_by_id(this->target_tileset_id());

    if (tileset_orig.value("RXClass").toString() != "RPG::Tileset" || tileset_new.value("RXClass").toString() != "RPG::Tileset")
        return;

    QImage tileset_img_orig = FileOpener(secondary_db->tileset_dir,tileset_orig.value("@tileset_name").toString()).get_image();
    QImage tileset_img_new = FileOpener(db->tileset_dir,tileset_new.value("@tileset_name").toString()).get_image();

    QImage autotiles_new = this->get_autotiles_image(db,tileset_new);
    QImage autotiles_orig = this->get_autotiles_image(secondary_db,tileset_orig);


    TilesetCompare *compare = new TilesetCompare(tileset_img_new, tileset_img_orig, autotiles_new, autotiles_orig, map);
    connect(compare, SIGNAL(progress_start(int)), this->ui->progressBar, SLOT(setMaximum(int)));
    connect(compare, SIGNAL(progress(int)), this->ui->progressBar, SLOT(setValue(int)));
    this->ui->button_adjust->setEnabled(false);
    this->ui->label_result->setText("Comparing tiles ...");
    int map_id = this->id;
    int tileset_id = this->target_tileset_id();
    connect(compare, &TilesetCompare::has_result, this, [=](QJsonObject mapping, QJsonObject scores)
    {
        if (map_id != this->id || tileset_id != this->target_tileset_id()) return; //selection changed meanwhile

        this->mapping.clear();
        this->scores.clear();
        for (auto it = mapping.constBegin(); it != mapping.constEnd(); ++it)
            this->mapping.insert(it.key().toInt(), it.value().toInt());
        for (auto it = scores.constBegin(); it != scores.constEnd(); ++it)
            this->scores.insert(it.key().toInt(), it.value().toInt());
        this->adjusted = true; //manual corrections are kept
        this->rebuild_adjusted();
        this->display_maps();
    });
    connect(compare, &QThread::finished, this, [=](){ this->ui->button_adjust->setEnabled(true); });
    connect(compare, SIGNAL(finished()), compare, SLOT(deleteLater()));
    compare->start();
}

// ---------------------------------------------------------------------------
// manual correction
// ---------------------------------------------------------------------------

bool ImportDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this->ui->label_after && event->type() == QEvent::MouseButtonPress && this->secondary_db != 0)
    {
        QPoint pos = static_cast<QMouseEvent*>(event)->position().toPoint();
        int width = this->map.value("@width").toInt();
        int height = this->map.value("@height").toInt();
        if (pos.x() >= 0 && pos.y() >= 0 && pos.x() < 32 * width && pos.y() < 32 * height)
            this->choose_replacement(pos.x() / 32, pos.y() / 32);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

QImage ImportDialog::source_tile_image(int id)
{
    QJsonObject tileset = secondary_db->get_tileset_by_id(this->map.value("@tileset_id").toInt());
    if (id >= 0x180)
    {
        QImage img = FileOpener(secondary_db->tileset_dir, tileset.value("@tileset_name").toString()).get_image();
        id -= 0x180;
        return img.copy(32 * (id % 8), 32 * (id / 8), 32, 32);
    }
    QImage autotiles = this->get_autotiles_image(secondary_db, tileset);
    return autotiles.copy(32 * (id % 8), 32 * (id / 8), 32, 32);
}

static QString score_text(int score)
{
    if (score == 0) return "identical";
    if (score <= TilesetCompare::GOOD) return "very similar";
    if (score <= TilesetCompare::ROUGH) return "similar";
    return "no fitting tile";
}

void ImportDialog::choose_replacement(int x, int y)
{
    int width = this->map.value("@width").toInt();
    int height = this->map.value("@height").toInt();
    QJsonArray values = this->map.value("@data").toObject().value("values").toArray();

    QList<int> layers;
    for (int z = 0; z < 3; z++)
        if (values.at(x + y * width + z * width * height).toInt() >= 48)
            layers.append(z);
    if (layers.isEmpty()) return;

    //several layers: let the user choose, the worst one first
    int layer = layers.first();
    if (layers.count() > 1)
    {
        std::sort(layers.begin(), layers.end(), [&](int a, int b){
            return this->effective_score(values.at(x + y * width + a * width * height).toInt())
                    > this->effective_score(values.at(x + y * width + b * width * height).toInt());
        });
        QMenu menu;
        for (int z : layers)
        {
            int source_id = values.at(x + y * width + z * width * height).toInt();
            QAction *action = menu.addAction(QIcon(QPixmap::fromImage(this->source_tile_image(source_id))),
                                             QString("Layer %1: tile %2 (%3)").arg(z + 1).arg(source_id)
                                             .arg(this->overrides.contains(source_id) ? QString("chosen by hand")
                                                                                       : score_text(this->effective_score(source_id))));
            action->setData(z);
        }
        QAction *chosen = menu.exec(QCursor::pos());
        if (chosen == nullptr) return;
        layer = chosen->data().toInt();
    }

    int source_id = values.at(x + y * width + layer * width * height).toInt();
    int count = 0;
    for (const QJsonValue &v : values)
        if (v.toInt() == source_id || (source_id < 0x180 && v.toInt() >= 48 && v.toInt() < 0x180 && v.toInt() / 48 == source_id / 48))
            count++;

    QString info = QString("Tile %1 of layer %2 at (%3,%4)%5, used on %6 cells.\nCurrently: %7.\n\nChoose the replacement in tileset \"%8\".")
            .arg(source_id).arg(layer + 1).arg(x).arg(y)
            .arg(source_id < 0x180 ? QString(" (autotile, all shapes are replaced)") : QString())
            .arg(count)
            .arg(this->overrides.contains(source_id) ? QString("chosen by hand") : score_text(this->effective_score(source_id)))
            .arg(db->get_tileset_by_id(this->target_tileset_id()).value("@name").toString());

    TilePickerDialog picker(db, this->target_tileset_id(), this->source_tile_image(source_id), info, this->effective_id(source_id), this);
    if (picker.exec() != QDialog::Accepted || picker.selected_id() < 0) return;
    int chosen = picker.selected_id();

    if (source_id < 0x180)
    {
        //autotile: all 48 shapes; autotile -> autotile keeps the shape
        int group = source_id / 48;
        for (int shape = 0; shape < 48; shape++)
        {
            bool to_autotile = chosen >= 48 && chosen < 0x180;
            this->overrides.insert(48 * group + shape, to_autotile ? 48 * (chosen / 48) + shape : chosen);
        }
    }
    else
        this->overrides.insert(source_id, chosen);

    this->rebuild_adjusted();
    this->display_maps();
}

// ---------------------------------------------------------------------------
// add missing tiles to the tileset
// ---------------------------------------------------------------------------

//resizes a Table (passages, priorities, terrain tags) to n entries and sets values
static QJsonObject resize_table(QJsonObject table, int n, const QHash<int,int> &set)
{
    QJsonArray values = table.value("values").toArray();
    while (values.count() < n) values.append(0);
    while (values.count() > n) values.removeLast();
    for (auto it = set.constBegin(); it != set.constEnd(); ++it)
        if (it.key() < n) values[it.key()] = it.value();
    table.insert("values", values);
    table.insert("x", n);
    table.insert("y", 1);
    table.insert("z", 1);
    if (!table.contains("RXClass")) table.insert("RXClass", "Table");
    if (!table.contains("shitty_num")) table.insert("shitty_num", 1);
    return table;
}

static QString unique_file_name(QString dir, QString base, QString suffix)
{
    QString name = base;
    for (int i = 2; QFile::exists(QDir(dir).filePath(name + suffix)); i++)
        name = QString("%1_%2").arg(base).arg(i);
    return name;
}

static QByteArray file_hash(QString path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QByteArray();
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

QString ImportDialog::add_missing_tiles(bool as_copy, int *added_tiles, int *added_autotiles, QStringList *skipped)
{
    int tileset_id = this->target_tileset_id();
    QJsonObject target = db->get_tileset_by_id(tileset_id);
    QJsonObject source = secondary_db->get_tileset_by_id(this->map.value("@tileset_id").toInt());

    QString image_path = FileOpener(db->tileset_dir, target.value("@tileset_name").toString()).get_image_path();
    QImage target_img = QImage(image_path);
    if (target_img.isNull()) return "The graphic of the tileset could not be loaded.";
    if (!as_copy && !image_path.endsWith(".png", Qt::CaseInsensitive))
        return "The tileset graphic is no PNG file, please create a copy instead.";
    QImage source_img = FileOpener(secondary_db->tileset_dir, source.value("@tileset_name").toString()).get_image();

    //what is missing
    QList<int> tiles;
    QList<int> groups;
    for (int source_id : this->used_source_ids())
    {
        if (this->overrides.contains(source_id) || this->effective_score(source_id) <= TilesetCompare::ROUGH) continue;
        if (source_id >= 0x180) tiles.append(source_id);
        else if (!groups.contains(source_id / 48)) groups.append(source_id / 48);
    }

    QJsonArray sp = source.value("@passages").toObject().value("values").toArray();
    QJsonArray spr = source.value("@priorities").toObject().value("values").toArray();
    QJsonArray st = source.value("@terrain_tags").toObject().value("values").toArray();
    QHash<int,int> passages, priorities, terrain;
    QHash<int,int> new_overrides;

    //regular tiles: appended below the tileset
    int old_rows = target_img.height() / 32;
    int new_rows = (tiles.count() + 7) / 8;
    QImage img(256, 32 * (old_rows + new_rows), QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(0, 0, target_img.convertToFormat(QImage::Format_ARGB32));
    for (int k = 0; k < tiles.count(); k++)
    {
        int s = tiles.at(k) - 0x180;
        int t = 0x180 + 8 * old_rows + k;
        painter.drawImage(32 * (k % 8), 32 * (old_rows + k / 8), source_img.copy(32 * (s % 8), 32 * (s / 8), 32, 32));
        passages.insert(t, sp.at(tiles.at(k)).toInt());
        priorities.insert(t, spr.at(tiles.at(k)).toInt());
        terrain.insert(t, st.at(tiles.at(k)).toInt());
        new_overrides.insert(tiles.at(k), t);
    }
    painter.end();

    //autotiles: into free slots
    QJsonArray target_autotiles = target.value("@autotile_names").toArray();
    QJsonArray source_autotiles = source.value("@autotile_names").toArray();
    QList<QPair<QString,QString>> files_to_copy; //source path, target path
    for (int group : groups)
    {
        QString name = source_autotiles.at(group - 1).toString();
        int slot = -1;
        for (int i = 0; i < 7 && slot < 0; i++)
            if (target_autotiles.at(i).toString().isEmpty()) slot = i;
        if (slot < 0)
        {
            skipped->append(QString("Autotile \"%1\" (no free autotile slot)").arg(name));
            continue;
        }

        QString source_path = FileOpener(secondary_db->autotiles_dir, name).get_image_path();
        if (source_path.isEmpty())
        {
            skipped->append(QString("Autotile \"%1\" (graphic not found)").arg(name));
            continue;
        }
        //same name already here: reuse it if it is the same file, otherwise use a new name
        QString existing = FileOpener(db->autotiles_dir, name).get_image_path();
        if (!existing.isEmpty() && file_hash(existing) != file_hash(source_path))
            name = unique_file_name(db->autotiles_dir, name + "_import", "." + QFileInfo(source_path).suffix());
        if (existing.isEmpty() || name != source_autotiles.at(group - 1).toString())
            files_to_copy.append({source_path, QDir(db->autotiles_dir).filePath(name + "." + QFileInfo(source_path).suffix())});

        target_autotiles[slot] = name;
        for (int shape = 0; shape < 48; shape++)
        {
            int s = 48 * group + shape, t = 48 * (slot + 1) + shape;
            passages.insert(t, sp.at(s).toInt());
            priorities.insert(t, spr.at(s).toInt());
            terrain.insert(t, st.at(s).toInt());
            new_overrides.insert(s, t);
        }
        (*added_autotiles)++;
    }
    *added_tiles = tiles.count();
    if (new_overrides.isEmpty()) return "Nothing could be added.";

    //write the graphics
    QString tileset_name = target.value("@tileset_name").toString();
    if (as_copy)
    {
        tileset_name = unique_file_name(db->tileset_dir, tileset_name + "_import", ".png");
        image_path = QDir(db->tileset_dir).filePath(tileset_name + ".png");
    }
    if (new_rows > 0 || as_copy)
        if (!img.save(image_path, "PNG"))
            return "Could not write " + image_path;
    for (const auto &file : files_to_copy)
        if (!QFile::copy(file.first, file.second))
            return "Could not copy " + file.first;

    //tileset data
    int n = 0x180 + 8 * (old_rows + new_rows);
    target.insert("@passages", resize_table(target.value("@passages").toObject(), n, passages));
    target.insert("@priorities", resize_table(target.value("@priorities").toObject(), n, priorities));
    target.insert("@terrain_tags", resize_table(target.value("@terrain_tags").toObject(), n, terrain));
    target.insert("@autotile_names", target_autotiles);

    if (as_copy)
    {
        target.insert("@tileset_name", tileset_name);
        target.insert("@name", target.value("@name").toString() + " (import)");
        int new_id = db->add_tileset(target);
        target.insert("@id", new_id);
        db->set_tileset(new_id, target);

        //select the copy without resetting the adjustment (ids of existing tiles are the same)
        QSignalBlocker blocker(this->ui->combo_tileset);
        db->fill_combo(this->ui->combo_tileset, RPGDB::TILESETS, true, 3);
        this->ui->combo_tileset->setCurrentIndex(this->ui->combo_tileset->findData(new_id));
    }
    else
        db->set_tileset(tileset_id, target);

    for (auto it = new_overrides.constBegin(); it != new_overrides.constEnd(); ++it)
        this->overrides.insert(it.key(), it.value());
    return QString();
}

void ImportDialog::on_button_add_missing_clicked()
{
    if (!this->adjusted || secondary_db == 0) return;
    QString name = db->get_tileset_by_id(this->target_tileset_id()).value("@name").toString();

    QMessageBox box(QMessageBox::Question, "Add Missing Tiles",
        QString("The tiles without a fitting counterpart (red) are added to the tileset \"%1\", "
                "with their passability, priority and terrain tag. Missing autotiles are put into free autotile slots.\n\n"
                "Extend: the tiles are appended at the end of the tileset graphic, existing tiles do not change.\n"
                "Copy: a new tileset \"%1 (import)\" with its own graphic is created.\n\n"
                "The graphic files are written immediately, the tileset data when the project is saved.").arg(name),
        QMessageBox::Cancel, this);
    QPushButton *extend = box.addButton("Extend \"" + name + "\"", QMessageBox::AcceptRole);
    QPushButton *copy = box.addButton("Create Copy", QMessageBox::AcceptRole);
    box.exec();
    if (box.clickedButton() != extend && box.clickedButton() != copy) return;

    int added_tiles = 0, added_autotiles = 0;
    QStringList skipped;
    QString error = this->add_missing_tiles(box.clickedButton() == copy, &added_tiles, &added_autotiles, &skipped);
    if (!error.isEmpty())
    {
        QMessageBox::critical(this, "Add Missing Tiles", error);
        return;
    }

    this->rebuild_adjusted();
    this->display_maps();
    QString text = QString("Added %1 tiles and %2 autotiles.").arg(added_tiles).arg(added_autotiles);
    if (!skipped.isEmpty()) text += "\n\nNot added:\n" + skipped.join("\n");
    QMessageBox::information(this, "Add Missing Tiles", text);
}

// ---------------------------------------------------------------------------
// import
// ---------------------------------------------------------------------------

bool ImportDialog::confirm_events(QJsonObject *map_to_import)
{
    EventReferenceCheck check(secondary_db, db);
    check.check_map(*map_to_import);
    if (!check.has_issues()) return true;

    QMessageBox box(QMessageBox::Warning, "Import Map",
                    "The events of this map refer to things that are different in this project:\n\n"
                    + check.summary() + "\n\nSee details for the affected events.",
                    QMessageBox::Cancel, this);
    box.setDetailedText(check.details());
    QCheckBox *copy_files = nullptr;
    if (check.missing_file_count() > 0)
    {
        copy_files = new QCheckBox(QString("Copy the %1 missing graphic/audio files").arg(check.missing_file_count()));
        copy_files->setChecked(true);
        box.setCheckBox(copy_files);
    }
    QPushButton *import = box.addButton("Import", QMessageBox::AcceptRole);
    QPushButton *without_events = box.addButton("Import without Events", QMessageBox::AcceptRole);
    box.exec();

    if (box.clickedButton() == without_events)
    {
        QJsonObject events;
        events.insert("RXClass", "dictionary");
        map_to_import->insert("@events", events);
        return true;
    }
    if (box.clickedButton() != import) return false;

    if (copy_files != nullptr && copy_files->isChecked())
    {
        QStringList errors;
        check.copy_missing_files(&errors);
        if (!errors.isEmpty())
            QMessageBox::warning(this, "Import Map", errors.join("\n"));
    }
    return true;
}

void ImportDialog::create_map(QJsonObject map_to_import)
{
    RPGMapInfoController mic(db);
    int new_id = mic.get_lowest_available_id();
    mic.create_map_from_object(new_id, map_to_import);
    mic.set_name(new_id, this->ui->treeWidget->currentItem() ? this->ui->treeWidget->currentItem()->text(0) : QString("Imported"));
    this->ui->label_result->setText(QString("Imported as map %1.").arg(new_id));
    emit finished();
}

void ImportDialog::on_button_import_clicked()
{
    if (secondary_db == 0 || this->map.isEmpty()) return;
    if (!this->adjusted && this->overrides.isEmpty())
    {
        if (QMessageBox::question(this, "Import Map", "The map has not been adjusted to the selected tileset (Adjust Tileset). "
                                  "Import it with the original tile ids anyway?") != QMessageBox::Yes)
            return;
    }

    QJsonObject map_to_import = this->adjusted_map;
    map_to_import.insert("@tileset_id", this->target_tileset_id());
    if (!this->confirm_events(&map_to_import)) return;
    this->create_map(map_to_import);
}

void ImportDialog::on_button_import_w_tileset_clicked()
{
    if (secondary_db == 0 || this->map.isEmpty()) return;
    int res = QMessageBox::question(this, "Import Tileset Graphic Files", "Do you want to import the graphic files of the other project?");
    if (res != QMessageBox::Yes) return;

    QJsonObject map_to_import = this->map;
    if (!this->confirm_events(&map_to_import)) return;

    QJsonObject tileset = secondary_db->get_tileset_by_id(map.value("@tileset_id").toInt());
    int new_tileset_id = db->add_tileset(tileset);
    tileset.insert("@id", new_tileset_id);
    db->set_tileset(new_tileset_id, tileset);
    map_to_import.insert("@tileset_id", new_tileset_id);

    QFile file(FileOpener(secondary_db->tileset_dir, tileset.value("@tileset_name").toString()).get_image_path());
    file.copy(db->tileset_dir + QFileInfo(file.fileName()).fileName());

    for (int i = 0; i < 7; i++)
    {
        QFile file(FileOpener(secondary_db->autotiles_dir, tileset.value("@autotile_names").toArray().at(i).toString()).get_image_path());
        file.copy(db->autotiles_dir + QFileInfo(file.fileName()).fileName());
    }

    //the new tileset can be chosen for further imports
    QSignalBlocker blocker(this->ui->combo_tileset);
    int current = this->target_tileset_id();
    db->fill_combo(this->ui->combo_tileset, RPGDB::TILESETS, true, 3);
    this->ui->combo_tileset->setCurrentIndex(this->ui->combo_tileset->findData(current));

    this->create_map(map_to_import);
}
