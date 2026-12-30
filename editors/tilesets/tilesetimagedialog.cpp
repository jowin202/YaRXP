#include "tilesetimagedialog.h"
#include "ui_tilesetimagedialog.h"

#include <QButtonGroup>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHeaderView>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QTimer>

#include "RXIO2/fileopener.h"
#include "RXIO2/rpgdb.h"
#include "RXIO2/rxexception.h"
#include "tilesetimagedocument.h"
#include "tilesetsavedialog.h"

static const int COLUMNS = TilesetImageDocument::COLUMNS;

TilesetImageDialog::TilesetImageDialog(RPGDB *db, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::TilesetImageDialog),
    db(db),
    document(new TilesetImageDocument(this))
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose);
    this->setWindowFlag(Qt::WindowMaximizeButtonHint);

    QButtonGroup *tools = new QButtonGroup(this);
    tools->addButton(this->ui->button_select, TilesetImageView::SELECT);
    tools->addButton(this->ui->button_pencil, TilesetImageView::PENCIL);
    tools->addButton(this->ui->button_eraser, TilesetImageView::ERASER);
    tools->addButton(this->ui->button_fill, TilesetImageView::FILL);
    tools->addButton(this->ui->button_pick, TilesetImageView::PICK);
    this->draw_tool = TilesetImageView::PENCIL;
    connect(tools, &QButtonGroup::idClicked, this, &TilesetImageDialog::set_tool);

    this->ui->uses->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    this->ui->uses->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    this->ui->uses->header()->setStretchLastSection(false);

    TilesetImageView *view = this->ui->view;
    connect(view, &TilesetImageView::selection_changed, this, [=]() { this->update_buttons(); this->update_selection_info(); });
    connect(view, &TilesetImageView::hovered, this, &TilesetImageDialog::show_hint);
    connect(view, &TilesetImageView::scroll_to, this, [=](QPoint pos) { this->ui->scroll_area->ensureVisible(pos.x(), pos.y(), 0, 24); });
    connect(view, &TilesetImageView::color_picked, this, [=](const QColor &color) {
        this->set_color(color);
        this->use_draw_tool();
    });
    connect(this->ui->check_grid, &QCheckBox::toggled, view, &TilesetImageView::set_grid);
    connect(this->ui->check_ids, &QCheckBox::toggled, view, &TilesetImageView::set_ids);
    connect(this->ui->check_unused, &QCheckBox::toggled, view, &TilesetImageView::set_mark_unused);
    connect(this->ui->spin_size, &QSpinBox::valueChanged, view, &TilesetImageView::set_pen_size);
    connect(this->ui->slider_zoom, &QSlider::valueChanged, this, [=](int zoom) {
        //keep the same tiles in the middle
        QScrollBar *bar = this->ui->scroll_area->verticalScrollBar();
        double middle = (bar->value() + this->ui->scroll_area->viewport()->height() / 2.0) / view->get_zoom();
        view->set_zoom(zoom);
        this->ui->label_zoom->setText(QString("%1 %").arg(100 * zoom));
        QCoreApplication::sendPostedEvents(this->ui->scroll_area, QEvent::LayoutRequest);
        bar->setValue(qRound(middle * zoom - this->ui->scroll_area->viewport()->height() / 2.0));
    });
    connect(this->document, &TilesetImageDocument::changed, this, [=]() { this->update_buttons(); this->update_selection_info(); });

    auto shortcut = [=](const QKeySequence &keys, QPushButton *button) {
        connect(new QShortcut(keys, this), &QShortcut::activated, button, &QPushButton::click);
        button->setToolTip((button->toolTip().isEmpty() ? QString() : button->toolTip() + "\n")
                           + tr("Shortcut: %1").arg(keys.toString(QKeySequence::NativeText)));
    };
    shortcut(QKeySequence::Undo, this->ui->button_undo);
    shortcut(QKeySequence::Redo, this->ui->button_redo);
    shortcut(QKeySequence::Copy, this->ui->button_copy);
    shortcut(QKeySequence::Paste, this->ui->button_paste);
    shortcut(QKeySequence::SelectAll, this->ui->button_select_all);
    shortcut(QKeySequence(Qt::Key_Delete), this->ui->button_delete);
    connect(new QShortcut(QKeySequence(Qt::Key_Backspace), this), &QShortcut::activated, this->ui->button_delete, &QPushButton::click);

    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &TilesetImageDialog::update_buttons);

    connect(this->ui->button_close, &QPushButton::clicked, this, &QWidget::close);
    this->set_color(this->color);
    view->set_document(this->document);

    QSettings settings;
    this->ui->slider_zoom->setValue(settings.value("tilesetimage/zoom", 2).toInt());
    this->ui->check_ids->setChecked(settings.value("tilesetimage/ids", false).toBool());
    this->restoreGeometry(settings.value("tilesetimage/geometry").toByteArray());
}

