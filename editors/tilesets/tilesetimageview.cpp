#include "tilesetimageview.h"

#include <QMouseEvent>
#include <QPainter>

#include "tile.h"
#include "tilesetimagedocument.h"

static const int TILE = TilesetImageDocument::SIZE;
static const int COLUMNS = TilesetImageDocument::COLUMNS;

TilesetImageView::TilesetImageView(QWidget *parent) : QWidget(parent)
{
    this->setMouseTracking(true);
    this->setFocusPolicy(Qt::StrongFocus);
}

void TilesetImageView::set_document(TilesetImageDocument *document)
{
    this->document = document;
    connect(document, &TilesetImageDocument::changed, this, [=]() {
        //changed by a shortcut while the mouse was dragging (the view itself finishes its action
        //first): the stroke was ended, and tiles that were being moved may be gone
        this->action = NOTHING;
        this->document_changed();
    });
    this->document_changed();
}

void TilesetImageView::document_changed()
{
    //the minimum first: with the old one the view could not get smaller (zooming out, deleted rows)
    this->setMinimumSize(this->sizeHint());
    this->resize(this->sizeHint());
    //rows may be gone
    QSet<int> valid;
    for (int i : this->selection)
        if (i < this->document->count()) valid.insert(i);
    if (valid != this->selection) this->set_selection(valid);
    this->update();
}

void TilesetImageView::set_tool(int tool)
{
    this->tool = tool;
    this->setCursor(tool == SELECT ? Qt::ArrowCursor : Qt::CrossCursor);
    this->update();
}

void TilesetImageView::set_zoom(int zoom)
{
    this->zoom = qBound(1, zoom, 16);
    if (this->document) this->document_changed();
}

void TilesetImageView::set_selection(const QSet<int> &selection)
{
    this->selection = selection;
    this->update();
    emit selection_changed();
}

void TilesetImageView::select_rows(int from, int to)
{
    QSet<int> rows;
    for (int y = qMax(0, qMin(from, to)); y <= qMin(qMax(from, to), this->document->rows() - 1); y++)
        for (int x = 0; x < COLUMNS; x++) rows.insert(y * COLUMNS + x);
    this->set_selection(rows);
}

int TilesetImageView::tile_size() const { return TILE * this->zoom; }

QSize TilesetImageView::sizeHint() const
{
    if (this->document == nullptr) return QSize(HEADER + COLUMNS * tile_size(), tile_size());
    return QSize(HEADER + COLUMNS * tile_size() + 1, this->document->rows() * tile_size() + 1);
}

QRect TilesetImageView::tile_rect(int position) const
{
    return QRect(HEADER + position % COLUMNS * tile_size(), position / COLUMNS * tile_size(), tile_size(), tile_size());
}

QPoint TilesetImageView::pixel_at(const QPoint &pos) const
{
    return QPoint(qFloor((pos.x() - HEADER) / double(this->zoom)), qFloor(pos.y() / double(this->zoom)));
}

QPoint TilesetImageView::cell_at(const QPoint &pos) const
{
    QPoint pixel = this->pixel_at(pos);
    return QPoint(qBound(0, qFloor(pixel.x() / double(TILE)), COLUMNS - 1),
                  qBound(0, qFloor(pixel.y() / double(TILE)), this->document->rows() - 1));
}

bool TilesetImageView::is_inside(const QPoint &pos) const
{
    QPoint pixel = this->pixel_at(pos);
    return pixel.x() >= 0 && pixel.y() >= 0 && pixel.x() < COLUMNS * TILE && pixel.y() < this->document->rows() * TILE;
}

