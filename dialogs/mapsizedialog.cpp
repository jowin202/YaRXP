#include "mapsizedialog.h"
#include "ui_mapsizedialog.h"

#include <QPainter>
#include <QPushButton>
#include <QRegion>
#include <QTreeWidgetItem>

MapSizeDialog::MapSizeDialog(int map_id, const QString &map_name, const QJsonObject &map, const QList<MapReference> &references,
                             const QImage &image, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::MapSizeDialog)
{
    ui->setupUi(this);
    this->map_id = map_id;
    this->width = map.value("@width").toInt();
    this->height = map.value("@height").toInt();
    this->references = references;
    this->image = image;

    const QJsonObject events = map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
        if (it.value().isObject())
            this->events.append(QPoint(it.value().toObject().value("@x").toInt(), it.value().toObject().value("@y").toInt()));

    this->ui->label_map->setText(QString("<b>%1: %2</b>, %3 x %4 tiles").arg(map_id, 3, 10, QChar('0')).arg(map_name.toHtmlEscaped())
                                 .arg(this->width).arg(this->height));
    this->ui->tree_references->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    this->ui->tree_references->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    this->ui->tree_references->header()->setStretchLastSection(false);

    for (QSpinBox *spin : {this->ui->spin_left, this->ui->spin_top, this->ui->spin_right, this->ui->spin_bottom})
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, &MapSizeDialog::update_all);
    connect(this->ui->check_adjust, &QCheckBox::toggled, this, &MapSizeDialog::update_all);
    connect(this->ui->tree_references, &QTreeWidget::itemChanged, this, [=](QTreeWidgetItem *item, int) {
        if (this->updating || item->parent() != nullptr) return;
        this->unchecked.insert(item->data(0, Qt::UserRole).toInt(), item->checkState(0) != Qt::Checked);
        this->update_notes(this->move());
    });
    connect(this->ui->button_box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(this->ui->button_box, &QDialogButtonBox::rejected, this, &QDialog::reject);

    this->update_all();
    this->ui->spin_top->setFocus();
    this->ui->spin_top->selectAll();
}

MapSizeDialog::~MapSizeDialog()
{
    delete ui;
}

MapMove MapSizeDialog::move() const
{
    return MapMove::from_sides(this->map_id, this->width, this->height, this->ui->spin_left->value(), this->ui->spin_top->value(),
                               this->ui->spin_right->value(), this->ui->spin_bottom->value());
}

int MapSizeDialog::kinds() const
{
    const MapMove move = this->move();
    if (!this->ui->check_adjust->isChecked() || !move.moves()) return 0;
    int kinds = 0;
    for (const MapReference &reference : this->references)
        if (!this->unchecked.value(reference.kind, false))
            kinds |= reference.kind;
    return kinds;
}

bool MapSizeDialog::is_valid(const MapMove &move) const
{
    return move.width >= 1 && move.height >= 1 && move.width <= MAX_SIZE && move.height <= MAX_SIZE;
}

bool MapSizeDialog::is_lost(const MapReference &reference, const MapMove &move) const
{
    return reference.axis == MapReference::POINT && !move.inside(move.moved(reference.pos));
}

bool MapSizeDialog::is_affected(const MapReference &reference, const MapMove &move) const
{
    if (reference.axis == MapReference::X) return move.dx != 0;
    if (reference.axis == MapReference::Y) return move.dy != 0;
    return move.moves() || this->is_lost(reference, move);
}