TilesetImageDialog::~TilesetImageDialog()
{
    delete ui;
}

QString TilesetImageDialog::load(const QString &tileset_name)
{
    if (tileset_name.isEmpty())
        return tr("This tileset has no image.");
    this->image_path = FileOpener(this->db->tileset_dir, tileset_name).get_image_path();
    if (this->image_path.isEmpty())
        return tr("The image \"%1\" is not in the project folder, only images of the project can be edited.").arg(tileset_name);
    QString error = this->document->load(this->image_path);
    if (!error.isEmpty()) return error;
    this->image_time = QFileInfo(this->image_path).lastModified();

    emit this->db->tileset_edit_started(); //the maps are complete now
    this->tilesets = this->db->get_tilesets_with_image(this->image_path);
    this->uses = this->db->get_tileset_uses(this->tilesets, this->document->count());
    this->unused.fill(true, this->document->count());
    for (const TilesetMapUse &use : this->uses)
    {
        for (int i = 0; i < use.cells.count(); i++)
            if (use.cells.at(i) > 0) this->unused[i] = false;
        for (const TilesetEventUse &event : use.events)
            if (event.tile_id - TilesetMapping::FIRST < this->unused.count())
                this->unused[event.tile_id - TilesetMapping::FIRST] = false;
    }
    this->ui->view->set_unused(this->unused);

    this->setWindowTitle(tr("Edit Tileset Image - %1[*]").arg(QFileInfo(this->image_path).fileName()));
    this->update_buttons();
    this->update_selection_info();
    this->show_hint(-1, QPoint());
    return QString();
}

void TilesetImageDialog::show_position(int position)
{
    if (position < 0 || position >= this->document->count()) return;
    this->ui->view->set_selection({position});
    QTimer::singleShot(0, this, [=]() { //after the layout of the window is done
        QRect rect = this->ui->view->tile_rect(position);
        this->ui->scroll_area->ensureVisible(rect.center().x(), rect.center().y(), 0, this->ui->scroll_area->viewport()->height() / 2);
    });
}

void TilesetImageDialog::set_tool(int tool)
{
    if (tool == TilesetImageView::PENCIL || tool == TilesetImageView::FILL) this->draw_tool = tool;
    this->ui->view->set_tool(tool);
    this->show_hint(-1, QPoint());
}

//a color was chosen: back to the tool that uses it
void TilesetImageDialog::use_draw_tool()
{
    (this->draw_tool == TilesetImageView::FILL ? this->ui->button_fill : this->ui->button_pencil)->click();
}

void TilesetImageDialog::set_color(const QColor &color)
{
    this->color = color;
    this->ui->view->set_color(color);
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::white); //under half transparent colors
    QPainter painter(&pixmap);
    painter.fillRect(pixmap.rect(), color);
    painter.setPen(Qt::black);
    painter.drawRect(0, 0, 15, 15);
    painter.end();
    this->ui->button_color->setIcon(QIcon(pixmap));
}

