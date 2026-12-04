#include "tilesetcompare.h"

#include <QSet>
#include <climits>

static const int TILE = 32;
static const int CHANNELS = TILE * TILE * 3;

TilesetCompare::TilesetCompare(QImage tileset1, QImage tileset2, QImage autotiles1, QImage autotiles2, QJsonObject map)
{
    //one fixed format, so the pixels can be read directly
    this->tileset1 = tileset1.convertToFormat(QImage::Format_ARGB32);
    this->tileset2 = tileset2.convertToFormat(QImage::Format_ARGB32);
    this->autotiles1 = autotiles1.convertToFormat(QImage::Format_ARGB32);
    this->autotiles2 = autotiles2.convertToFormat(QImage::Format_ARGB32);
    this->map = map;
}

TilesetCompare::~TilesetCompare()
{
}

TilesetCompare::Tile TilesetCompare::make_tile(const QImage &img, int x, int y)
{
    Tile tile;
    tile.exact.resize(TILE * TILE * 4);
    tile.features.resize(CHANNELS);
    QRgb *exact = reinterpret_cast<QRgb*>(tile.exact.data());
    uchar *features = reinterpret_cast<uchar*>(tile.features.data());

    for (int yi = 0; yi < TILE; yi++)
    {
        bool inside = (y + yi) >= 0 && (y + yi) < img.height();
        const QRgb *line = inside ? reinterpret_cast<const QRgb*>(img.constScanLine(y + yi)) : nullptr;
        for (int xi = 0; xi < TILE; xi++)
        {
            QRgb px = (line && x + xi < img.width()) ? line[x + xi] : 0;
            int a = qAlpha(px);
            if (a == 0) px = 0;
            else tile.blank = false;
            exact[yi * TILE + xi] = px;

            //transparent parts become gray, so "transparent" and "black" are different
            int i = 3 * (yi * TILE + xi);
            features[i]     = (qRed(px)   * a + 128 * (255 - a)) / 255;
            features[i + 1] = (qGreen(px) * a + 128 * (255 - a)) / 255;
            features[i + 2] = (qBlue(px)  * a + 128 * (255 - a)) / 255;
        }
    }
    return tile;
}

int TilesetCompare::difference(const Tile &a, const Tile &b, int limit)
{
    const uchar *pa = reinterpret_cast<const uchar*>(a.features.constData());
    const uchar *pb = reinterpret_cast<const uchar*>(b.features.constData());
    int sum = 0;
    for (int row = 0; row < TILE; row++)
    {
        for (int i = row * TILE * 3; i < (row + 1) * TILE * 3; i++)
            sum += qAbs(int(pa[i]) - int(pb[i]));
        if (sum > limit) return sum; //cannot be the best anymore
    }
    return sum;
}

//quality of a match (average difference per channel, 0..255):
// - average over the pixels visible in at least one tile, so a small object on a transparent
//   tile is not hidden by the many identical transparent pixels
// - the worst 8x8 block counts too, so a missing object on an opaque tile (rock on water) shows up
static int score_of(const QByteArray &features_a, const QByteArray &features_b,
                    const QByteArray &exact_a, const QByteArray &exact_b)
{
    const uchar *fa = reinterpret_cast<const uchar*>(features_a.constData());
    const uchar *fb = reinterpret_cast<const uchar*>(features_b.constData());
    const QRgb *a = reinterpret_cast<const QRgb*>(exact_a.constData());
    const QRgb *b = reinterpret_cast<const QRgb*>(exact_b.constData());

    int sum = 0, visible = 0;
    int blocks[4][4] = {};
    for (int y = 0; y < TILE; y++)
    {
        for (int x = 0; x < TILE; x++)
        {
            int i = y * TILE + x;
            int d = qAbs(fa[3*i] - fb[3*i]) + qAbs(fa[3*i+1] - fb[3*i+1]) + qAbs(fa[3*i+2] - fb[3*i+2]);
            sum += d;
            blocks[y / 8][x / 8] += d;
            if (qAlpha(a[i]) > 0 || qAlpha(b[i]) > 0) visible++;
        }
    }
    visible = qMax(visible, TILE * TILE / 8); //a few pixels alone are not decisive
    int average = (sum + 3 * visible / 2) / (3 * visible);

    int worst_block = 0;
    for (int by = 0; by < 4; by++)
        for (int bx = 0; bx < 4; bx++)
            worst_block = qMax(worst_block, blocks[by][bx] / (3 * 64));

    return qMin(255, qMax(average, worst_block / 2));
}

