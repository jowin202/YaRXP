#ifndef TILESETIMAGEVIEW_H
#define TILESETIMAGEVIEW_H

#include <QColor>
#include <QSet>
#include <QVector>
#include <QWidget>

class TilesetImageDocument;

/*
 * TilesetImageView – shows a TilesetImageDocument for editing (inside a QScrollArea):
 * selecting and moving tiles, drawing pixels. The numbers at the left select whole rows.
 */
class TilesetImageView : public QWidget
{
    Q_OBJECT
public:
    enum Tool { SELECT, PENCIL, ERASER, PICK, FILL };

    explicit TilesetImageView(QWidget *parent = nullptr);

    void set_document(TilesetImageDocument *document);
    void set_tool(int tool);
    void set_zoom(int zoom); //1 = original size
    int get_zoom() const { return zoom; }
    void set_color(const QColor &color) { this->color = color; }
    void set_pen_size(int size) { this->pen_size = size; this->update(); }
    void set_grid(bool visible) { this->grid = visible; this->update(); }
    void set_ids(bool visible) { this->ids = visible; this->update(); } //the tile ids after saving
    //positions of the original image that no map or event uses, and whether they are marked
    void set_unused(const QVector<bool> &unused) { this->unused = unused; this->update(); }
    void set_mark_unused(bool mark) { this->mark_unused = mark; this->update(); }

    const QSet<int> &get_selection() const { return selection; }
    void set_selection(const QSet<int> &selection);
    void select_rows(int from, int to);
    QRect tile_rect(int position) const;

    QSize sizeHint() const override;

signals:
    void selection_changed();
    void hovered(int position, QPoint pixel); //-1: nothing
    void color_picked(QColor color);
    void scroll_to(QPoint pos); //while the mouse drags

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    static const int HEADER = 44; //row numbers

    int tile_size() const;
    QPoint pixel_at(const QPoint &pos) const; //pixel of the image (may be outside)
    QPoint cell_at(const QPoint &pos) const;  //tile column and row, limited to the image
    bool is_inside(const QPoint &pos) const;
    void update_rubber(const QPoint &cell);
    void stroke_to(const QPoint &pixel);
    void document_changed();

    TilesetImageDocument *document = nullptr;
    int tool = SELECT;
    int zoom = 2;
    QColor color = Qt::black;
    int pen_size = 1;
    bool grid = true;
    bool ids = false;
    bool mark_unused = false;
    QVector<bool> unused;

    QSet<int> selection;
    QSet<int> selection_before; //of a rubber band that adds to the selection
    enum { NOTHING, RUBBER, ROWS, MOVE, STROKE } action = NOTHING;
    QPoint press_cell;
    QPoint current_cell;
    QPoint anchor;       //start of the last selection, for Shift
    QPoint last_pixel;   //of a stroke
    QPoint hover_pixel = QPoint(-1, -1);
};

#endif // TILESETIMAGEVIEW_H
