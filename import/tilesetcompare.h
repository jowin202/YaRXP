#ifndef TILESETCOMPARE_H
#define TILESETCOMPARE_H

#include <QThread>
#include <QObject>
#include <QJsonObject>
#include <QJsonArray>
#include <QImage>
#include <QHash>
#include <QVector>

/*
 * TilesetCompare – converts the tile ids of a map from one tileset (2, source)
 * to another tileset (1, target) by comparing the tile graphics.
 *
 *  - identical tiles are found exactly (pixel by pixel)
 *  - other tiles get the most similar tile, empty tiles of the target are never used
 *  - autotiles are matched as a whole (all 48 shapes), the shape of each tile is kept
 *  - cells with several layers are also compared as a whole: the source often splits a graphic
 *    over two layers that the target has as one tile. If the layers drawn over each other fit
 *    a single tile well and the layers alone do not, the cell becomes that one tile (merge).
 *
 * has_result delivers for every tile id used on the map
 *   mapping: { "<source id>": target id }
 *   scores:  { "<source id>": difference per color channel (0 = identical, 255 = opposite) }
 * and for every merged layer combination (key: stack_key of the three layers)
 *   merges:       { "<l1>,<l2>,<l3>": target id for layer 1, layers 2 and 3 become empty }
 *   merge_scores: { "<l1>,<l2>,<l3>": difference as above }
 */
class TilesetCompare : public QThread
{
    Q_OBJECT
public:
    //autotiles: 8 tiles wide, autotile i (1..7) in rows 6*i .. 6*i+5 (see ImportDialog::get_autotiles_image)
    TilesetCompare(QImage tileset1, QImage tileset2, QImage autotiles1, QImage autotiles2, QJsonObject map);
    ~TilesetCompare();

    void run() override;

    //quality limits for the average difference per channel
    static const int GOOD = 12;  //hardly visible
    static const int ROUGH = 35; //similar, but visibly different; above: poor

    //the layers of a cell as key, ids below 48 (empty) are 0
    static QString stack_key(int l1, int l2, int l3);
    static bool parse_stack_key(const QString &key, int layers[3]);

signals:
    void has_result(QJsonObject mapping, QJsonObject scores, QJsonObject merges, QJsonObject merge_scores);
    void progress_start(int);
    void progress(int);

private:
    struct Tile
    {
        QByteArray exact;     //ARGB, fully transparent pixels zeroed
        QByteArray features;  //RGB composited on gray (32*32*3)
        bool blank = true;
    };
    static Tile make_tile(const QImage &img, int x, int y);
    static int difference(const Tile &a, const Tile &b, int limit); //sum of channel differences, stops above limit

    void match(const Tile &tile, int *target_id, int *score); //regular target tiles only
    void match_tile(int source_id, int *target_id, int *score);
    void match_stack(const int layers[3], int *target_id, int *score);
    void match_autotile(int group, int *target_group, int shape_scores[48]);

    QImage tileset1;
    QImage tileset2;
    QImage autotiles1;
    QImage autotiles2;
    QJsonObject map;

    //target tiles: id -> tile (regular tiles and autotile shapes)
    QHash<int, Tile> target_tiles;
    QHash<QByteArray, int> target_exact;
};

#endif // TILESETCOMPARE_H