void TilesetImageDialog::update_buttons()
{
    const bool selected = !this->ui->view->get_selection().isEmpty();
    const bool image = QGuiApplication::clipboard()->mimeData() != nullptr && QGuiApplication::clipboard()->mimeData()->hasImage();
    for (QPushButton *button : {this->ui->button_delete, this->ui->button_delete_close_gap, this->ui->button_copy,
                                this->ui->button_replace, this->ui->button_export, this->ui->button_insert_above,
                                this->ui->button_insert_below, this->ui->button_delete_rows, this->ui->button_select_none})
        button->setEnabled(selected);
    this->ui->button_paste->setEnabled(selected && image);
    this->ui->button_undo->setEnabled(this->document->can_undo());
    this->ui->button_redo->setEnabled(this->document->can_redo());

    const bool modified = this->document->is_modified();
    this->ui->button_save->setEnabled(modified);
    this->setWindowModified(modified);

    const TilesetMapping mapping = this->document->mapping();
    int deleted = 0, moved = 0, changed = 0, in_use = 0;
    for (int i = 0; i < mapping.old_count(); i++)
    {
        int now = mapping.new_position.at(i);
        if (now < 0)
        {
            deleted++;
            if (!this->unused.value(i, true)) in_use++;
        }
        else if (now != i) moved++;
    }
    for (int i = 0; i < this->document->count(); i++)
        if (this->document->is_changed(i)) changed++;
    QString text = tr("Rows: %1").arg(this->document->rows());
    if (this->document->rows() * COLUMNS != this->document->original_count())
        text += tr(" (before: %1)").arg(this->document->original_count() / COLUMNS);
    text += "\n" + tr("Deleted tiles: %1").arg(deleted);
    if (in_use > 0) text += tr(" (%1 in use!)").arg(in_use);
    text += "\n" + tr("Moved tiles: %1").arg(moved);
    text += "\n" + tr("New graphics: %1").arg(changed);
    this->ui->label_changes->setText(text);
}

void TilesetImageDialog::update_selection_info()
{
    const QSet<int> &selection = this->ui->view->get_selection();
    this->ui->uses->clear();
    if (selection.isEmpty())
    {
        this->ui->label_selection->setText(tr("Nothing selected"));
        return;
    }

    QVector<int> sources;
    for (int i : selection)
        if (this->document->tile(i).source >= 0) sources.append(this->document->tile(i).source);
    const QSet<int> source_set(sources.begin(), sources.end());

    int cells = 0, pages = 0;
    for (const TilesetMapUse &use : this->uses)
    {
        int here = 0;
        for (int source : sources) here += use.cells.value(source);
        QTreeWidgetItem *map = new QTreeWidgetItem;
        for (const TilesetEventUse &event : use.events)
        {
            if (!source_set.contains(event.tile_id - TilesetMapping::FIRST)) continue;
            QTreeWidgetItem *item = new QTreeWidgetItem(map);
            item->setText(0, tr("Event %1 \"%2\", page %3").arg(event.event_id, 3, 10, QChar('0')).arg(event.event_name).arg(event.page + 1));
            pages++;
        }
        if (here == 0 && map->childCount() == 0)
        {
            delete map;
            continue;
        }
        cells += here;
        map->setText(0, QString("%1: %2").arg(use.map_id, 3, 10, QChar('0')).arg(use.map_name));
        map->setText(1, here > 0 ? QString::number(here) : QString());
        map->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        this->ui->uses->addTopLevelItem(map);
    }
    this->ui->uses->expandAll();

    QString text = selection.count() == 1 ? tr("Tile %1").arg(*selection.constBegin() + TilesetMapping::FIRST)
                                          : tr("%1 tiles").arg(selection.count());
    if (cells == 0 && pages == 0)
        text += tr(", not used on any map");
    else
    {
        const int maps = this->ui->uses->topLevelItemCount();
        text += maps == 1 ? tr(", used on 1 map") : tr(", used on %1 maps").arg(maps);
        if (pages > 0) text += pages == 1 ? tr(" and by 1 event page") : tr(" and by %1 event pages").arg(pages);
    }
    this->ui->label_selection->setText(text);
}

