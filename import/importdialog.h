#ifndef IMPORTDIALOG_H
#define IMPORTDIALOG_H

#include <QWidget>
#include <QPainter>
#include <QTreeWidgetItem>
#include <QFileDialog>
#include <QScrollBar>
#include <QLabel>
#include <QSettings>

#include <QMessageBox>
#include <QJsonObject>
#include <QHash>

#include "RXIO2/tilesetmapping.h"

class RPGDB;
namespace Ui {
class ImportDialog;
}

/*
 * ImportDialog – imports a map of another project.
 *
 * "Adjust Tileset" converts the tile ids to a tileset of this project (TilesetCompare).
 * The result can be corrected by clicking tiles on the right side, missing tiles can be
 * added to the tileset, and the events are checked for references into the other project.
 */
class ImportDialog : public QWidget
{
    Q_OBJECT

public:
    explicit ImportDialog(RPGDB *db, QWidget *parent = nullptr);
    ~ImportDialog();

    void list_maps();
    void display_maps();

    //marks: one entry per cell (MARK_*), empty = no marks
    void draw_map_to_label(RPGDB *currentdb, QLabel *target, QJsonObject tileset, QJsonObject map,
                           QVector<int> marks = QVector<int>());

    static QImage get_autotiles_image(RPGDB *currentdb, QJsonObject tileset);

    enum { MARK_NONE, MARK_ROUGH, MARK_PASSAGE, MARK_POOR };

signals:
    void finished();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void on_button_browse_clicked();
    void on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
    void on_button_import_clicked();
    void on_button_adjust_clicked();
    void on_button_import_w_tileset_clicked();
    void on_button_add_missing_clicked();
    void on_button_import_checked_clicked();

private:
    int target_tileset_id();
    void reset_adjustment(QString text);
    //stored adjustments: per source map and target tileset, kept while the dialog is open
    struct Adjustment
    {
        bool adjusted = false;
        QHash<int,int> mapping, scores, overrides;
        QHash<QString,int> merges, merge_scores, merge_overrides;
    };
    static QString adjustment_key(int map_id, int tileset_id) { return QString("%1:%2").arg(map_id).arg(tileset_id); }
    void store_adjustment();
    bool restore_adjustment(); //for the current map and tileset; false if there is none
    QHash<int,int> stored_tile_mapping(int map_id, int tileset_id) const; //mapping + overrides
    QHash<QString,int> stored_merges(int map_id, int tileset_id) const;   //merges + merge overrides, only merged cells
    void update_marks(); //adjusted maps (for the selected tileset) are shown bold
    //the image of a tileset of this project was edited (TilesetImageDialog) while the dialog is open:
    //the adjustments to it get the new tile ids
    void tileset_image_changed(const QList<int> &tilesets, const TilesetMapping &mapping);
    void rebuild_adjusted(); //applies mapping + overrides to the map, updates marks and statistics

    int effective_id(int source_id) const;
    int effective_score(int source_id) const;
    //merged cells (TilesetCompare): layer combination -> one target tile, -1 = not merged
    static int merge_target(bool adjusted, const QHash<QString,int> &merges, const QHash<QString,int> &merge_overrides,
                            const QHash<int,int> &overrides, const QString &key);
    int effective_merge(const QString &key) const;
    int effective_merge_score(const QString &key) const;
    QHash<QString,int> effective_merges() const; //all merged layer combinations of the current map
    QString cell_key(int x, int y) const;        //layer combination of a cell, empty with less than 2 layers
    //tile ids of all cells and event graphics; without_merged: not the layers of merged cells
    QList<int> used_source_ids(bool without_merged = false) const;

    QImage source_tile_image(int id);
    QImage source_cell_image(const QString &key); //the layers of a cell drawn over each other
    void choose_replacement(int x, int y);
    QString add_missing_tiles(bool as_copy, int *added_tiles, int *added_autotiles, QStringList *skipped);

    //a map of the other project to import
    struct ImportMap
    {
        int source_id;
        QJsonObject map;
    };
    enum TilesetMode {
        TILESET_KEEP,   //the maps already use a tileset of this project
        TILESET_COPY,   //copy the tilesets (and their graphics) of the other project
        TILESET_ADJUST  //convert each map to the selected tileset (Adjust Tileset without corrections)
    };
    //imports the maps together: new ids, transfers between them and the hierarchy are kept,
    //missing files are copied after asking. Returns the new ids (empty: cancelled or failed).
    QList<int> import_maps(QList<ImportMap> maps, TilesetMode mode);
    bool adjust_map(QJsonObject *map); //TILESET_ADJUST for one map, waits for the result
    QList<int> checked_map_ids() const;
    void update_checked_button();

    Ui::ImportDialog *ui;
    RPGDB *db;
    RPGDB *secondary_db = 0;

    QJsonObject map;          //original map of the other project
    QJsonObject adjusted_map; //map converted to the selected tileset

    //result of "Adjust Tileset" and manual corrections (source id -> target id / score)
    bool adjusted = false;
    QHash<int,int> mapping;
    QHash<int,int> scores;
    QHash<int,int> overrides;
    QHash<QString,int> merges;          //layer combination -> target tile (see TilesetCompare)
    QHash<QString,int> merge_scores;
    QHash<QString,int> merge_overrides; //chosen by hand, -1 = keep the layers
    QSet<int> passage_mismatch; //source ids whose passability differs after conversion
    QVector<int> marks;

    int id = 0;
    QHash<int,QTreeWidgetItem*> id_map;
    QHash<QString, Adjustment> adjustments;
    QHash<int,int> image_edits; //tileset id -> how often its image was edited, a running comparison has the old one
};

#endif // IMPORTDIALOG_H
