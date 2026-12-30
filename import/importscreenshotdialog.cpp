#include "importscreenshotdialog.h"
#include "ui_importscreenshotdialog.h"

#include "../RXIO2/rpgdb.h"
#include "../RXIO2/fileopener.h"
#include "../RXIO2/factory.h"
#include "../RXIO2/rpgmapinfocontroller.h"

#include "importdialog.h"
#include "screenshotmatcher.h"
#include "tilepickerdialog.h"
#include "viewer/tilejumpbar.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QSettings>
#include <QPainter>
#include <QScrollBar>
#include <QShortcut>
#include <QMenu>
#include <QMouseEvent>
#include <QMessageBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

ImportScreenshotDialog::ImportScreenshotDialog(RPGDB *db, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ImportScreenshotDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose);
    new QShortcut(QKeySequence(Qt::Key_Escape), this, this, &QWidget::close);
    this->db = db;

    this->db->fill_combo(this->ui->combo_tileset, RPGDB::TILESETS, true, 3);
    QSettings settings;
    int last_tileset = this->ui->combo_tileset->findData(settings.value("screenshot_tileset", 1).toInt());
    this->ui->combo_tileset->setCurrentIndex(qMax(0, last_tileset));
    this->load_tileset();
    connect(this->ui->combo_tileset, &QComboBox::currentIndexChanged, this, [=](){
        QSettings settings;
        settings.setValue("screenshot_tileset", this->tileset_id());
        this->load_tileset();
        //the grid is found by comparing with the tileset: with another tileset it can be another grid
        //(e.g. 32 px with a tileset that does not fit, 16 px with the right one)
        if (!this->screenshot.isNull() && !this->grid_by_hand)
        {
            this->clear_result("Tileset changed: detecting the grid again ...");
            this->start(ScreenshotMatcher::DETECT);
        }
        else
            this->clear_result("Tileset changed: press Convert.");
    });

    connect(this->ui->spin_tile_size, &QDoubleSpinBox::valueChanged, this, &ImportScreenshotDialog::grid_changed);
    connect(this->ui->spin_offset_x, &QDoubleSpinBox::valueChanged, this, &ImportScreenshotDialog::grid_changed);
    connect(this->ui->spin_offset_y, &QDoubleSpinBox::valueChanged, this, &ImportScreenshotDialog::grid_changed);
    connect(this->ui->check_gridlines, &QCheckBox::toggled, this, &ImportScreenshotDialog::update_screenshot_view);
    connect(this->ui->check_marks, &QCheckBox::toggled, this, &ImportScreenshotDialog::update_map_view);

    //both sides show the same cells at the same position
    QScrollArea *a = this->ui->scroll_screenshot, *b = this->ui->scroll_map;
    connect(a->verticalScrollBar(), &QScrollBar::valueChanged, b->verticalScrollBar(), &QScrollBar::setValue);
    connect(b->verticalScrollBar(), &QScrollBar::valueChanged, a->verticalScrollBar(), &QScrollBar::setValue);
    connect(a->horizontalScrollBar(), &QScrollBar::valueChanged, b->horizontalScrollBar(), &QScrollBar::setValue);
    connect(b->horizontalScrollBar(), &QScrollBar::valueChanged, a->horizontalScrollBar(), &QScrollBar::setValue);

    connect(db, &RPGDB::tileset_image_changed, this, &ImportScreenshotDialog::tileset_image_changed);

    this->ui->label_map->installEventFilter(this);
    this->ui->label_map->setCursor(Qt::PointingHandCursor);
    this->ui->button_convert->setEnabled(false);
    this->ui->button_detect->setEnabled(false);
    this->ui->button_import->setEnabled(false);
}

ImportScreenshotDialog::~ImportScreenshotDialog()
{
    delete ui;
}

int ImportScreenshotDialog::tileset_id()
{
    return this->ui->combo_tileset->currentData().toInt();
}