void TilesetImageDialog::show_hint(int position, const QPoint &pixel)
{
    if (position >= 0)
    {
        QString text = tr("Tile %1 (column %2, row %3)").arg(position + TilesetMapping::FIRST).arg(position % COLUMNS).arg(position / COLUMNS);
        if (!this->ui->button_select->isChecked())
            text += tr(", pixel %1, %2").arg(pixel.x()).arg(pixel.y());
        const int source = this->document->tile(position).source;
        if (source < 0) text += tr(", new");
        else if (source != position) text += tr(", was tile %1").arg(source + TilesetMapping::FIRST);
        this->ui->label_hint->setText(text);
        return;
    }
    if (this->ui->button_select->isChecked())
        this->ui->label_hint->setText(tr("Drag to select tiles, drag selected tiles to move them. The numbers at the left select whole rows."));
    else if (this->ui->button_pick->isChecked())
        this->ui->label_hint->setText(tr("Click a pixel to draw with its color."));
    else if (this->ui->button_fill->isChecked())
        this->ui->label_hint->setText(tr("Click to fill the area that has the color of the pixel, also across tiles. Hold Shift to stay inside the tile."));
    else
        this->ui->label_hint->setText(tr("Hold the mouse button to draw. The image is only overwritten when you save it."));
}

void TilesetImageDialog::select(const QSet<int> &selection)
{
    this->ui->view->set_selection(selection);
    if (selection.isEmpty()) return;
    int first = *std::min_element(selection.begin(), selection.end());
    QRect rect = this->ui->view->tile_rect(first);
    QCoreApplication::sendPostedEvents(this->ui->scroll_area, QEvent::LayoutRequest);
    this->ui->scroll_area->ensureVisible(rect.center().x(), rect.center().y(), 0, rect.height());
}

QList<int> TilesetImageDialog::selected_rows() const
{
    QSet<int> rows;
    for (int i : this->ui->view->get_selection()) rows.insert(i / COLUMNS);
    QList<int> result = rows.values();
    std::sort(result.begin(), result.end());
    return result;
}

void TilesetImageDialog::on_button_undo_clicked() { this->document->undo(); }
void TilesetImageDialog::on_button_redo_clicked() { this->document->redo(); }

void TilesetImageDialog::on_button_color_clicked()
{
    QColor chosen = QColorDialog::getColor(this->color, this, tr("Choose Color"), QColorDialog::ShowAlphaChannel);
    if (!chosen.isValid()) return;
    this->set_color(chosen);
    this->use_draw_tool();
}

void TilesetImageDialog::on_button_delete_clicked()
{
    this->select(this->document->clear_tiles(this->ui->view->get_selection()));
}

void TilesetImageDialog::on_button_delete_close_gap_clicked()
{
    this->select(this->document->remove_tiles(this->ui->view->get_selection()));
}

void TilesetImageDialog::on_button_copy_clicked()
{
    QGuiApplication::clipboard()->setImage(this->document->copy(this->ui->view->get_selection()));
}

//the top left corner of the selection, like copy() takes it: a copy that is pasted on its own
//selection lands where it came from, also when the selection is not a rectangle
int TilesetImageDialog::paste_position() const
{
    int column = COLUMNS - 1, row = this->document->rows() - 1;
    for (int i : this->ui->view->get_selection())
    {
        column = qMin(column, i % COLUMNS);
        row = qMin(row, i / COLUMNS);
    }
    return row * COLUMNS + column;
}

//a tileset is 8 tiles wide: asks before the rest of a wider image is left out
bool TilesetImageDialog::accept_width(const QImage &image, const QString &title)
{
    const int width = TilesetImageDocument::SIZE * COLUMNS;
    if (image.width() <= width) return true;
    return QMessageBox::warning(this, title,
                                tr("The image is %1 pixels wide, a tileset is %2 pixels wide. Only its left %3 columns of tiles are used, the rest is left out.")
                                .arg(image.width()).arg(width).arg(COLUMNS),
                                QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) == QMessageBox::Ok;
}

