#ifndef TILESETIMAGEDOCUMENT_H
#define TILESETIMAGEDOCUMENT_H

#include <QImage>
#include <QObject>
#include <QSet>
#include <QVector>

#include "RXIO2/tilesetmapping.h"

/*
 * TilesetImageDocument – a tileset image while it is edited.
 *
 * The image is kept as a list of tiles (32 x 32, 8 per row). Every tile knows the position
 * it had in the original image (or -1: new or deleted), so that moving, deleting and
 * inserting tiles gives the mapping for the maps, events and flags at the end.
 * Undo steps are copies of the list: the images of unchanged tiles are shared.
 */
class TilesetImageDocument : public QObject
{
    Q_OBJECT
public:
    static const int SIZE = 32;      //pixels of a tile
    static const int COLUMNS = 8;
    static const int MAX_ROWS = 4000; //tile ids are stored with 16 bits (signed)

    struct Slot
    {
        QImage image; //ARGB32
        int source;   //position in the original image, -1: new
    };

    explicit TilesetImageDocument(QObject *parent = nullptr);

    //returns an error message, "" on success
    QString load(const QString &path);
    QImage image() const; //the whole image, in the format of the original if possible

    int count() const { return tiles.count(); }
    int rows() const { return tiles.count() / COLUMNS; }
    int original_count() const { return original.count(); }
    const Slot &tile(int position) const { return tiles.at(position); }
    static bool is_blank(const QImage &tile); //completely transparent
    bool is_changed(int position) const; //another graphic than the original tile
    bool is_modified() const;
    TilesetMapping mapping() const;

    //all operations return the new selection. A deleted tile becomes empty on the maps
    QSet<int> clear_tiles(const QSet<int> &positions);     //leaves blank tiles
    QSet<int> remove_tiles(const QSet<int> &positions);    //the following tiles move up
    QSet<int> remove_rows(const QSet<int> &rows);
    QSet<int> insert_rows(int before_row, int number);
    bool can_move(const QSet<int> &positions, int dx, int dy) const;
    QSet<int> move_tiles(const QSet<int> &positions, int dx, int dy); //swaps with the tiles that are there
    //replaces the graphics from this position on (transparent tiles of the image are skipped)
    QSet<int> paste(const QImage &image, int position);
    QSet<int> append(const QImage &image); //new rows at the end

    //the tiles with their bounding rectangle, everything else transparent
    QImage copy(const QSet<int> &positions) const;

    //drawing single pixels: one undo step from begin to end. Every other operation (also undo
    //and redo) ends a stroke that is still open, draw() does nothing without one
    void begin_stroke();
    void draw(const QPoint &pixel, const QColor &color, int size);
    void end_stroke();
    //fills the area that has the color of this pixel and is connected to it (not diagonally),
    //also across tiles (only_tile: not). One undo step
    void fill(const QPoint &pixel, const QColor &color, bool only_tile);
    QColor color_at(const QPoint &pixel) const;

    bool can_undo() const { return !undo_steps.isEmpty(); }
    bool can_redo() const { return !redo_steps.isEmpty(); }
    void undo();
    void redo();

signals:
    void changed();

private:
    static const int MAX_STEPS = 200;

    static QImage blank();
    static QVector<QImage> split(const QImage &image, int *columns);
    static bool same(const QVector<Slot> &a, const QVector<Slot> &b);
    void push();
    void finish(); //drops the undo step if nothing changed
    QSet<int> put(const QVector<QImage> &images, int columns, int position);

    QVector<Slot> original;
    QVector<Slot> tiles;
    QList<QVector<Slot>> undo_steps;
    QList<QVector<Slot>> redo_steps;
    bool stroke = false; //between begin_stroke and end_stroke
    QImage loaded; //for format, resolution and color space
};

#endif // TILESETIMAGEDOCUMENT_H