void MapSizeDialog::update_all()
{
    const MapMove move = this->move();
    const bool valid = this->is_valid(move);

    QString size = QString("New size: <b>%1 x %2</b> tiles").arg(move.width).arg(move.height);
    if (!valid)
        size = QString("<span style=\"color:#c00000\">A map has between 1 and %1 tiles in each direction: %2 x %3 is not possible.</span>")
                .arg(MAX_SIZE).arg(move.width).arg(move.height);
    else if (move.moves())
    {
        QStringList parts;
        if (move.dx != 0) parts << QString("%1 to the %2").arg(qAbs(move.dx)).arg(move.dx > 0 ? "right" : "left");
        if (move.dy != 0) parts << QString("%1 %2").arg(qAbs(move.dy)).arg(move.dy > 0 ? "down" : "up");
        size += QString(". Tiles and events get new positions: %1.").arg(parts.join(" and "));
    }
    this->ui->label_size->setText(size);
    this->ui->button_box->button(QDialogButtonBox::Ok)->setEnabled(valid && (move.moves() || move.changes_size()));

    this->update_preview(move);
    this->update_tree(move);
    this->update_notes(move);
}

void MapSizeDialog::update_tree(const MapMove &move)
{
    QTreeWidget *tree = this->ui->tree_references;
    this->updating = true;
    tree->clear();

    const QColor red(0xc0, 0, 0);
    bool any = false;
    //## POKEMON ESSENTIALS ONLY: the last two kinds. A project without it has no positions of
    //## these kinds, so their groups do not appear
    for (int kind : {MapReferences::START, MapReferences::TRANSFERS, MapReferences::EVENT_LOCATIONS,
                     MapReferences::CONNECTIONS, MapReferences::PBS_POSITIONS})
    {
        QTreeWidgetItem *group = nullptr;
        for (const MapReference &reference : this->references)
        {
            if (reference.kind != kind || !this->is_valid(move) || !this->is_affected(reference, move)) continue;
            if (group == nullptr)
            {
                group = new QTreeWidgetItem(tree);
                group->setData(0, Qt::UserRole, kind);
                group->setFirstColumnSpanned(true);
                QFont font = group->font(0);
                font.setBold(true);
                group->setFont(0, font);
                //without a move there is nothing to choose: the positions only can get lost
                if (move.moves())
                    group->setCheckState(0, this->unchecked.value(kind, false) ? Qt::Unchecked : Qt::Checked);
            }
            QTreeWidgetItem *item = new QTreeWidgetItem(group);
            item->setText(0, reference.where + ": " + reference.what);
            item->setToolTip(0, item->text(0));
            const QPoint moved = move.moved(reference.pos);
            QString position = reference.text(reference.pos);
            if (moved != reference.pos) position += QString::fromUtf8(" \u2192 ") + reference.text(moved);
            if (this->is_lost(reference, move))
            {
                position += moved != reference.pos ? " (outside of the map)" : " (removed)";
                item->setForeground(0, red);
                item->setForeground(1, red);
            }
            item->setText(1, position);
            any = true;
        }
        if (group != nullptr)
        {
            group->setText(0, QString("%1 (%2)").arg(MapReferences::kind_name(kind)).arg(group->childCount()));
            group->setExpanded(true);
        }
    }

    if (!any)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(tree);
        item->setFirstColumnSpanned(true);
        item->setFlags(Qt::NoItemFlags);
        if (this->references.isEmpty())
            item->setText(0, "No position on this map is stored in another place.");
        else if (!move.moves())
            item->setText(0, "Nothing gets a new position: tiles are only added or removed at the right or at the bottom.");
        else
            item->setText(0, "No stored position changes.");
    }
    this->ui->check_adjust->setEnabled(any && move.moves());
    //the lines stay readable when nothing is moved: they show what will point to other tiles
    this->updating = false;
}