void TilesetImageDialog::on_button_paste_clicked()
{
    const QImage image = QGuiApplication::clipboard()->image();
    if (this->ui->view->get_selection().isEmpty() || image.isNull()) return;
    if (!this->accept_width(image, tr("Paste"))) return;
    this->select(this->document->paste(image, this->paste_position()));
}

QString TilesetImageDialog::choose_image(const QString &title)
{
    QSettings settings;
    QStringList patterns;
    const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    for (const QByteArray &format : formats) patterns << "*." + format;
    QString name = QFileDialog::getOpenFileName(this, title, settings.value("tilesetimage/dir").toString(),
                                                tr("Images (%1)").arg(patterns.join(' ')));
    if (!name.isEmpty()) settings.setValue("tilesetimage/dir", QFileInfo(name).absolutePath());
    return name;
}

void TilesetImageDialog::on_button_replace_clicked()
{
    QString name = this->choose_image(tr("Replace Tiles with Image"));
    if (name.isEmpty()) return;
    QImage image(name);
    if (image.isNull() || this->ui->view->get_selection().isEmpty())
        QMessageBox::warning(this, tr("Replace Tiles"), tr("The image could not be read."));
    else if (this->accept_width(image, tr("Replace Tiles")))
        this->select(this->document->paste(image, this->paste_position()));
}

void TilesetImageDialog::on_button_append_clicked()
{
    QString name = this->choose_image(tr("Append Image"));
    if (name.isEmpty()) return;
    QImage image(name);
    if (image.isNull())
        QMessageBox::warning(this, tr("Append Image"), tr("The image could not be read."));
    else if (this->accept_width(image, tr("Append Image")))
        this->select(this->document->append(image));
}

void TilesetImageDialog::on_button_export_clicked()
{
    QSettings settings;
    QString suggestion = QDir(settings.value("tilesetimage/dir").toString())
            .filePath(QFileInfo(this->image_path).completeBaseName() + " tiles.png");
    QString name = QFileDialog::getSaveFileName(this, tr("Export Selected Tiles"), suggestion, tr("PNG Image (*.png)"));
    if (name.isEmpty()) return;
    settings.setValue("tilesetimage/dir", QFileInfo(name).absolutePath());
    if (!this->document->copy(this->ui->view->get_selection()).save(name, "PNG"))
        QMessageBox::warning(this, tr("Export Selected Tiles"), tr("Could not write %1.").arg(QDir::toNativeSeparators(name)));
}

void TilesetImageDialog::insert_rows(bool above)
{
    const QList<int> rows = this->selected_rows();
    if (rows.isEmpty()) return;
    bool ok = false;
    int number = QInputDialog::getInt(this, tr("Insert Rows"), tr("Number of empty rows:"), 1, 1, 500, 1, &ok);
    if (ok) this->select(this->document->insert_rows(above ? rows.first() : rows.last() + 1, number));
}

void TilesetImageDialog::on_button_insert_above_clicked() { this->insert_rows(true); }
void TilesetImageDialog::on_button_insert_below_clicked() { this->insert_rows(false); }

void TilesetImageDialog::on_button_delete_rows_clicked()
{
    const QList<int> rows = this->selected_rows();
    this->select(this->document->remove_rows(QSet<int>(rows.begin(), rows.end())));
}

void TilesetImageDialog::on_button_remove_empty_clicked()
{
    //blank tiles that are on a map stay: they can carry a passage or terrain flag
    QSet<int> rows;
    for (int row = 0; row < this->document->rows(); row++)
    {
        bool empty = true;
        for (int i = row * COLUMNS; i < (row + 1) * COLUMNS && empty; i++)
        {
            const TilesetImageDocument::Slot &slot = this->document->tile(i);
            empty = (slot.source < 0 || this->unused.value(slot.source)) && TilesetImageDocument::is_blank(slot.image);
        }
        if (empty) rows.insert(row);
    }
    if (rows.isEmpty())
    {
        QMessageBox::information(this, tr("Remove Empty Rows"), tr("There are no empty rows. Rows whose blank tiles are used on a map are kept."));
        return;
    }
    this->select(this->document->remove_rows(rows));
}

