#include "tilesetsavedialog.h"
#include "ui_tilesetsavedialog.h"

#include <QHeaderView>
#include <QPushButton>
#include <QStyle>

//"1 tile", "3 tiles"
static QString number(int n, const QString &one, const QString &many)
{
    return QString("%1 %2").arg(n).arg(n == 1 ? one : many);
}

TilesetSaveDialog::TilesetSaveDialog(const Info &info, const TilesetMapping &mapping, const QList<TilesetMapUse> &uses, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::TilesetSaveDialog)
{
    ui->setupUi(this);
    const int icon_size = this->style()->pixelMetric(QStyle::PM_MessageBoxIconSize);
    const QIcon warning = this->style()->standardIcon(QStyle::SP_MessageBoxWarning);
    this->ui->label_icon->setPixmap(warning.pixmap(icon_size, icon_size));
    this->ui->label_title->setText(tr("Overwrite \"%1\"?").arg(info.file_name));

    int deleted = 0, moved = 0, redrawn = 0;
    for (int i = 0; i < mapping.old_count(); i++)
    {
        int now = mapping.new_position.at(i);
        if (now < 0) deleted++;
        else if (now != i) moved++;
        if (now >= 0 && mapping.redrawn.at(i)) redrawn++;
    }
    QStringList parts;
    if (deleted > 0) parts << tr("%1 deleted").arg(number(deleted, tr("tile"), tr("tiles")));
    if (moved > 0) parts << tr("%1 moved").arg(number(moved, tr("tile"), tr("tiles")));
    if (redrawn > 0) parts << tr("%1 with a new graphic").arg(number(redrawn, tr("tile"), tr("tiles")));
    if (info.old_rows != info.new_rows) parts << tr("%1 rows instead of %2").arg(info.new_rows).arg(info.old_rows);
    if (parts.isEmpty()) parts << tr("new tiles added");
    this->ui->label_changes->setText(parts.join(", ") + ".");

    //all tilesets with this image: they get the new tiles and flags, also the ones without maps
    for (const QPair<int, QString> &tileset : info.tilesets)
    {
        int maps = 0;
        for (const TilesetMapUse &use : uses)
            if (use.tileset_id == tileset.first) maps++;
        QTreeWidgetItem *item = new QTreeWidgetItem(this->ui->tilesets);
        item->setText(0, QString("%1: %2").arg(tileset.first, 3, 10, QChar('0')).arg(tileset.second));
        item->setText(1, QString::number(maps));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    this->ui->label_tilesets->setText(tr("Tilesets with this image (%1):").arg(info.tilesets.count()));
    this->ui->tilesets->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    this->ui->tilesets->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    //as high as its rows, a long list scrolls
    this->ui->tilesets->setFixedHeight(this->ui->tilesets->header()->sizeHint().height() + 2 * this->ui->tilesets->frameWidth()
            + qBound(1, int(info.tilesets.count()), 5) * this->ui->tilesets->sizeHintForRow(0) + 2);

    //maps and events, the ones that lose something first
    int lost_cells = 0, lost_events = 0, lost_maps = 0, affected = 0;
    QList<QTreeWidgetItem*> losing, others;
    for (const TilesetMapUse &use : uses)
    {
        int empty = 0, renumbered = 0, drawn = 0;
        for (int i = 0; i < use.cells.count(); i++)
        {
            if (use.cells.at(i) == 0) continue;
            int id = TilesetMapping::FIRST + i;
            if (mapping.is_deleted(id)) empty += use.cells.at(i);
            else if (mapping.id(id) != id) renumbered += use.cells.at(i);
            if (mapping.is_redrawn(id)) drawn += use.cells.at(i);
        }

        QTreeWidgetItem *map = new QTreeWidgetItem;
        int events_here = 0;
        for (const TilesetEventUse &event : use.events)
        {
            QString result;
            bool lost = mapping.is_deleted(event.tile_id);
            if (lost)
            {
                result = tr("loses its graphic (tile %1)").arg(event.tile_id);
                events_here++;
            }
            else if (mapping.id(event.tile_id) != event.tile_id)
                result = tr("keeps its graphic (tile %1, now %2)").arg(event.tile_id).arg(mapping.id(event.tile_id));
            else if (mapping.is_redrawn(event.tile_id))
                result = tr("gets the new graphic of tile %1").arg(event.tile_id);
            if (result.isEmpty()) continue;
            QTreeWidgetItem *item = new QTreeWidgetItem;
            item->setText(0, tr("Event %1 \"%2\", page %3: %4").arg(event.event_id, 3, 10, QChar('0'))
                          .arg(event.event_name).arg(event.page + 1).arg(result));
            if (lost)
            {
                item->setIcon(0, warning);
                map->insertChild(events_here - 1, item);
            }
            else map->addChild(item);
        }
        if (empty == 0 && renumbered == 0 && drawn == 0 && map->childCount() == 0)
        {
            delete map;
            continue;
        }

        affected++;
        map->setText(0, QString("%1: %2").arg(use.map_id, 3, 10, QChar('0')).arg(use.map_name));
        map->setText(1, QString("%1").arg(use.tileset_id, 3, 10, QChar('0')));
        map->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        const int numbers[3] = {empty, renumbered, drawn};
        for (int i = 0; i < 3; i++)
        {
            map->setText(i + 2, numbers[i] > 0 ? QString::number(numbers[i]) : QString());
            map->setTextAlignment(i + 2, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (empty > 0 || events_here > 0)
        {
            map->setIcon(0, warning);
            losing.append(map);
            lost_cells += empty;
            lost_events += events_here;
            lost_maps++;
        }
        else others.append(map);
    }
    this->ui->tree->addTopLevelItems(losing + others);
    for (int i = 0; i < this->ui->tree->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *map = this->ui->tree->topLevelItem(i);
        for (int j = 0; j < map->childCount(); j++) map->child(j)->setFirstColumnSpanned(true);
        if (i < losing.count()) map->setExpanded(true);
    }
    this->ui->tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 5; i++)
        this->ui->tree->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);

    QString effect;
    if (affected == 0)
        effect = tr("No map or event uses the changed tiles.");
    else if (lost_maps == 0)
        effect = tr("%1 with changed tiles. No tile gets lost there.").arg(number(affected, tr("map"), tr("maps")));
    else
    {
        QStringList lost;
        if (lost_cells > 0) lost << number(lost_cells, tr("cell becomes empty"), tr("cells become empty"));
        if (lost_events > 0) lost << number(lost_events, tr("event page loses its graphic"), tr("event pages lose their graphic"));
        effect = "<b>" + tr("Deleted tiles are still in use: %1, on %2.")
                .arg(lost.join(tr(" and ")), number(lost_maps, tr("map"), tr("maps"))) + "</b>";
    }
    if (moved > 0)
        effect += " " + tr("Moved tiles look the same on all maps and events.");
    effect += " " + tr("Passage, priority, bush, counter and terrain flags move with their tiles.");
    this->ui->label_effect->setText(effect);
    this->ui->label_maps->setText(tr("Affected maps and events (%1):").arg(number(affected, tr("map"), tr("maps"))));
    this->ui->label_maps->setVisible(affected > 0);
    this->ui->tree->setVisible(affected > 0);

    QStringList notes;
    notes << (info.project_modified
              ? tr("The project is saved together with the image, <b>including all your other unsaved changes</b>.")
              : tr("The project is saved together with the image."));
    notes << tr("This cannot be undone in the editor.");
    this->ui->label_notes->setText(notes.join(" "));
    this->ui->check_backup->setText(tr("Keep a copy of the old image, tilesets and maps"));
    this->ui->label_backup->setText(info.backup_dir);
    connect(this->ui->check_backup, &QCheckBox::toggled, this->ui->label_backup, &QWidget::setEnabled);

    QPushButton *save = this->ui->button_box->addButton(tr("Overwrite Image and Save"), QDialogButtonBox::AcceptRole);
    save->setObjectName("button_overwrite");
    save->setAutoDefault(false);
    this->ui->button_box->button(QDialogButtonBox::Cancel)->setDefault(true);
    this->ui->button_box->button(QDialogButtonBox::Cancel)->setFocus();
    connect(this->ui->button_box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(this->ui->button_box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (affected == 0) this->adjustSize();
}

TilesetSaveDialog::~TilesetSaveDialog()
{
    delete ui;
}

bool TilesetSaveDialog::wants_backup() const
{
    return this->ui->check_backup->isChecked();
}
