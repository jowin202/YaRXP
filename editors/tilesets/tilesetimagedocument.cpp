#include "tilesetimagedocument.h"

#include <QColor>
#include <QColorSpace>
#include <QHash>

TilesetImageDocument::TilesetImageDocument(QObject *parent) : QObject(parent)
{
}

QImage TilesetImageDocument::blank()
{
    static const QImage tile = []() {
        QImage image(SIZE, SIZE, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        return image;
    }();
    return tile;
}

//tiles of an image, incomplete ones at the right and bottom are filled up with transparency
QVector<QImage> TilesetImageDocument::split(const QImage &source, int *columns)
{
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    int w = qMin((image.width() + SIZE - 1) / SIZE, int(COLUMNS));
    int h = (image.height() + SIZE - 1) / SIZE;
    QVector<QImage> result;
    for (int i = 0; i < w * h; i++)
    {
        //copy() fills the part outside of the image with transparent pixels
        QImage tile = image.copy(i % w * SIZE, i / w * SIZE, SIZE, SIZE);
        tile.setDevicePixelRatio(1);
        result.append(is_blank(tile) ? blank() : tile);
    }
    *columns = w;
    return result;
}

bool TilesetImageDocument::is_blank(const QImage &tile)
{
    if (tile.cacheKey() == blank().cacheKey()) return true;
    for (int y = 0; y < tile.height(); y++)
    {
        const QRgb *line = reinterpret_cast<const QRgb*>(tile.constScanLine(y));
        for (int x = 0; x < tile.width(); x++)
            if (qAlpha(line[x]) != 0) return false;
    }
    return true;
}

QString TilesetImageDocument::load(const QString &path)
{
    if (!path.endsWith(".png", Qt::CaseInsensitive))
        return tr("Only PNG images can be edited.");
    QImage image(path);
    if (image.isNull())
        return tr("The image could not be read.");
    if (image.width() > SIZE * COLUMNS)
        return tr("The image is %1 pixels wide. Tilesets have to be %2 pixels wide.").arg(image.width()).arg(SIZE * COLUMNS);

    this->loaded = image;
    QImage full = image.convertToFormat(QImage::Format_ARGB32).copy(0, 0, SIZE * COLUMNS, image.height());
    int columns;
    const QVector<QImage> images = split(full, &columns);
    this->tiles.clear();
    for (int i = 0; i < images.count(); i++)
        this->tiles.append({images.at(i), i});
    this->original = this->tiles;
    this->undo_steps.clear();
    this->redo_steps.clear();
    this->stroke = false;
    emit changed();
    return QString();
}

QImage TilesetImageDocument::image() const
{
    QImage result(SIZE * COLUMNS, SIZE * this->rows(), QImage::Format_ARGB32);
    result.fill(Qt::transparent);
    for (int i = 0; i < this->tiles.count(); i++)
        for (int y = 0; y < SIZE; y++) //no QPainter: it would premultiply and round half transparent colors
            memcpy(reinterpret_cast<QRgb*>(result.scanLine(i / COLUMNS * SIZE + y)) + i % COLUMNS * SIZE,
                   this->tiles.at(i).image.constScanLine(y), SIZE * sizeof(QRgb));

    //a palette image stays one as long as its colors fit
    if (this->loaded.format() == QImage::Format_Indexed8)
    {
        QHash<QRgb, int> index;
        QVector<QRgb> table;
        QImage indexed(result.size(), QImage::Format_Indexed8);
        bool fits = true;
        for (int y = 0; y < result.height() && fits; y++)
        {
            const QRgb *from = reinterpret_cast<const QRgb*>(result.constScanLine(y));
            uchar *to = indexed.scanLine(y);
            for (int x = 0; x < result.width(); x++)
            {
                QRgb color = qAlpha(from[x]) == 0 ? qRgba(0, 0, 0, 0) : from[x];
                auto it = index.constFind(color);
                if (it == index.constEnd())
                {
                    if (table.count() == 256) { fits = false; break; }
                    it = index.insert(color, table.count());
                    table.append(color);
                }
                to[x] = uchar(it.value());
            }
        }
        if (fits)
        {
            indexed.setColorTable(table);
            result = indexed;
        }
    }
    result.setDotsPerMeterX(this->loaded.dotsPerMeterX());
    result.setDotsPerMeterY(this->loaded.dotsPerMeterY());
    result.setColorSpace(this->loaded.colorSpace());
    return result;
}

bool TilesetImageDocument::is_changed(int position) const
{
    const Slot &slot = this->tiles.at(position);
    if (slot.source < 0) return !is_blank(slot.image);
    const QImage &old = this->original.at(slot.source).image;
    return old.cacheKey() != slot.image.cacheKey() && old != slot.image;
}

bool TilesetImageDocument::same(const QVector<Slot> &a, const QVector<Slot> &b)
{
    if (a.count() != b.count()) return false;
    for (int i = 0; i < a.count(); i++)
        if (a.at(i).source != b.at(i).source
                || (a.at(i).image.cacheKey() != b.at(i).image.cacheKey() && a.at(i).image != b.at(i).image))
            return false;
    return true;
}

bool TilesetImageDocument::is_modified() const
{
    return !same(this->tiles, this->original);
}

TilesetMapping TilesetImageDocument::mapping() const
{
    TilesetMapping mapping;
    mapping.new_count = this->tiles.count();
    mapping.new_position.fill(-1, this->original.count());
    mapping.redrawn.fill(false, this->original.count());
    for (int i = 0; i < this->tiles.count(); i++)
        if (this->tiles.at(i).source >= 0)
        {
            mapping.new_position[this->tiles.at(i).source] = i;
            mapping.redrawn[this->tiles.at(i).source] = this->is_changed(i);
        }
    return mapping;
}

void TilesetImageDocument::push()
{
    this->end_stroke(); //a shortcut while the mouse was drawing: the stroke is a step of its own
    this->undo_steps.append(this->tiles);
    if (this->undo_steps.count() > MAX_STEPS) this->undo_steps.removeFirst();
}

void TilesetImageDocument::finish()
{
    if (same(this->undo_steps.last(), this->tiles))
        this->undo_steps.removeLast();
    else
        this->redo_steps.clear();
    emit changed();
}

void TilesetImageDocument::undo()
{
    this->end_stroke();
    if (this->undo_steps.isEmpty()) return;
    this->redo_steps.append(this->tiles);
    this->tiles = this->undo_steps.takeLast();
    emit changed();
}

void TilesetImageDocument::redo()
{
    this->end_stroke();
    if (this->redo_steps.isEmpty()) return;
    this->undo_steps.append(this->tiles);
    this->tiles = this->redo_steps.takeLast();
    emit changed();
}

QSet<int> TilesetImageDocument::clear_tiles(const QSet<int> &positions)
{
    this->push();
    for (int i : positions)
        this->tiles[i] = {blank(), -1};
    this->finish();
    return positions;
}

QSet<int> TilesetImageDocument::remove_tiles(const QSet<int> &positions)
{
    this->push();
    QVector<Slot> rest;
    for (int i = 0; i < this->tiles.count(); i++)
        if (!positions.contains(i)) rest.append(this->tiles.at(i));
    while (rest.isEmpty() || rest.count() % COLUMNS != 0)
        rest.append({blank(), -1});
    this->tiles = rest;
    this->finish();
    return QSet<int>();
}

QSet<int> TilesetImageDocument::remove_rows(const QSet<int> &rows)
{
    QSet<int> positions;
    for (int row : rows)
        for (int x = 0; x < COLUMNS; x++) positions.insert(row * COLUMNS + x);
    return this->remove_tiles(positions);
}

QSet<int> TilesetImageDocument::insert_rows(int before_row, int number)
{
    number = qMin(number, MAX_ROWS - this->rows());
    if (number <= 0) return QSet<int>();
    this->push();
    this->tiles.insert(before_row * COLUMNS, number * COLUMNS, Slot{blank(), -1});
    this->finish();
    QSet<int> selection;
    for (int i = 0; i < number * COLUMNS; i++) selection.insert(before_row * COLUMNS + i);
    return selection;
}

bool TilesetImageDocument::can_move(const QSet<int> &positions, int dx, int dy) const
{
    for (int i : positions)
    {
        int x = i % COLUMNS + dx;
        int y = i / COLUMNS + dy;
        if (x < 0 || x >= COLUMNS || y < 0 || y >= this->rows()) return false;
    }
    return !positions.isEmpty();
}

QSet<int> TilesetImageDocument::move_tiles(const QSet<int> &positions, int dx, int dy)
{
    if (!this->can_move(positions, dx, dy) || (dx == 0 && dy == 0)) return positions;
    this->push();
    const QVector<Slot> old = this->tiles;
    const int delta = dx + dy * COLUMNS;
    QSet<int> targets;
    for (int i : positions) targets.insert(i + delta);

    //the tiles at the target go to the places that become free: nothing gets lost
    QList<int> displaced = (targets - positions).values();
    QList<int> vacated = (positions - targets).values();
    std::sort(displaced.begin(), displaced.end());
    std::sort(vacated.begin(), vacated.end());
    for (int i = 0; i < vacated.count(); i++)
        this->tiles[vacated.at(i)] = old.at(displaced.at(i));
    for (int i : positions)
        this->tiles[i + delta] = old.at(i);
    this->finish();
    return targets;
}

QSet<int> TilesetImageDocument::put(const QVector<QImage> &images, int columns, int position)
{
    QSet<int> selection;
    int left = qMin(position % COLUMNS, COLUMNS - columns);
    int top = position / COLUMNS;
    int height = qMin(int(images.count()) / columns, MAX_ROWS - top);
    this->push();
    while (this->rows() < top + height)
        this->tiles.insert(this->tiles.count(), COLUMNS, Slot{blank(), -1});
    for (int i = 0; i < height * columns; i++)
    {
        int target = (top + i / columns) * COLUMNS + left + i % columns;
        selection.insert(target);
        if (!is_blank(images.at(i))) this->tiles[target].image = images.at(i);
    }
    this->finish();
    return selection;
}

QSet<int> TilesetImageDocument::paste(const QImage &image, int position)
{
    if (image.isNull()) return QSet<int>();
    int columns;
    const QVector<QImage> images = split(image, &columns);
    return this->put(images, columns, position);
}

QSet<int> TilesetImageDocument::append(const QImage &image)
{
    if (this->rows() >= MAX_ROWS) return QSet<int>();
    return this->paste(image, this->tiles.count());
}

QImage TilesetImageDocument::copy(const QSet<int> &positions) const
{
    if (positions.isEmpty()) return QImage();
    int left = COLUMNS, right = 0, top = this->rows(), bottom = 0;
    for (int i : positions)
    {
        left = qMin(left, i % COLUMNS);
        right = qMax(right, i % COLUMNS);
        top = qMin(top, i / COLUMNS);
        bottom = qMax(bottom, i / COLUMNS);
    }
    QImage result((right - left + 1) * SIZE, (bottom - top + 1) * SIZE, QImage::Format_ARGB32);
    result.fill(Qt::transparent);
    for (int i : positions)
        for (int y = 0; y < SIZE; y++)
            memcpy(reinterpret_cast<QRgb*>(result.scanLine((i / COLUMNS - top) * SIZE + y)) + (i % COLUMNS - left) * SIZE,
                   this->tiles.at(i).image.constScanLine(y), SIZE * sizeof(QRgb));
    return result;
}

void TilesetImageDocument::begin_stroke()
{
    this->push();
    this->stroke = true;
}

void TilesetImageDocument::draw(const QPoint &pixel, const QColor &color, int size)
{
    if (!this->stroke) return; //there would be no undo step for it
    const QRgb value = color.alpha() == 0 ? qRgba(0, 0, 0, 0) : color.rgba();
    for (int dy = 0; dy < size; dy++)
        for (int dx = 0; dx < size; dx++)
        {
            int x = pixel.x() - size / 2 + dx;
            int y = pixel.y() - size / 2 + dy;
            if (x < 0 || y < 0 || x >= COLUMNS * SIZE || y >= this->rows() * SIZE) continue;
            QImage &tile = this->tiles[y / SIZE * COLUMNS + x / SIZE].image;
            if (tile.pixel(x % SIZE, y % SIZE) != value) tile.setPixel(x % SIZE, y % SIZE, value);
        }
}

void TilesetImageDocument::end_stroke()
{
    if (!this->stroke) return;
    this->stroke = false;
    this->finish();
}

void TilesetImageDocument::fill(const QPoint &pixel, const QColor &color, bool only_tile)
{
    QRect area(0, 0, COLUMNS * SIZE, this->rows() * SIZE);
    if (!area.contains(pixel)) return;
    if (only_tile) area = QRect(pixel.x() / SIZE * SIZE, pixel.y() / SIZE * SIZE, SIZE, SIZE);

    auto at = [this](int x, int y) {
        return reinterpret_cast<const QRgb*>(this->tiles.at(y / SIZE * COLUMNS + x / SIZE).image.constScanLine(y % SIZE))[x % SIZE];
    };
    //transparent pixels are one color, whatever is left in their color channels
    const QRgb value = color.alpha() == 0 ? qRgba(0, 0, 0, 0) : color.rgba();
    const QRgb old = at(pixel.x(), pixel.y());
    auto is_old = [old](QRgb c) { return qAlpha(old) == 0 ? qAlpha(c) == 0 : c == old; };
    if (is_old(value)) return; //the area has this color already, and filled pixels have to differ from it

    this->push();
    //line by line: a line is filled from a seed to both sides, then every run of the old color
    //above and below it gets a seed
    QVector<QPoint> seeds = { pixel };
    while (!seeds.isEmpty())
    {
        const QPoint seed = seeds.takeLast();
        const int y = seed.y();
        if (!is_old(at(seed.x(), y))) continue; //filled from another line meanwhile
        int left = seed.x(), right = seed.x();
        while (left > area.left() && is_old(at(left - 1, y))) left--;
        while (right < area.right() && is_old(at(right + 1, y))) right++;
        for (int x = left; x <= right; x++)
            reinterpret_cast<QRgb*>(this->tiles[y / SIZE * COLUMNS + x / SIZE].image.scanLine(y % SIZE))[x % SIZE] = value;
        for (int next : {y - 1, y + 1})
        {
            if (next < area.top() || next > area.bottom()) continue;
            for (int x = left; x <= right; x++)
                if (is_old(at(x, next)) && (x == left || !is_old(at(x - 1, next))))
                    seeds.append(QPoint(x, next));
        }
    }
    this->finish();
}

QColor TilesetImageDocument::color_at(const QPoint &pixel) const
{
    if (pixel.x() < 0 || pixel.y() < 0 || pixel.x() >= COLUMNS * SIZE || pixel.y() >= this->rows() * SIZE) return QColor();
    return QColor::fromRgba(this->tiles.at(pixel.y() / SIZE * COLUMNS + pixel.x() / SIZE).image.pixel(pixel.x() % SIZE, pixel.y() % SIZE));
}
