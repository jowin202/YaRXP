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
#include "importfilesdialog.h"
#include "viewer/tilejumpbar.h"

#include <QMenu>
#include <QMouseEvent>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QShortcut>
#include <QEventLoop>
#include <QPushButton>

static QJsonObject map_tiles(QJsonObject map, const QHash<int,int> &mapping, const QHash<QString,int> &merges);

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
        //an adjusted map only fits the tileset it was adjusted to (stored per tileset)
        this->reset_adjustment("Not adjusted yet: the right side shows the original tile ids with the selected tileset.");
        this->restore_adjustment();
        this->update_marks();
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

    connect(db, &RPGDB::tileset_image_changed, this, &ImportDialog::tileset_image_changed);

    connect(this->ui->treeWidget, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *, int column) {
        if (column == 0) this->update_checked_button();
    });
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
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, Qt::Unchecked);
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
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(0, Qt::Unchecked);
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
    this->update_checked_button();
}

QList<int> ImportDialog::checked_map_ids() const
{
    QList<int> ids; //tree order: parents before their children
    for (QTreeWidgetItemIterator it(this->ui->treeWidget); *it; ++it)
        if ((*it)->checkState(0) == Qt::Checked)
            ids.append((*it)->text(2).toInt());
    return ids;
}

void ImportDialog::update_checked_button()
{
    int n = this->checked_map_ids().count();
    this->ui->button_import_checked->setEnabled(n > 0);
    this->ui->button_import_checked->setText(n > 0 ? QString("Import %1 Checked Maps...").arg(n) : QString("Import Checked Maps..."));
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
    this->adjustments.clear(); //they belong to the maps of the previous project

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
    this->restore_adjustment(); //adjusted before (also manual corrections)
    this->display_maps();
}