void TilesetImageView::paintEvent(QPaintEvent *event)
{
    if (this->document == nullptr) return;
    QPainter painter(this);
    const int size = this->tile_size();
    const int first = qMax(0, event->rect().top() / size);
    const int last = qMin(this->document->rows() - 1, event->rect().bottom() / size);
    const QColor accent = this->palette().color(QPalette::Highlight);

    //checkerboard: 8 pixels of the image, neutral in light and dark themes
    const int square = 8 * this->zoom;
    QPixmap pattern(2 * square, 2 * square);
    pattern.fill(QColor(0xc8, 0xc8, 0xc8));
    {
        QPainter p(&pattern);
        p.fillRect(0, 0, square, square, QColor(0xe6, 0xe6, 0xe6));
        p.fillRect(square, square, square, square, QColor(0xe6, 0xe6, 0xe6));
    }
    painter.drawTiledPixmap(QRect(HEADER, first * size, COLUMNS * size, (last - first + 1) * size), pattern);

    const QPoint offset = this->current_cell - this->press_cell;
    const bool moving = this->action == MOVE && !offset.isNull();

    for (int y = first; y <= last; y++)
        for (int x = 0; x < COLUMNS; x++)
        {
            const int i = y * COLUMNS + x;
            const QRect rect = this->tile_rect(i);
            const TilesetImageDocument::Slot &slot = this->document->tile(i);
            painter.setOpacity(moving && this->selection.contains(i) ? 0.35 : 1);
            painter.drawImage(rect, slot.image);
            painter.setOpacity(1);

            if (this->mark_unused && slot.source >= 0 && this->unused.value(slot.source))
            {
                painter.fillRect(rect, QColor(0, 0, 0, 90));
                painter.fillRect(rect, QBrush(QColor(255, 255, 255, 110), Qt::BDiagPattern));
            }
        }

    if (this->grid)
    {
        painter.setPen(QColor(0, 0, 0, 70));
        for (int x = 0; x <= COLUMNS; x++)
            painter.drawLine(HEADER + x * size, first * size, HEADER + x * size, (last + 1) * size);
        for (int y = first; y <= last + 1; y++)
            painter.drawLine(HEADER, y * size, HEADER + COLUMNS * size, y * size);
    }

    if (this->ids)
        for (int i = first * COLUMNS; i < (last + 1) * COLUMNS; i++)
            Tile::draw_id(&painter, this->tile_rect(i), TilesetMapping::FIRST + i);

    //selection: tinted, with a frame around the whole area
    auto draw_area = [&](const QSet<int> &area, const QPoint &shift, const QColor &frame) {
        auto has = [&](int x, int y) { return x >= 0 && x < COLUMNS && area.contains(y * COLUMNS + x); };
        //the white line first everywhere, so that it does not cut the frame between two tiles
        for (const QPen &pen : {QPen(Qt::white, 4), QPen(frame, 2)})
            for (int y = first - shift.y(); y <= last - shift.y(); y++)
                for (int x = 0; x < COLUMNS; x++)
                {
                    if (!has(x, y)) continue;
                    const QRect r(HEADER + (x + shift.x()) * size, (y + shift.y()) * size, size, size);
                    if (pen.width() == 4)
                    {
                        QColor tint = frame;
                        tint.setAlpha(60);
                        painter.fillRect(r, tint);
                    }
                    painter.setPen(pen);
                    if (!has(x, y - 1)) painter.drawLine(r.left(), r.top(), r.left() + size, r.top());
                    if (!has(x, y + 1)) painter.drawLine(r.left(), r.top() + size, r.left() + size, r.top() + size);
                    if (!has(x - 1, y)) painter.drawLine(r.left(), r.top(), r.left(), r.top() + size);
                    if (!has(x + 1, y)) painter.drawLine(r.left() + size, r.top(), r.left() + size, r.top() + size);
                }
    };
    if (moving)
    {
        bool possible = this->document->can_move(this->selection, offset.x(), offset.y());
        for (int i : this->selection)
        {
            QRect rect = this->tile_rect(i).translated(offset * size);
            if (rect.intersects(event->rect())) painter.drawImage(rect, this->document->tile(i).image);
        }
        draw_area(this->selection, offset, possible ? accent : QColor(0xd0, 0x30, 0x30));
    }
    else
        draw_area(this->selection, QPoint(0, 0), accent);

    //where the pencil is going to draw
    if ((this->tool == PENCIL || this->tool == ERASER) && this->hover_pixel.x() >= 0)
    {
        QPoint corner = this->hover_pixel - QPoint(this->pen_size / 2, this->pen_size / 2);
        QRect rect(HEADER + corner.x() * this->zoom, corner.y() * this->zoom, this->pen_size * this->zoom, this->pen_size * this->zoom);
        painter.setPen(Qt::white);
        painter.drawRect(rect.adjusted(-1, -1, 0, 0));
        painter.setPen(Qt::black);
        painter.drawRect(rect.adjusted(-2, -2, 1, 1));
    }

    //row numbers
    painter.fillRect(QRect(0, first * size, HEADER, (last - first + 1) * size), this->palette().color(QPalette::Button));
    for (int y = first; y <= last; y++)
    {
        QRect rect(0, y * size, HEADER, size);
        bool selected = true;
        for (int x = 0; x < COLUMNS; x++) selected = selected && this->selection.contains(y * COLUMNS + x);
        if (selected) painter.fillRect(rect, accent);
        painter.setPen(this->palette().color(selected ? QPalette::HighlightedText : QPalette::ButtonText));
        painter.drawText(rect.adjusted(0, 0, -6, 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(y));
        painter.setPen(this->palette().color(QPalette::Mid));
        painter.drawLine(rect.bottomLeft(), rect.bottomRight());
    }
}

void TilesetImageView::update_rubber(const QPoint &cell)
{
    if (this->action == ROWS)
    {
        this->select_rows(this->anchor.y(), cell.y());
        return;
    }
    QSet<int> tiles = this->selection_before;
    for (int y = qMin(this->anchor.y(), cell.y()); y <= qMax(this->anchor.y(), cell.y()); y++)
        for (int x = qMin(this->anchor.x(), cell.x()); x <= qMax(this->anchor.x(), cell.x()); x++)
            tiles.insert(y * COLUMNS + x);
    this->set_selection(tiles);
}

//a line of pixels, also when the mouse is faster than the events
void TilesetImageView::stroke_to(const QPoint &pixel)
{
    const QColor color = this->tool == ERASER ? QColor(0, 0, 0, 0) : this->color;
    const QPoint way = pixel - this->last_pixel;
    const int steps = qMax(1, qMax(qAbs(way.x()), qAbs(way.y())));
    for (int i = 0; i <= steps; i++)
        this->document->draw(this->last_pixel + QPoint(qRound(way.x() * i / double(steps)), qRound(way.y() * i / double(steps))),
                             color, this->pen_size);
    this->last_pixel = pixel;
    this->update();
}

void TilesetImageView::mousePressEvent(QMouseEvent *event)
{
    if (this->document == nullptr || event->button() != Qt::LeftButton || this->action != NOTHING) return;
    const QPoint pos = event->position().toPoint();
    const QPoint cell = this->cell_at(pos);

    if (pos.x() < HEADER)
    {
        if (!(event->modifiers() & Qt::ShiftModifier)) this->anchor = cell;
        this->action = ROWS;
        this->update_rubber(cell);
        return;
    }
    if (!this->is_inside(pos)) return;

    if (this->tool == PICK)
    {
        QColor picked = this->document->color_at(this->pixel_at(pos));
        if (picked.alpha() > 0) emit color_picked(picked);
        return;
    }
    if (this->tool == FILL)
    {
        //Shift: the color stays inside the tile
        this->document->fill(this->pixel_at(pos), this->color, event->modifiers().testFlag(Qt::ShiftModifier));
        return;
    }
    if (this->tool == PENCIL || this->tool == ERASER)
    {
        this->action = STROKE;
        this->document->begin_stroke();
        this->last_pixel = this->pixel_at(pos);
        this->stroke_to(this->last_pixel);
        return;
    }

    const int position = cell.y() * COLUMNS + cell.x();
    this->press_cell = this->current_cell = cell;
    if (event->modifiers() & Qt::ControlModifier)
    {
        this->anchor = cell;
        this->selection_before = this->selection;
        if (this->selection.contains(position))
        {
            this->selection_before.remove(position);
            this->set_selection(this->selection_before);
            return;
        }
        this->action = RUBBER;
        this->update_rubber(cell);
    }
    else if (event->modifiers() & Qt::ShiftModifier)
    {
        this->selection_before.clear();
        this->action = RUBBER;
        this->update_rubber(cell);
    }
    else if (this->selection.contains(position))
        this->action = MOVE;
    else
    {
        this->anchor = cell;
        this->selection_before.clear();
        this->action = RUBBER;
        this->update_rubber(cell);
    }
}

void TilesetImageView::mouseMoveEvent(QMouseEvent *event)
{
    if (this->document == nullptr) return;
    const QPoint pos = event->position().toPoint();
    const bool inside = this->is_inside(pos);
    const QPoint pixel = this->pixel_at(pos);
    const QPoint cell = this->cell_at(pos);
    this->hover_pixel = inside ? pixel : QPoint(-1, -1);
    if (this->tool == PENCIL || this->tool == ERASER) this->update();
    if (this->tool == SELECT)
        this->setCursor(this->action == MOVE || (this->action == NOTHING && inside && event->modifiers() == Qt::NoModifier
                        && this->selection.contains(cell.y() * COLUMNS + cell.x())) ? Qt::SizeAllCursor : Qt::ArrowCursor);
    emit hovered(inside ? cell.y() * COLUMNS + cell.x() : -1, pixel);

    if (this->action == NOTHING) return;
    if (this->action == STROKE)
    {
        this->stroke_to(pixel);
        return;
    }
    emit scroll_to(pos);
    if (cell == this->current_cell && this->action != ROWS) return;
    this->current_cell = cell;
    if (this->action == MOVE) this->update();
    else this->update_rubber(cell);
}

void TilesetImageView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || this->action == NOTHING) return;
    auto finished = this->action;
    this->action = NOTHING;
    if (finished == STROKE)
        this->document->end_stroke();
    else if (finished == MOVE)
    {
        const QPoint offset = this->current_cell - this->press_cell;
        if (offset.isNull()) //only a click: select this tile
        {
            this->anchor = this->press_cell;
            this->set_selection({this->press_cell.y() * COLUMNS + this->press_cell.x()});
        }
        else if (this->document->can_move(this->selection, offset.x(), offset.y()))
            this->set_selection(this->document->move_tiles(this->selection, offset.x(), offset.y()));
        this->update();
    }
}

void TilesetImageView::leaveEvent(QEvent *event)
{
    this->hover_pixel = QPoint(-1, -1);
    this->update();
    emit hovered(-1, QPoint());
    QWidget::leaveEvent(event);
}