void ImportScreenshotDialog::load_tileset()
{
    QJsonObject tileset = this->db->get_tileset_by_id(this->tileset_id());
    this->tileset_img = FileOpener(this->db->tileset_dir, tileset.value("@tileset_name").toString()).get_image();
    this->autotiles_img = ImportDialog::get_autotiles_image(this->db, tileset);
}

void ImportScreenshotDialog::tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping)
{
    if (!tilesets.contains(this->tileset_id())) return;
    this->load_tileset();
    if (this->matcher) this->matcher_outdated = true; //it compares with the old image
    if (this->ground.isEmpty()) return;

    //a cell whose tile was deleted is empty and marked like a cell without fitting tile
    for (QVector<int> *layer : {&this->ground, &this->overlay})
        for (int i = 0; i < layer->count(); i++)
        {
            if (mapping.is_deleted(layer->at(i)))
            {
                this->distance[i] = 2 * ScreenshotMatcher::ROUGH;
                this->manual.remove(i);
            }
            (*layer)[i] = mapping.id(layer->at(i));
        }
    this->update_map_view();
}

QImage ImportScreenshotDialog::tile_image(int id)
{
    if (id >= 384)
        return this->tileset_img.copy(32 * ((id - 384) % 8), 32 * ((id - 384) / 8), 32, 32);
    if (id >= 48)
        return this->autotiles_img.copy(32 * (id % 8), 32 * (id / 8), 32, 32);
    return QImage();
}

QImage ImportScreenshotDialog::screenshot_cell(int x, int y)
{
    double s = this->ui->spin_tile_size->value();
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(0, 0, 32, 32), this->screenshot,
                      QRectF(this->ui->spin_offset_x->value() + x * s, this->ui->spin_offset_y->value() + y * s, s, s));
    painter.end();
    return img;
}

// ---------------------------------------------------------------------------
// screenshot and grid
// ---------------------------------------------------------------------------

void ImportScreenshotDialog::on_button_browse_img_clicked()
{
    QSettings settings;
    QString path = QFileDialog::getOpenFileName(this, "Choose Screenshot", settings.value("screenshot_path").toString(),
                                                "Image Files (*.png *.jpg *.jpeg *.bmp *.gif);;All Files (*)");
    if (path.isEmpty()) return;

    QImage img(path);
    if (img.isNull())
    {
        QMessageBox::critical(this, "Import Screenshot", "Could not load the image.");
        return;
    }
    settings.setValue("screenshot_path", path);
    this->ui->line_path->setText(path);
    this->ui->line_name->setText(QFileInfo(path).completeBaseName());
    this->screenshot = img;
    this->ui->button_detect->setEnabled(true);
    this->ui->button_convert->setEnabled(true);

    this->grid_by_hand = false;
    this->clear_result("Detecting grid ...");
    this->update_screenshot_view();
    this->start(ScreenshotMatcher::DETECT);
}

void ImportScreenshotDialog::grid_changed()
{
    if (this->screenshot.isNull()) return;
    this->grid_by_hand = true;
    this->clear_result("Grid changed: press Convert.");
    this->update_screenshot_view();
}