void ImportDialog::reset_adjustment(QString text)
{
    this->adjusted = false;
    this->mapping.clear();
    this->scores.clear();
    this->overrides.clear();
    this->merges.clear();
    this->merge_scores.clear();
    this->merge_overrides.clear();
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

int ImportDialog::merge_target(bool adjusted, const QHash<QString,int> &merges, const QHash<QString,int> &merge_overrides,
                               const QHash<int,int> &overrides, const QString &key)
{
    if (merge_overrides.contains(key)) return merge_overrides.value(key);
    //a layer corrected by hand: the layers are kept
    int layers[3];
    if (!TilesetCompare::parse_stack_key(key, layers)) return -1;
    for (int z = 0; z < 3; z++)
        if (layers[z] >= 48 && overrides.contains(layers[z])) return -1;
    if (adjusted && merges.contains(key)) return merges.value(key);
    return -1;
}

int ImportDialog::effective_merge(const QString &key) const
{
    if (key.isEmpty()) return -1;
    return merge_target(this->adjusted, this->merges, this->merge_overrides, this->overrides, key);
}

int ImportDialog::effective_merge_score(const QString &key) const
{
    if (this->merge_overrides.contains(key)) return 0;
    return this->merge_scores.value(key, 0);
}

QHash<QString,int> ImportDialog::effective_merges() const
{
    QHash<QString,int> result;
    QSet<QString> keys(this->merges.keyBegin(), this->merges.keyEnd());
    for (auto it = this->merge_overrides.constBegin(); it != this->merge_overrides.constEnd(); ++it) keys.insert(it.key());
    for (const QString &key : keys)
    {
        int target = this->effective_merge(key);
        if (target >= 0) result.insert(key, target);
    }
    return result;
}

QString ImportDialog::cell_key(int x, int y) const
{
    QJsonObject data = this->map.value("@data").toObject();
    int width = data.value("x").toInt();
    int height = data.value("y").toInt();
    QJsonArray values = data.value("values").toArray();
    int layers[3], count = 0;
    for (int z = 0; z < 3; z++)
    {
        layers[z] = values.at(x + y * width + z * width * height).toInt();
        if (layers[z] >= 48) count++;
    }
    return count > 1 ? TilesetCompare::stack_key(layers[0], layers[1], layers[2]) : QString();
}

QList<int> ImportDialog::used_source_ids(bool without_merged) const
{
    QSet<int> ids;
    QJsonObject data = this->map.value("@data").toObject();
    int width = data.value("x").toInt();
    int height = data.value("y").toInt();
    QJsonArray values = data.value("values").toArray();
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            if (without_merged && this->effective_merge(this->cell_key(x, y)) >= 0) continue;
            for (int z = 0; z < 3; z++)
            {
                int id = values.at(x + y * width + z * width * height).toInt();
                if (id >= 48) ids.insert(id);
            }
        }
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
    QHash<int,int> tile_mapping;
    for (int source_id : this->used_source_ids())
        tile_mapping.insert(source_id, this->effective_id(source_id));
    QHash<QString,int> cell_merges = this->effective_merges();
    this->adjusted_map = map_tiles(this->map, tile_mapping, cell_merges);
    QJsonObject data = this->map.value("@data").toObject();

    //passability: compare the passage bits (4 directions) of source and target tile
    this->passage_mismatch.clear();
    QJsonArray source_passages = secondary_db->get_tileset_by_id(this->map.value("@tileset_id").toInt())
            .value("@passages").toObject().value("values").toArray();
    QJsonArray target_passages = db->get_tileset_by_id(this->target_tileset_id())
            .value("@passages").toObject().value("values").toArray();
    for (int source_id : this->used_source_ids(true))
    {
        int target_id = this->effective_id(source_id);
        if ((source_passages.at(source_id).toInt() & 0x0f) != (target_passages.at(target_id).toInt() & 0x0f))
            this->passage_mismatch.insert(source_id);
    }

    //marks and statistics per cell (worst layer counts)
    int width = data.value("x").toInt();
    int height = data.value("y").toInt();
    QJsonArray source_values = data.value("values").toArray();
    this->marks = QVector<int>(width * height, MARK_NONE);
    int exact = 0, good = 0, rough = 0, poor = 0, manual = 0, passage = 0, merged = 0;
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            int mark = MARK_NONE;
            QString key = this->cell_key(x, y);
            int merge = cell_merges.value(key, -1);
            if (merge >= 0)
            {
                //merged cell: one tile, blocked where any of the layers was blocked
                merged++;
                int score = this->effective_merge_score(key);
                if (this->merge_overrides.contains(key)) manual++;
                else if (score == 0) exact++;
                else if (score <= TilesetCompare::GOOD) good++;
                else if (score <= TilesetCompare::ROUGH) rough++;
                else poor++;

                int source_bits = 0;
                for (int z = 0; z < 3; z++)
                {
                    int source_id = source_values.at(x + y * width + z * width * height).toInt();
                    if (source_id >= 48) source_bits |= source_passages.at(source_id).toInt() & 0x0f;
                }
                if (score > TilesetCompare::ROUGH) mark = MARK_POOR;
                else if (source_bits != (target_passages.at(merge).toInt() & 0x0f)) { mark = MARK_PASSAGE; passage++; }
                else if (score > TilesetCompare::GOOD) mark = MARK_ROUGH;
                this->marks[x + y * width] = mark;
                continue;
            }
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

    //counted per tile (a cell can have up to 3 layers, a merged cell counts once)
    QString text = QString("Tiles: %1 identical, %2 very similar, %3 similar (yellow), %4 without fitting tile (red)")
            .arg(exact).arg(good).arg(rough).arg(poor);
    if (manual > 0) text += QString(", %1 chosen by hand").arg(manual);
    text += QString(", %1 with different passability (blue).").arg(passage);
    if (merged > 0) text += QString(" %1 cells with several layers became one tile.").arg(merged);
    text += " Click a tile on the right to replace it.";
    this->ui->label_result->setText(text);
    this->ui->button_add_missing->setEnabled(poor > 0);
    this->store_adjustment();
}

void ImportDialog::store_adjustment()
{
    if (!this->adjusted && this->overrides.isEmpty() && this->merge_overrides.isEmpty()) return;
    Adjustment a;
    a.adjusted = this->adjusted;
    a.mapping = this->mapping;
    a.scores = this->scores;
    a.overrides = this->overrides;
    a.merges = this->merges;
    a.merge_scores = this->merge_scores;
    a.merge_overrides = this->merge_overrides;
    this->adjustments.insert(adjustment_key(this->id, this->target_tileset_id()), a);
    this->update_marks();
}