void MapSizeDialog::update_notes(const MapMove &move)
{
    QStringList notes;
    if (this->is_valid(move))
    {
        const QString red = "<span style=\"color:#c00000\">%1</span>";
        int removed_events = 0;
        for (const QPoint &pos : this->events)
            if (!move.inside(move.moved(pos)))
                removed_events++;
        if (removed_events > 0)
            notes << red.arg(removed_events == 1 ? QString("1 event is on a tile that is removed: it is deleted.")
                                                 : QString("%1 events are on tiles that are removed: they are deleted.").arg(removed_events));

        int lost = 0, moving = 0;
        int pbs = 0; //## POKEMON ESSENTIALS ONLY: positions in its PBS files that move
        for (const MapReference &reference : this->references)
        {
            if (!this->is_affected(reference, move)) continue;
            if (this->is_lost(reference, move)) lost++;
            if (move.moves())
            {
                moving++;
                if ((reference.kind & MapReferences::PBS) && (this->kinds() & reference.kind)) pbs++;
            }
        }
        if (lost > 0)
            notes << red.arg(lost == 1 ? QString("1 stored position is on a tile that is removed. It points outside of the map afterwards.")
                                       : QString("%1 stored positions are on tiles that are removed. They point outside of the map afterwards.").arg(lost));
        if (moving > 0 && this->kinds() == 0)
            notes << red.arg("The stored positions are not moved: they point to other tiles than before.");
        else if (moving > 0 && this->kinds() != MapReferences::ALL)
        {
            int kept = 0;
            for (const MapReference &reference : this->references)
                if (this->is_affected(reference, move) && !(this->kinds() & reference.kind))
                    kept++;
            if (kept > 0)
                notes << red.arg(QString("%1 of the stored positions are not moved: they point to other tiles than before.").arg(kept));
        }
        if (pbs > 0) //## POKEMON ESSENTIALS ONLY
            notes << "The PBS files are written when the project is saved.";
        if (move.moves())
            notes << "Not found: positions that come from variables or from scripts.";
    }
    this->ui->label_notes->setText(notes.join("<br>"));
}

void MapSizeDialog::update_preview(const MapMove &move)
{
    const QSize canvas = this->ui->label_preview->minimumSize() - QSize(8, 8);
    QPixmap pixmap(canvas);
    pixmap.fill(Qt::transparent);
    if (!this->is_valid(move) || this->width <= 0 || this->height <= 0)
    {
        this->ui->label_preview->setPixmap(pixmap);
        return;
    }

    //everything in tiles of the old map: it is at (0,0), the new one starts at (-dx,-dy)
    const QRect old_map(0, 0, this->width, this->height);
    const QRect new_map(-move.dx, -move.dy, move.width, move.height);
    const QRect all = old_map.united(new_map);
    const double scale = qMin((canvas.width() - 4) / double(all.width()), (canvas.height() - 4) / double(all.height()));
    const QPointF origin((canvas.width() - scale * all.width()) / 2 - scale * all.left(),
                         (canvas.height() - scale * all.height()) / 2 - scale * all.top());
    auto pixels = [&](const QRect &tiles) {
        return QRectF(origin.x() + scale * tiles.left(), origin.y() + scale * tiles.top(), scale * tiles.width(), scale * tiles.height()).toRect();
    };

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (this->image.isNull())
        painter.fillRect(pixels(old_map), QColor(128, 128, 128));
    else
        painter.drawImage(pixels(old_map), this->image);

    //new tiles, and tiles that are removed
    const QRegion added = QRegion(pixels(new_map)) - QRegion(pixels(old_map));
    for (const QRect &rect : added)
    {
        painter.fillRect(rect, QColor(60, 170, 60, 90));
        painter.fillRect(rect, QBrush(QColor(30, 120, 30), Qt::BDiagPattern));
    }
    const QRegion removed = QRegion(pixels(old_map)) - QRegion(pixels(new_map));
    for (const QRect &rect : removed)
    {
        painter.fillRect(rect, QColor(200, 30, 30, 150));
        painter.fillRect(rect, QBrush(QColor(120, 0, 0), Qt::FDiagPattern));
    }

    QPen pen(this->palette().color(QPalette::WindowText));
    pen.setWidth(2);
    pen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(pixels(new_map).adjusted(1, 1, -1, -1));
    painter.end();
    this->ui->label_preview->setPixmap(pixmap);
}
