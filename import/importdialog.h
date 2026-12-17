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
    void rebuild_adjusted(); //applies mapping + overrides to the map, updates marks and statistics

    int effective_id(int source_id) const;
    int effective_score(int source_id) const;
    QList<int> used_source_ids() const; //tile ids of all cells and event graphics

    QImage source_tile_image(int id);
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
    QSet<int> passage_mismatch; //source ids whose passability differs after conversion
    QVector<int> marks;

    int id = 0;
    QHash<int,QTreeWidgetItem*> id_map;
};

#endif // IMPORTDIALOG_H