bool ImportDialog::restore_adjustment()
{
    QString key = adjustment_key(this->id, this->target_tileset_id());
    if (this->map.isEmpty() || !this->adjustments.contains(key)) return false;
    const Adjustment &a = this->adjustments[key];
    this->adjusted = a.adjusted;
    this->mapping = a.mapping;
    this->scores = a.scores;
    this->overrides = a.overrides;
    this->merges = a.merges;
    this->merge_scores = a.merge_scores;
    this->merge_overrides = a.merge_overrides;
    this->rebuild_adjusted();
    return true;
}

QHash<int,int> ImportDialog::stored_tile_mapping(int map_id, int tileset_id) const
{
    QHash<int,int> result;
    QString key = adjustment_key(map_id, tileset_id);
    if (!this->adjustments.contains(key)) return result;
    const Adjustment &a = this->adjustments[key];
    if (a.adjusted) result = a.mapping;
    for (auto it = a.overrides.constBegin(); it != a.overrides.constEnd(); ++it)
        result.insert(it.key(), it.value()); //manual corrections win
    return result;
}

QHash<QString,int> ImportDialog::stored_merges(int map_id, int tileset_id) const
{
    QHash<QString,int> result;
    QString key = adjustment_key(map_id, tileset_id);
    if (!this->adjustments.contains(key)) return result;
    const Adjustment &a = this->adjustments[key];
    QSet<QString> keys(a.merges.keyBegin(), a.merges.keyEnd());
    for (auto it = a.merge_overrides.constBegin(); it != a.merge_overrides.constEnd(); ++it) keys.insert(it.key());
    for (const QString &k : keys)
    {
        int target = merge_target(a.adjusted, a.merges, a.merge_overrides, a.overrides, k);
        if (target >= 0) result.insert(k, target);
    }
    return result;
}

//Target tile ids after the image of their tileset was edited. A target tile that was deleted:
//with scores (found by comparing) the source tile has no fitting tile again and can be added,
//without (chosen by hand, merged cells) the entry is dropped
template <typename Key>
static void move_targets(const TilesetMapping &mapping, QHash<Key,int> &targets, QHash<Key,int> *scores)
{
    for (auto it = targets.begin(); it != targets.end(); )
    {
        const bool deleted = mapping.is_deleted(it.value());
        it.value() = mapping.id(it.value());
        if (deleted && scores != nullptr)
            scores->insert(it.key(), TilesetCompare::ROUGH + 1);
        if (deleted && scores == nullptr) it = targets.erase(it);
        else ++it;
    }
}

void ImportDialog::tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping)
{
    for (int tileset : tilesets)
        this->image_edits[tileset]++;

    //the current map is in here too (store_adjustment)
    for (auto it = this->adjustments.begin(); it != this->adjustments.end(); )
    {
        Adjustment &a = it.value();
        if (!tilesets.contains(it.key().section(':', 1).toInt()))
        {
            ++it;
            continue;
        }
        move_targets(mapping, a.mapping, &a.scores);
        move_targets<int>(mapping, a.overrides, nullptr);
        move_targets<QString>(mapping, a.merges, nullptr);
        move_targets<QString>(mapping, a.merge_overrides, nullptr);
        //it only had corrections by hand, and their tiles are gone
        if (!a.adjusted && a.overrides.isEmpty() && a.merge_overrides.isEmpty()) it = this->adjustments.erase(it);
        else ++it;
    }

    //the right side shows the tileset: new tile ids and graphics
    if (!tilesets.contains(this->target_tileset_id())) return;
    this->update_marks();
    if (this->secondary_db == 0 || this->map.isEmpty()) return;
    this->reset_adjustment("Not adjusted yet: the right side shows the original tile ids with the selected tileset.");
    this->restore_adjustment();
    this->display_maps();
}

void ImportDialog::update_marks()
{
    QString tileset = db->get_tileset_by_id(this->target_tileset_id()).value("@name").toString();
    for (auto it = this->id_map.constBegin(); it != this->id_map.constEnd(); ++it)
    {
        bool stored = this->adjustments.contains(adjustment_key(it.key(), this->target_tileset_id()));
        QFont font = it.value()->font(0);
        font.setBold(stored);
        it.value()->setFont(0, font);
        it.value()->setToolTip(0, stored ? QString("Adjusted to the tileset \"%1\"").arg(tileset) : QString());
    }
}

