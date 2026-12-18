#ifndef SCREENSHOTMATCHER_H
#define SCREENSHOTMATCHER_H

#include <QThread>
#include <QImage>
#include <QVector>
#include <QPoint>

/*
 * ScreenshotMatcher – converts a screenshot of a map into tile ids of a tileset.
 *
 * The screenshot is divided into cells of tile_size x tile_size pixels (tile_size may be
 * non-integer, e.g. for downscaled screenshots), starting at (offset_x, offset_y).
 * Every cell is compared at low resolution with the tiles of the tileset:
 *  - opaque tiles (incl. all autotile shapes) are candidates for the ground (layer 1)
 *  - tiles with transparent pixels are only compared on their visible pixels and are put
 *    on layer 2, with a ground tile (the cell's own best ground, a neighbour's ground or
 *    one of the most common grounds, e.g. grass) underneath on layer 1.
 *
 * Mode DETECT estimates tile size and offset first (period of the image gradient, then
 * the grid which fits the tileset best, then the exact size from the drift of the grid
 * across the image), mode CONVERT uses the given grid.
 */
class ScreenshotMatcher : public QThread
{
    Q_OBJECT
public:
    enum Mode { DETECT, CONVERT };

    //tileset image (8 tiles wide) and autotiles image as built by ImportDialog::get_autotiles_image
    ScreenshotMatcher(Mode mode, QImage screenshot, QImage tileset, QImage autotiles,
                      double tile_size, double offset_x, double offset_y, QObject *parent = nullptr);

    //distance thresholds (mean difference per color channel, 0..255)
    static constexpr float GOOD = 16;
    static constexpr float ROUGH = 28;

    static int cells_x(int width, double tile_size, double offset)
    { return tile_size <= 0 ? 0 : qMax(0, int((width - offset) / tile_size + 1e-6)); }

    void run() override;

signals:
    void progress_start(int max);
    void progress(int value);
    void grid_detected(double tile_size, double offset_x, double offset_y);
    //ground/overlay: one tile id per cell (overlay 0 = none), distance per cell
    void has_result(int width, int height, QVector<int> ground, QVector<int> overlay, QVector<float> distance);

private:
    static const int R = 8;  //comparison resolution (R x R per tile)
    static const int R4 = 4; //coarse resolution for the grid search
    static const int N = R * R * 3;
    static const int N4 = R4 * R4 * 3;

    void build_candidates();
    void prepare_image();
    void sample_cell(double s, double ox, double oy, int cx, int cy, int res, float *out) const;
    QList<double> period_candidates() const;
    void choose_sample_points();
    //points with structure inside an area of the screenshot
    QList<QPoint> structured_points(QRect area, int count) const;
    //points: nullptr = sample_points
    float grid_score(double s, double ox, double oy, int res, const QList<QPoint> *points = nullptr) const;
    struct Grid { float score; double s, ox, oy; };
    Grid refine_size(Grid g); //exact tile size from the local offsets in strips
    void detect();
    void convert();

    Mode mode;
    QImage screenshot, tileset, autotiles;
    double tile_size, offset_x, offset_y;

    //screenshot as float rgb
    int img_w = 0, img_h = 0;
    QVector<float> pixels;
    QList<QPoint> sample_points; //for the grid detection

    //opaque candidates
    QVector<int> opaque_ids;
    QVector<float> opaque_f;   //N per tile
    QVector<float> opaque_f4;  //N4 per tile
    //overlay candidates
    QVector<int> overlay_ids;
    QVector<float> overlay_f;  //N per tile, color where visible
    QVector<float> overlay_a;  //N per tile, alpha 0..1 (repeated per channel)
    QVector<float> overlay_asum;
    QVector<float> overlay_f4; //N4 per tile
    QVector<float> overlay_a4; //N4 per tile
};

#endif // SCREENSHOTMATCHER_H
