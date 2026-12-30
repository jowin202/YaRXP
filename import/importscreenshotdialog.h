#ifndef IMPORTSCREENSHOTDIALOG_H
#define IMPORTSCREENSHOTDIALOG_H

#include <QWidget>
#include <QImage>
#include <QVector>
#include <QSet>
#include <QPointer>

#include "RXIO2/tilesetmapping.h"

class RPGDB;
class ScreenshotMatcher;

namespace Ui {
class ImportScreenshotDialog;
}

/*
 * ImportScreenshotDialog – creates a map from a screenshot.
 *
 * The grid (tile size, offset) is detected automatically when a screenshot is loaded and
 * can be adjusted by hand. "Convert" finds the best tiles of the selected tileset
 * (ScreenshotMatcher): opaque tiles on layer 1, tiles with transparency on layer 2 with a
 * ground tile below. Single tiles can be corrected by clicking them.
 */
class ImportScreenshotDialog : public QWidget
{
    Q_OBJECT

public:
    explicit ImportScreenshotDialog(RPGDB *db, QWidget *parent = nullptr);
    ~ImportScreenshotDialog();

signals:
    void finished();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void on_button_browse_img_clicked();
    void on_button_detect_clicked();
    void on_button_convert_clicked();
    void on_button_import_clicked();
    void on_button_close_clicked();

private:
    int tileset_id();
    void load_tileset();
    void grid_changed();
    void clear_result(QString text);
    void start(int mode);
    void set_busy(bool busy);

    QImage tile_image(int id);
    QImage screenshot_cell(int x, int y);
    void update_screenshot_view();
    void update_map_view();
    void choose_tile(int x, int y);
    //the image of a tileset was edited (TilesetImageDialog) while the dialog is open: the result
    //gets the new tile ids
    void tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping);

    Ui::ImportScreenshotDialog *ui;
    RPGDB *db;
    QImage screenshot;
    QImage tileset_img;
    QImage autotiles_img;
    QPointer<ScreenshotMatcher> matcher;
    bool matcher_outdated = false; //the tileset image was edited while it is running
    bool grid_by_hand = false; //tile size or offset changed by hand: kept when the tileset changes

    //result
    int map_w = 0, map_h = 0;
    QVector<int> ground, overlay;
    QVector<float> distance;
    QSet<int> manual; //cells corrected by hand
};

#endif // IMPORTSCREENSHOTDIALOG_H