static QHash<QString,int> to_string_hash(const QJsonObject &o)
{
    QHash<QString,int> result;
    for (auto it = o.constBegin(); it != o.constEnd(); ++it)
        result.insert(it.key(), it.value().toInt());
    return result;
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
    int image_edit = this->image_edits.value(tileset_id);
    connect(compare, &TilesetCompare::has_result, this, [=](QJsonObject mapping, QJsonObject scores,
                                                           QJsonObject merges, QJsonObject merge_scores)
    {
        if (image_edit != this->image_edits.value(tileset_id))
        {
            //compared with the old image: its tiles may have other ids and graphics now
            if (map_id == this->id && tileset_id == this->target_tileset_id())
                this->ui->label_result->setText("The tileset image was edited while the tiles were compared: press Adjust Tileset again.");
            return;
        }
        if (map_id != this->id || tileset_id != this->target_tileset_id())
        {
            //selection changed meanwhile: store the result for that map, it is shown when it is chosen again
            Adjustment a = this->adjustments.value(adjustment_key(map_id, tileset_id));
            a.adjusted = true;
            a.mapping.clear();
            a.scores.clear();
            for (auto it = mapping.constBegin(); it != mapping.constEnd(); ++it)
                a.mapping.insert(it.key().toInt(), it.value().toInt());
            for (auto it = scores.constBegin(); it != scores.constEnd(); ++it)
                a.scores.insert(it.key().toInt(), it.value().toInt());
            a.merges = to_string_hash(merges);
            a.merge_scores = to_string_hash(merge_scores);
            this->adjustments.insert(adjustment_key(map_id, tileset_id), a);
            this->update_marks();
            return;
        }

        this->mapping.clear();
        this->scores.clear();
        for (auto it = mapping.constBegin(); it != mapping.constEnd(); ++it)
            this->mapping.insert(it.key().toInt(), it.value().toInt());
        for (auto it = scores.constBegin(); it != scores.constEnd(); ++it)
            this->scores.insert(it.key().toInt(), it.value().toInt());
        this->merges = to_string_hash(merges);
        this->merge_scores = to_string_hash(merge_scores);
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

QImage ImportDialog::source_cell_image(const QString &key)
{
    int layers[3];
    QImage img(32, 32, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    if (!TilesetCompare::parse_stack_key(key, layers)) return img;
    QPainter painter(&img);
    for (int z = 0; z < 3; z++)
        if (layers[z] >= 48) painter.drawImage(0, 0, this->source_tile_image(layers[z]));
    painter.end();
    return img;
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

    //several layers: let the user choose, the worst one first;
    //or all layers as one tile (merged cell)
    int layer = layers.first();
    QString key = this->cell_key(x, y);
    int merge = this->effective_merge(key);
    if (layers.count() > 1)
    {
        std::sort(layers.begin(), layers.end(), [&](int a, int b){
            return this->effective_score(values.at(x + y * width + a * width * height).toInt())
                    > this->effective_score(values.at(x + y * width + b * width * height).toInt());
        });
        QMenu menu;
        QAction *as_one = menu.addAction(QIcon(QPixmap::fromImage(this->source_cell_image(key))),
                                         merge >= 0 ? QString("All layers as one tile: %1, %2").arg(TileJumpBar::describe(merge))
                                                      .arg(this->merge_overrides.contains(key) ? QString("chosen by hand")
                                                                                               : score_text(this->effective_merge_score(key)))
                                                    : QString("All layers as one tile ..."));
        as_one->setData(-1);
        QAction *split = nullptr;
        if (merge >= 0)
        {
            split = menu.addAction("Keep the layers (each layer its own tile)");
            split->setData(-2);
        }
        menu.addSeparator();
        for (int z : layers)
        {
            int source_id = values.at(x + y * width + z * width * height).toInt();
            QAction *action = menu.addAction(QIcon(QPixmap::fromImage(this->source_tile_image(source_id))),
                                             QString("Layer %1: %2, %3%4").arg(z + 1)
                                             .arg(TileJumpBar::describe(this->effective_id(source_id)))
                                             .arg(this->overrides.contains(source_id) ? QString("chosen by hand")
                                                                                       : score_text(this->effective_score(source_id)))
                                             .arg(merge >= 0 ? QString(" (if the layers are kept)") : QString()));
            action->setData(z);
        }
        QAction *chosen = menu.exec(QCursor::pos());
        if (chosen == nullptr) return;
        if (chosen == split)
        {
            this->merge_overrides.insert(key, -1);
            this->rebuild_adjusted();
            this->display_maps();
            return;
        }
        if (chosen == as_one)
        {
            int count = 0;
            for (int cy = 0; cy < height; cy++)
                for (int cx = 0; cx < width; cx++)
                    if (this->cell_key(cx, cy) == key) count++;
            QString info = QString("All layers of (%1,%2) as one tile, the same combination is on %3 cells.\n"
                                   "Currently: %4.\n\nChoose the tile in tileset \"%5\".")
                    .arg(x).arg(y).arg(count)
                    .arg(merge < 0 ? QString("not merged")
                                   : TileJumpBar::describe(merge) + ", " + (this->merge_overrides.contains(key) ? QString("chosen by hand")
                                                                                                             : score_text(this->effective_merge_score(key))))
                    .arg(db->get_tileset_by_id(this->target_tileset_id()).value("@name").toString());
            TilePickerDialog picker(db, this->target_tileset_id(), this->source_cell_image(key), info,
                                    merge >= 0 ? merge : this->effective_id(values.at(x + y * width).toInt()), this);
            if (picker.exec() != QDialog::Accepted || picker.selected_id() < 0) return;
            this->merge_overrides.insert(key, picker.selected_id());
            this->rebuild_adjusted();
            this->display_maps();
            return;
        }
        layer = chosen->data().toInt(); //a layer chosen by hand: the cell keeps its layers (merge_target)
    }

    int source_id = values.at(x + y * width + layer * width * height).toInt();
    int count = 0;
    for (const QJsonValue &v : values)
        if (v.toInt() == source_id || (source_id < 0x180 && v.toInt() >= 48 && v.toInt() < 0x180 && v.toInt() / 48 == source_id / 48))
            count++;

    QString info = QString("Layer %1 at (%2,%3)%4, the same tile is on %5 cells.\nCurrently: %6, %7.\n\nChoose the replacement in tileset \"%8\".")
            .arg(layer + 1).arg(x).arg(y)
            .arg(source_id < 0x180 ? QString(" (autotile, all shapes are replaced)") : QString())
            .arg(count)
            .arg(TileJumpBar::describe(this->effective_id(source_id)))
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
    for (int source_id : this->used_source_ids(true))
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

//all tile ids of a map (cells and tile graphics of events) through a mapping;
//cells whose layer combination is in merges become that one tile on layer 1
static QJsonObject map_tiles(QJsonObject map, const QHash<int,int> &mapping, const QHash<QString,int> &merges)
{
    QJsonObject data = map.value("@data").toObject();
    QJsonArray values = data.value("values").toArray();
    int size = data.value("x").toInt() * data.value("y").toInt();
    QSet<int> merged;
    if (!merges.isEmpty() && values.count() >= 3 * size)
        for (int i = 0; i < size; i++)
        {
            int l[3], count = 0;
            for (int z = 0; z < 3; z++) if ((l[z] = values.at(i + z * size).toInt()) >= 48) count++;
            if (count < 2) continue;
            QString key = TilesetCompare::stack_key(l[0], l[1], l[2]);
            if (!merges.contains(key)) continue;
            values[i] = merges.value(key);
            values[i + size] = 0;
            values[i + 2 * size] = 0;
            merged << i << i + size << i + 2 * size;
        }
    for (int i = 0; i < values.count(); i++)
        if (!merged.contains(i) && values.at(i).toInt() >= 48) values[i] = mapping.value(values.at(i).toInt(), values.at(i).toInt());
    data.insert("values", values);
    map.insert("@data", data);

    QJsonObject events = map.value("@events").toObject();
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QJsonArray pages = event.value("@pages").toArray();
        for (int p = 0; p < pages.count(); p++)
        {
            QJsonObject page = pages.at(p).toObject();
            QJsonObject graphic = page.value("@graphic").toObject();
            int id = graphic.value("@tile_id").toInt();
            if (id < 0x180) continue;
            graphic.insert("@tile_id", mapping.value(id, id));
            page.insert("@graphic", graphic);
            pages[p] = page;
        }
        event.insert("@pages", pages);
        it.value() = event;
    }
    map.insert("@events", events);
    return map;
}

//transfer player commands with a fixed map: old id -> new id
static int remap_transfers(QJsonObject *map, const QHash<int,int> &ids)
{
    int count = 0;
    QJsonObject events = map->value("@events").toObject();
    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject event = it.value().toObject();
        QJsonArray pages = event.value("@pages").toArray();
        for (int pi = 0; pi < pages.count(); pi++)
        {
            QJsonObject page = pages.at(pi).toObject();
            QJsonArray list = page.value("@list").toArray();
            for (int i = 0; i < list.count(); i++)
            {
                QJsonObject cmd = list.at(i).toObject();
                if (cmd.value("@code").toInt() != 201) continue;
                QJsonArray p = cmd.value("@parameters").toArray();
                if (p.at(0).toInt() != 0 || !ids.contains(p.at(1).toInt())) continue; //by variables or to another map
                p[1] = ids.value(p.at(1).toInt());
                cmd.insert("@parameters", p);
                list[i] = cmd;
                count++;
            }
            page.insert("@list", list);
            pages[pi] = page;
        }
        event.insert("@pages", pages);
        it.value() = event;
    }
    map->insert("@events", events);
    return count;
}

bool ImportDialog::adjust_map(QJsonObject *map)
{
    QJsonObject tileset_orig = secondary_db->get_tileset_by_id(map->value("@tileset_id").toInt());
    QJsonObject tileset_new = db->get_tileset_by_id(this->target_tileset_id());
    if (tileset_orig.value("RXClass").toString() != "RPG::Tileset" || tileset_new.value("RXClass").toString() != "RPG::Tileset")
        return false;

    TilesetCompare compare(FileOpener(db->tileset_dir, tileset_new.value("@tileset_name").toString()).get_image(),
                           FileOpener(secondary_db->tileset_dir, tileset_orig.value("@tileset_name").toString()).get_image(),
                           this->get_autotiles_image(db, tileset_new), this->get_autotiles_image(secondary_db, tileset_orig), *map);
    QHash<int,int> mapping;
    QHash<QString,int> merges;
    connect(&compare, &TilesetCompare::has_result, this, [&mapping, &merges](QJsonObject result, QJsonObject, QJsonObject merge_result, QJsonObject) {
        for (auto it = result.constBegin(); it != result.constEnd(); ++it)
            mapping.insert(it.key().toInt(), it.value().toInt());
        merges = to_string_hash(merge_result);
    });
    connect(&compare, SIGNAL(progress_start(int)), this->ui->progressBar, SLOT(setMaximum(int)));
    connect(&compare, SIGNAL(progress(int)), this->ui->progressBar, SLOT(setValue(int)));
    QEventLoop loop;
    connect(&compare, &QThread::finished, &loop, &QEventLoop::quit);
    compare.start();
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    compare.wait();
    QCoreApplication::processEvents(); //queued result of the thread

    *map = map_tiles(*map, mapping, merges);
    map->insert("@tileset_id", this->target_tileset_id());
    return true;
}

QList<int> ImportDialog::import_maps(QList<ImportMap> maps, TilesetMode mode)
{
    if (secondary_db == 0 || maps.isEmpty()) return {};

    //new ids: the lowest free ones
    QJsonObject infos = db->get_mapinfos()->object();
    QHash<int,int> new_ids;
    int next = 1;
    for (const ImportMap &m : maps)
    {
        while (next <= 999 && infos.contains(QString::number(next))) next++;
        if (next > 999)
        {
            QMessageBox::critical(this, "Import Maps", "There are not enough free map ids (at most 999 maps).");
            return {};
        }
        new_ids.insert(m.source_id, next++);
    }

    //tilesets to copy, with their graphics
    QList<ImportFile> tileset_files;
    QMap<int, QJsonObject> tilesets; //source tileset id -> tileset
    if (mode == TILESET_COPY)
    {
        QSet<QString> listed;
        for (const ImportMap &m : maps)
        {
            int id = m.map.value("@tileset_id").toInt();
            if (tilesets.contains(id)) continue;
            QJsonObject tileset = secondary_db->get_tileset_by_id(id);
            tilesets.insert(id, tileset);
            QString where = QString("Tileset %1 %2").arg(id, 3, 10, QChar('0')).arg(tileset.value("@name").toString());
            auto add = [&](QString source_dir, QString target_dir, QString name) {
                if (name.isEmpty()) return;
                QString path = FileOpener(source_dir, name).get_image_path();
                if (path.isEmpty() || listed.contains(path)) return;
                listed.insert(path);
                tileset_files.append(ImportFile{path, target_dir, name, true, where});
            };
            add(secondary_db->tileset_dir, db->tileset_dir, tileset.value("@tileset_name").toString());
            for (const QJsonValue &a : tileset.value("@autotile_names").toArray())
                add(secondary_db->autotiles_dir, db->autotiles_dir, a.toString());
        }
    }

    //what the events refer to
    EventReferenceCheck check(secondary_db, db);
    QSet<int> source_ids;
    for (const ImportMap &m : maps) source_ids.insert(m.source_id);
    check.set_imported_maps(source_ids);
    for (const ImportMap &m : maps) check.check_map(m.map);

    QList<ImportFile> files = tileset_files + check.missing();
    QHash<QString,QString> renames;
    bool with_events = true;
    if (check.has_issues() || !files.isEmpty() || maps.count() > 1)
    {
        QString summary = maps.count() == 1 ? QString("Import map \"%1\".").arg(secondary_db->get_mapinfos()->object().value(QString::number(maps.first().source_id)).toObject().value("@name").toString())
                                            : QString("Import %1 maps. Transfers between them get the new map ids.").arg(maps.count());
        if (check.has_issues())
            summary += "\n\nThe events refer to things that are different in this project:\n" + check.summary();
        ImportFilesDialog dialog(summary, check.has_issues() ? check.details() : QString(), files, this);
        if (dialog.exec() != QDialog::Accepted) return {};
        with_events = dialog.import_events();
        QStringList errors;
        renames = dialog.copy_files(&errors);
        if (!errors.isEmpty())
            QMessageBox::warning(this, "Import Maps", errors.join("\n"));
    }

    //tilesets: with the names of the copied graphics
    QHash<int,int> new_tileset_ids;
    for (auto it = tilesets.begin(); it != tilesets.end(); ++it)
    {
        QJsonObject tileset = it.value();
        QString key = db->tileset_dir + "\n" + tileset.value("@tileset_name").toString();
        if (renames.contains(key)) tileset.insert("@tileset_name", renames.value(key));
        QJsonArray autotiles = tileset.value("@autotile_names").toArray();
        for (int i = 0; i < autotiles.count(); i++)
        {
            QString akey = db->autotiles_dir + "\n" + autotiles.at(i).toString();
            if (renames.contains(akey)) autotiles[i] = renames.value(akey);
        }
        tileset.insert("@autotile_names", autotiles);
        int new_id = db->add_tileset(tileset);
        tileset.insert("@id", new_id);
        db->set_tileset(new_id, tileset);
        new_tileset_ids.insert(it.key(), new_id);
    }

    //create the maps
    RPGMapInfoController mic(db);
    QJsonObject source_infos = secondary_db->get_mapinfos()->object();
    int order = 0;
    for (const QString &key : infos.keys())
        if (key != "RXClass") order = qMax(order, infos.value(key).toObject().value("@order").toInt());

    QList<int> created;
    int transfers = 0;
    int stored_used = 0;
    for (int k = 0; k < maps.count(); k++)
    {
        QJsonObject map = maps.at(k).map;
        if (mode == TILESET_ADJUST && this->adjustments.contains(adjustment_key(maps.at(k).source_id, this->target_tileset_id())))
        {
            //adjusted in this dialog before, with the manual corrections
            map = map_tiles(map, this->stored_tile_mapping(maps.at(k).source_id, this->target_tileset_id()),
                            this->stored_merges(maps.at(k).source_id, this->target_tileset_id()));
            map.insert("@tileset_id", this->target_tileset_id());
            stored_used++;
        }
        else if (mode == TILESET_ADJUST)
        {
            this->ui->label_result->setText(QString("Adjusting map %1 of %2 to the tileset ...").arg(k + 1).arg(maps.count()));
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            if (!this->adjust_map(&map))
                map.insert("@tileset_id", this->target_tileset_id());
        }
        if (mode == TILESET_COPY)
            map.insert("@tileset_id", new_tileset_ids.value(map.value("@tileset_id").toInt()));

        //new names of copied files (also the music of the map, without events too)
        EventReferenceCheck::rename_files(&map, db, renames);
        if (with_events)
            transfers += remap_transfers(&map, new_ids);
        else
        {
            QJsonObject events;
            events.insert("RXClass", "dictionary");
            map.insert("@events", events);
        }

        int source_id = maps.at(k).source_id;
        int id = new_ids.value(source_id);
        if (!mic.create_map_from_object(id, map))
            continue;
        QJsonObject info = source_infos.value(QString::number(source_id)).toObject();
        mic.set_name(id, info.value("@name").toString());
        int source_parent = info.value("@parent_id").toInt();
        mic.set_parent(id, new_ids.value(source_parent, 0)); //parent imported too: keep the hierarchy
        mic.set_order(id, ++order);
        mic.set_expanded(id, info.value("@expanded").toBool());
        created.append(id);
    }

    QStringList ids;
    for (int id : created) ids.append(QString::number(id));
    QString text = created.count() == 1 ? QString("Imported as map %1.").arg(created.first())
                                        : QString("Imported %1 maps as %2.").arg(created.count()).arg(ids.join(", "));
    if (transfers > 0) text += QString(" %1 transfers changed to the new map ids.").arg(transfers);
    if (!new_tileset_ids.isEmpty()) text += QString(" %1 tilesets added.").arg(new_tileset_ids.count());
    if (stored_used > 0) text += QString(" %1 map(s) with their stored adjustment.").arg(stored_used);
    this->ui->label_result->setText(text);
    this->ui->progressBar->setValue(0);

    if (!new_tileset_ids.isEmpty())
    {
        //the new tilesets can be chosen for further imports
        QSignalBlocker blocker(this->ui->combo_tileset);
        int current = this->target_tileset_id();
        db->fill_combo(this->ui->combo_tileset, RPGDB::TILESETS, true, 3);
        this->ui->combo_tileset->setCurrentIndex(this->ui->combo_tileset->findData(current));
    }
    emit finished();
    return created;
}

void ImportDialog::on_button_import_clicked()
{
    if (secondary_db == 0 || this->map.isEmpty()) return;
    if (!this->adjusted && this->overrides.isEmpty() && this->merge_overrides.isEmpty())
    {
        if (QMessageBox::question(this, "Import Map", "The map has not been adjusted to the selected tileset (Adjust Tileset). "
                                  "Import it with the original tile ids anyway?") != QMessageBox::Yes)
            return;
    }

    QJsonObject map_to_import = this->adjusted_map;
    map_to_import.insert("@tileset_id", this->target_tileset_id());
    this->import_maps({ImportMap{this->id, map_to_import}}, TILESET_KEEP);
}

void ImportDialog::on_button_import_w_tileset_clicked()
{
    if (secondary_db == 0 || this->map.isEmpty()) return;
    this->import_maps({ImportMap{this->id, this->map}}, TILESET_COPY);
}

void ImportDialog::on_button_import_checked_clicked()
{
    QList<int> ids = this->checked_map_ids();
    if (secondary_db == 0 || ids.isEmpty()) return;

    QString tileset = db->get_tileset_by_id(this->target_tileset_id()).value("@name").toString();
    int stored = 0;
    for (int id : ids) if (this->adjustments.contains(adjustment_key(id, this->target_tileset_id()))) stored++;
    QMessageBox box(QMessageBox::Question, "Import Checked Maps",
        QString("Import %1 maps. Transfers between them are changed to the new map ids, "
                "the hierarchy among them is kept.\n\n"
                "Adjust: each map is converted to the tileset \"%2\". %3 of them were adjusted here before (bold), "
                "they keep that result with the manual corrections, the others are adjusted automatically.\n"
                "Copy Tilesets: the maps keep their tiles, their tilesets are copied from the other project "
                "(each tileset once).").arg(ids.count()).arg(tileset).arg(stored),
        QMessageBox::Cancel, this);
    QPushButton *adjust = box.addButton("Adjust to \"" + tileset + "\"", QMessageBox::AcceptRole);
    QPushButton *copy = box.addButton("Copy Tilesets", QMessageBox::AcceptRole);
    box.exec();
    if (box.clickedButton() != adjust && box.clickedButton() != copy) return;

    QList<ImportMap> maps;
    for (int id : ids)
        if (secondary_db->get_mapfile_by_id(id) != nullptr)
            maps.append(ImportMap{id, secondary_db->get_mapfile_by_id(id)->object()});

    QList<int> created = this->import_maps(maps, box.clickedButton() == adjust ? TILESET_ADJUST : TILESET_COPY);
    if (!created.isEmpty())
        for (QTreeWidgetItemIterator it(this->ui->treeWidget); *it; ++it)
            (*it)->setCheckState(0, Qt::Unchecked);
}