void ImportScreenshotDialog::update_screenshot_view()
{
    if (this->screenshot.isNull()) return;
    double s = this->ui->spin_tile_size->value();
    double ox = this->ui->spin_offset_x->value();
    double oy = this->ui->spin_offset_y->value();
    int nx = ScreenshotMatcher::cells_x(this->screenshot.width(), s, ox);
    int ny = ScreenshotMatcher::cells_x(this->screenshot.height(), s, oy);
    this->ui->label_size->setText(QString("Screenshot %1 x %2 px  →  map %3 x %4 tiles")
                                  .arg(this->screenshot.width()).arg(this->screenshot.height()).arg(nx).arg(ny));
    if (nx <= 0 || ny <= 0)
    {
        this->ui->label_screenshot->setPixmap(QPixmap::fromImage(this->screenshot));
        return;
    }

    //scaled to 32 px per cell, so it lines up with the map on the right
    QImage view(32 * nx, 32 * ny, QImage::Format_ARGB32_Premultiplied);
    view.fill(Qt::black);
    QPainter painter(&view);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(QRectF(0, 0, view.width(), view.height()), this->screenshot, QRectF(ox, oy, nx * s, ny * s));
    if (this->ui->check_gridlines->isChecked())
    {
        painter.setPen(QColor(255, 255, 255, 90));
        for (int x = 0; x <= nx; x++)
            painter.drawLine(32 * x, 0, 32 * x, view.height());
        for (int y = 0; y <= ny; y++)
            painter.drawLine(0, 32 * y, view.width(), 32 * y);
    }
    painter.end();
    this->ui->label_screenshot->setPixmap(QPixmap::fromImage(view));
}

// ---------------------------------------------------------------------------
// detection / conversion
// ---------------------------------------------------------------------------

void ImportScreenshotDialog::set_busy(bool busy)
{
    this->ui->button_browse_img->setEnabled(!busy);
    this->ui->button_detect->setEnabled(!busy && !this->screenshot.isNull());
    this->ui->button_convert->setEnabled(!busy && !this->screenshot.isNull());
    this->ui->button_import->setEnabled(!busy && !this->ground.isEmpty());
    this->ui->combo_tileset->setEnabled(!busy);
    this->ui->spin_tile_size->setEnabled(!busy);
    this->ui->spin_offset_x->setEnabled(!busy);
    this->ui->spin_offset_y->setEnabled(!busy);
}

void ImportScreenshotDialog::start(int mode)
{
    if (this->screenshot.isNull() || this->matcher) return;
    if (this->tileset_img.isNull())
    {
        this->ui->label_result->setText("The graphic of the selected tileset could not be loaded.");
        return;
    }

    ScreenshotMatcher *m = new ScreenshotMatcher(ScreenshotMatcher::Mode(mode), this->screenshot, this->tileset_img, this->autotiles_img,
                                                 this->ui->spin_tile_size->value(), this->ui->spin_offset_x->value(),
                                                 this->ui->spin_offset_y->value());
    this->matcher = m;
    connect(m, &ScreenshotMatcher::progress_start, this->ui->progressBar, &QProgressBar::setMaximum);
    connect(m, &ScreenshotMatcher::progress, this->ui->progressBar, &QProgressBar::setValue);
    connect(m, &ScreenshotMatcher::grid_detected, this, [=](double s, double ox, double oy){
        QSignalBlocker b1(this->ui->spin_tile_size), b2(this->ui->spin_offset_x), b3(this->ui->spin_offset_y);
        this->ui->spin_tile_size->setValue(s);
        this->ui->spin_offset_x->setValue(ox);
        this->ui->spin_offset_y->setValue(oy);
        this->grid_by_hand = false;
        this->update_screenshot_view();
        this->ui->label_result->setText(QString("Grid detected: %1 px per tile. Check the grid lines on the left, then press Convert.").arg(s, 0, 'f', 3));
    });
    connect(m, &ScreenshotMatcher::has_result, this, [=](int w, int h, QVector<int> ground, QVector<int> overlay, QVector<float> distance){
        if (this->matcher_outdated)
        {
            //compared with the old image: its tiles may have other ids and graphics now
            this->clear_result("The tileset image was edited while converting: press Convert again.");
            return;
        }
        this->map_w = w;
        this->map_h = h;
        this->ground = ground;
        this->overlay = overlay;
        this->distance = distance;
        this->manual.clear();
        this->update_map_view();
    });
    connect(m, &QThread::finished, this, [=](){
        this->set_busy(false);
        this->ui->progressBar->setValue(this->ui->progressBar->maximum());
    });
    connect(m, &QThread::finished, m, &QObject::deleteLater);

    this->matcher_outdated = false;
    this->set_busy(true);
    if (mode == ScreenshotMatcher::CONVERT)
        this->ui->label_result->setText("Converting ...");
    m->start();
}