void TilesetCompare::match_tile(int source_id, int *target_id, int *score)
{
    int index = source_id - 0x180;
    Tile tile = make_tile(this->tileset2, TILE * (index % 8), TILE * (index / 8));

    if (tile.blank) { *target_id = 0; *score = 0; return; }
    if (this->target_exact.contains(tile.exact))
    {
        *target_id = this->target_exact.value(tile.exact);
        *score = 0;
        return;
    }

    int best = INT_MAX;
    *target_id = 0;
    for (auto it = this->target_tiles.constBegin(); it != this->target_tiles.constEnd(); ++it)
    {
        if (it.value().blank || it.key() < 0x180) continue; //never empty tiles, autotiles are matched as a whole
        int diff = difference(tile, it.value(), best);
        if (diff < best || (diff == best && it.key() < *target_id))
        {
            best = diff;
            *target_id = it.key();
        }
    }
    if (best == INT_MAX) { *score = 255; return; }
    const Tile &target = this->target_tiles.value(*target_id);
    *score = score_of(tile.features, target.features, tile.exact, target.exact);
}

void TilesetCompare::match_autotile(int group, int *target_group, int shape_scores[48])
{
    QVector<Tile> shapes;
    bool blank = true;
    for (int shape = 0; shape < 48; shape++)
    {
        int id = 48 * group + shape;
        shapes.append(make_tile(this->autotiles2, TILE * (id % 8), TILE * (id / 8)));
        blank = blank && shapes.last().blank;
    }
    if (blank)
    {
        *target_group = 0;
        for (int shape = 0; shape < 48; shape++) shape_scores[shape] = 0;
        return;
    }

    long long best = LLONG_MAX;
    *target_group = 0;
    for (int g = 1; g <= 7; g++)
    {
        if (this->target_tiles.value(48 * g).blank && this->target_tiles.value(48 * g + 47).blank)
            continue; //no autotile in this slot

        long long sum = 0;
        for (int shape = 0; shape < 48 && sum < best; shape++)
            sum += difference(shapes.at(shape), this->target_tiles.value(48 * g + shape), INT_MAX);
        if (sum < best)
        {
            best = sum;
            *target_group = g;
        }
    }
    //each shape gets its own score, only the shapes used on the map are shown
    for (int shape = 0; shape < 48; shape++)
    {
        if (best == LLONG_MAX) { shape_scores[shape] = 255; continue; }
        const Tile &target = this->target_tiles.value(48 * *target_group + shape);
        shape_scores[shape] = score_of(shapes.at(shape).features, target.features, shapes.at(shape).exact, target.exact);
    }
}

void TilesetCompare::run()
{
    QJsonObject map_data = map.value("@data").toObject();
    QJsonArray values = map_data.value("values").toArray();

    //target: all tiles of the tileset and all autotile shapes
    for (int y = 0; y < this->tileset1.height() / TILE; y++)
        for (int x = 0; x < 8; x++)
            this->target_tiles.insert(0x180 + 8 * y + x, make_tile(this->tileset1, TILE * x, TILE * y));
    for (int id = 48; id < 0x180; id++)
        this->target_tiles.insert(id, make_tile(this->autotiles1, TILE * (id % 8), TILE * (id / 8)));
    for (auto it = this->target_tiles.constBegin(); it != this->target_tiles.constEnd(); ++it)
        if (!it.value().blank && it.key() >= 0x180 && !this->target_exact.contains(it.value().exact))
            this->target_exact.insert(it.value().exact, it.key()); //lowest id first is not guaranteed, but any identical tile is fine

    QSet<int> used_tiles, used_autotiles;
    for (const QJsonValue &v : values)
    {
        int id = v.toInt();
        if (id >= 0x180) used_tiles.insert(id);
        else if (id >= 48) used_autotiles.insert(id / 48);
    }
    //events can show a tile of the tileset as graphic
    QJsonObject events = map.value("@events").toObject();
    for (auto it = events.constBegin(); it != events.constEnd(); ++it)
        for (const QJsonValue &page : it.value().toObject().value("@pages").toArray())
        {
            int id = page.toObject().value("@graphic").toObject().value("@tile_id").toInt();
            if (id >= 0x180) used_tiles.insert(id);
        }
    emit progress_start(used_tiles.count() + used_autotiles.count());
    int done = 0;

    QJsonObject mapping;
    QJsonObject scores;

    for (int group : used_autotiles)
    {
        int target_group, shape_scores[48];
        this->match_autotile(group, &target_group, shape_scores);
        for (int shape = 0; shape < 48; shape++)
        {
            mapping.insert(QString::number(48 * group + shape), target_group == 0 ? 0 : 48 * target_group + shape);
            scores.insert(QString::number(48 * group + shape), shape_scores[shape]);
        }
        emit progress(++done);
    }

    for (int id : used_tiles)
    {
        int target_id, score;
        this->match_tile(id, &target_id, &score);
        mapping.insert(QString::number(id), target_id);
        scores.insert(QString::number(id), score);
        emit progress(++done);
    }

    emit progress(done);
    emit has_result(mapping, scores);
}