void TilesetImageDialog::on_button_select_all_clicked()
{
    this->ui->button_select->click();
    this->ui->view->select_rows(0, this->document->rows() - 1);
}

void TilesetImageDialog::on_button_select_none_clicked()
{
    this->ui->view->set_selection(QSet<int>());
}

void TilesetImageDialog::on_button_select_unused_clicked()
{
    QSet<int> tiles;
    for (int i = 0; i < this->document->count(); i++)
    {
        const TilesetImageDocument::Slot &slot = this->document->tile(i);
        if (slot.source >= 0 && this->unused.value(slot.source) && !TilesetImageDocument::is_blank(slot.image))
            tiles.insert(i);
    }
    this->ui->button_select->click();
    this->ui->view->set_selection(tiles);
}

void TilesetImageDialog::on_button_save_clicked()
{
    if (!this->document->is_modified()) return;
    const TilesetMapping mapping = this->document->mapping();
    const QFileInfo file(this->image_path);

    if (file.lastModified() != this->image_time
            && QMessageBox::warning(this, tr("Image Changed"),
                                    tr("\"%1\" was changed by another program since it was opened here. Those changes get lost if you continue.").arg(file.fileName()),
                                    QMessageBox::Ignore | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ignore)
        return;

    const QString backup = "Tileset Backups/" + file.completeBaseName() + " " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss");
    TilesetSaveDialog::Info info;
    info.file_name = file.fileName();
    info.old_rows = this->document->original_count() / COLUMNS;
    info.new_rows = this->document->rows();
    info.backup_dir = backup;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    info.project_modified = this->db->is_modified();
    QGuiApplication::restoreOverrideCursor();
    for (int id : this->tilesets)
        info.tilesets.append({id, this->db->get_object_name(RPGDB::TILESETS, id)});

    TilesetSaveDialog question(info, mapping, this->uses, this);
    if (question.exec() != QDialog::Accepted) return;

    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    try
    {
        this->db->apply_tileset_image(this->image_path, this->document->image(), mapping, this->tilesets,
                                      question.wants_backup() ? QDir(this->db->project_dir).filePath(backup) : QString());
    }
    catch (const RXException &e)
    {
        QGuiApplication::restoreOverrideCursor();
        QMessageBox::critical(this, tr("Error"), tr("The image was not saved, nothing was changed:") + "\n" + e.message());
        return;
    }
    QGuiApplication::restoreOverrideCursor();

    //a tileset that was copied in the database before (Ctrl+C) still has the flags of the old image
    QSettings settings;
    QJsonParseError error;
    const QJsonObject copied = QJsonDocument::fromJson(settings.value("copied_tilesets").toByteArray(), &error).object();
    const QString copied_image = copied.value("@tileset_name").toString();
    if (error.error == QJsonParseError::NoError && !copied_image.isEmpty()
            && settings.value("copied_tilesets_path").toString() == this->db->tileset_dir
            && FileOpener(this->db->tileset_dir, copied_image).get_image_path() == this->image_path)
        settings.setValue("copied_tilesets", QJsonDocument(mapping.tileset(copied)).toJson(QJsonDocument::Compact));

    emit image_saved();
    this->document->load(this->image_path); //nothing left to discard
    this->close();
}

bool TilesetImageDialog::may_discard()
{
    return !this->document->is_modified()
            || QMessageBox::question(this, tr("Discard Changes?"), tr("The changes of the tileset image are not saved. Discard them?"),
                                     QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Discard;
}

//Escape: like closing the window, so that the changes are asked for
void TilesetImageDialog::reject()
{
    this->close();
}

void TilesetImageDialog::closeEvent(QCloseEvent *event)
{
    if (!this->may_discard())
    {
        event->ignore();
        return;
    }
    QSettings settings;
    settings.setValue("tilesetimage/geometry", this->saveGeometry());
    settings.setValue("tilesetimage/zoom", this->ui->slider_zoom->value());
    settings.setValue("tilesetimage/ids", this->ui->check_ids->isChecked());
    event->accept();
}