void ImportScreenshotDialog::on_button_detect_clicked()
{
    this->clear_result("Detecting grid ...");
    this->start(ScreenshotMatcher::DETECT);
}

void ImportScreenshotDialog::on_button_convert_clicked()
{
    this->start(ScreenshotMatcher::CONVERT);
}

void ImportScreenshotDialog::clear_result(QString text)
{
    this->map_w = this->map_h = 0;
    this->ground.clear();
    this->overlay.clear();
    this->distance.clear();
    this->manual.clear();
    this->ui->label_map->clear();
    this->ui->label_result->setText(text);
    this->ui->button_import->setEnabled(false);
}

void ImportScreenshotDialog::update_map_view()
{
    if (this->ground.isEmpty()) return;

    QImage img(32 * map_w, 32 * map_h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter painter(&img);
    int good = 0, rough = 0, poor = 0, overlays = 0;
    for (int i = 0; i < map_w * map_h; i++)
    {
        int x = 32 * (i % map_w), y = 32 * (i / map_w);
        painter.drawImage(x, y, this->tile_image(this->ground.at(i)));
        if (this->overlay.at(i) > 0)
        {
            painter.drawImage(x, y, this->tile_image(this->overlay.at(i)));
            overlays++;
        }

        float d = this->distance.at(i);
        QColor mark;
        if (this->manual.contains(i) || d <= ScreenshotMatcher::GOOD)
            good++;
        else if (d <= ScreenshotMatcher::ROUGH)
        {
            rough++;
            mark = QColor(255, 220, 0);
        }
        else
        {
            poor++;
            mark = QColor(255, 0, 0);
        }
        if (mark.isValid() && this->ui->check_marks->isChecked())
        {
            painter.setPen(QPen(mark, 2));
            painter.drawRect(x + 1, y + 1, 30, 30);
        }
    }
    painter.end();
    this->ui->label_map->setPixmap(QPixmap::fromImage(img));

    this->ui->label_result->setText(QString("%1 x %2 tiles: %3 good, %4 similar (yellow), %5 without fitting tile (red), "
                                            "%6 with a transparent tile on layer 2. Click a tile on the right to correct it.")
                                    .arg(map_w).arg(map_h).arg(good).arg(rough).arg(poor).arg(overlays));
    this->ui->button_import->setEnabled(!this->matcher);
}

// ---------------------------------------------------------------------------
// manual correction
// ---------------------------------------------------------------------------

bool ImportScreenshotDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this->ui->label_map && event->type() == QEvent::MouseButtonPress && !this->ground.isEmpty() && !this->matcher)
    {
        QPoint pos = static_cast<QMouseEvent*>(event)->position().toPoint();
        if (pos.x() >= 0 && pos.y() >= 0 && pos.x() < 32 * map_w && pos.y() < 32 * map_h)
            this->choose_tile(pos.x() / 32, pos.y() / 32);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void ImportScreenshotDialog::choose_tile(int x, int y)
{
    int i = x + y * map_w;
    int old_ground = this->ground.at(i);
    int old_overlay = this->overlay.at(i);

    QMenu menu;
    menu.addAction(QIcon(QPixmap::fromImage(this->tile_image(old_ground))),
                                         QString("Layer 1 (ground): %1 ...").arg(TileJumpBar::describe(old_ground)));
    QAction *act_overlay = old_overlay > 0
            ? menu.addAction(QIcon(QPixmap::fromImage(this->tile_image(old_overlay))), QString("Layer 2: %1 ...").arg(TileJumpBar::describe(old_overlay)))
            : menu.addAction("Layer 2: add a tile on top ...");
    QAction *act_remove = nullptr;
    if (old_overlay > 0)
        act_remove = menu.addAction("Layer 2: remove tile");
    QAction *chosen_action = menu.exec(QCursor::pos());
    if (chosen_action == nullptr) return;

    int new_ground = old_ground, new_overlay = old_overlay;
    if (chosen_action == act_remove)
        new_overlay = 0;
    else
    {
        bool layer2 = chosen_action == act_overlay;
        float d = this->distance.at(i);
        QString quality = this->manual.contains(i) ? "chosen by hand"
                        : d <= ScreenshotMatcher::GOOD ? "good match"
                        : d <= ScreenshotMatcher::ROUGH ? "similar" : "no fitting tile found";
        QString info = QString("Cell %1, %2 (%3) – choose the tile for layer %4. Left: screenshot.")
                .arg(x).arg(y).arg(quality).arg(layer2 ? 2 : 1);
        TilePickerDialog picker(this->db, this->tileset_id(), this->screenshot_cell(x, y), info,
                                layer2 ? old_overlay : old_ground, this);
        if (picker.exec() != QDialog::Accepted || picker.selected_id() < 0) return;
        if (layer2)
            new_overlay = picker.selected_id();
        else
            new_ground = picker.selected_id();
    }
    if (new_ground == old_ground && new_overlay == old_overlay) return;

    //the same (wrong) result usually appears more often, e.g. fences
    QList<int> cells;
    cells.append(i);
    int same = 0;
    for (int k = 0; k < map_w * map_h; k++)
        if (k != i && !this->manual.contains(k) && this->ground.at(k) == old_ground && this->overlay.at(k) == old_overlay)
            same++;
    if (same > 0)
    {
        int res = QMessageBox::question(this, "Import Screenshot",
                                        QString("%1 other cells have the same tiles. Change them too?").arg(same),
                                        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (res == QMessageBox::Cancel) return;
        if (res == QMessageBox::Yes)
            for (int k = 0; k < map_w * map_h; k++)
                if (k != i && !this->manual.contains(k) && this->ground.at(k) == old_ground && this->overlay.at(k) == old_overlay)
                    cells.append(k);
    }

    for (int k : cells)
    {
        this->ground[k] = new_ground;
        this->overlay[k] = new_overlay;
        this->manual.insert(k);
    }
    this->update_map_view();
}

// ---------------------------------------------------------------------------
// import
// ---------------------------------------------------------------------------

void ImportScreenshotDialog::on_button_import_clicked()
{
    if (this->ground.isEmpty() || this->matcher) return;

    RPGMapInfoController mic(this->db);
    int new_id = mic.get_lowest_available_id();
    if (new_id < 0)
    {
        QMessageBox::warning(this, "Import Screenshot", "The maximum number of maps is reached.");
        return;
    }

    QJsonDocument *doc = Factory().create_new_map();
    QJsonObject map = doc->object();
    delete doc;

    QJsonArray values;
    for (int i = 0; i < map_w * map_h; i++)
        values.append(this->ground.at(i));
    for (int i = 0; i < map_w * map_h; i++)
        values.append(this->overlay.at(i));
    for (int i = 0; i < map_w * map_h; i++)
        values.append(0);

    QJsonObject data = map.value("@data").toObject();
    data.insert("x", map_w);
    data.insert("y", map_h);
    data.insert("z", 3);
    data.insert("values", values);
    map.insert("@data", data);
    map.insert("@width", map_w);
    map.insert("@height", map_h);
    map.insert("@tileset_id", this->tileset_id());

    if (!mic.create_map_from_object(new_id, map))
    {
        QMessageBox::critical(this, "Import Screenshot", "The map could not be created.");
        return;
    }
    QString name = this->ui->line_name->text().trimmed();
    mic.set_name(new_id, name.isEmpty() ? QString("Screenshot") : name);
    this->ui->label_result->setText(QString("Imported as map %1.").arg(new_id));
    emit finished();
}

void ImportScreenshotDialog::on_button_close_clicked()
{
    this->close();
}
