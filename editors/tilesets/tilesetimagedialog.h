#ifndef TILESETIMAGEDIALOG_H
#define TILESETIMAGEDIALOG_H

#include <QDateTime>
#include <QDialog>
#include <QSet>
#include <QVector>

#include "RXIO2/tilesetmapping.h"

namespace Ui {
class TilesetImageDialog;
}

class RPGDB;
class TilesetImageDocument;

/*
 * TilesetImageDialog – edits the image of a tileset: delete, move, insert and replace tiles,
 * draw pixels. Saving (after a confirmation, see TilesetSaveDialog) overwrites the image
 * and carries the changes over to the flags, maps and events of all tilesets with this image.
 */
class TilesetImageDialog : public QDialog
{
    Q_OBJECT
public:
    //load() has to be called before the dialog is shown
    TilesetImageDialog(RPGDB *db, QWidget *parent = nullptr);
    ~TilesetImageDialog();

    //returns an error message, "" on success
    QString load(const QString &tileset_name);
    void show_position(int position); //selects and scrolls to a tile

signals:
    void image_saved();

protected:
    void closeEvent(QCloseEvent *event) override;

public slots:
    void reject() override;

private slots:
    void on_button_undo_clicked();
    void on_button_redo_clicked();
    void on_button_color_clicked();
    void on_button_delete_clicked();
    void on_button_delete_close_gap_clicked();
    void on_button_copy_clicked();
    void on_button_paste_clicked();
    void on_button_replace_clicked();
    void on_button_append_clicked();
    void on_button_export_clicked();
    void on_button_insert_above_clicked();
    void on_button_insert_below_clicked();
    void on_button_delete_rows_clicked();
    void on_button_remove_empty_clicked();
    void on_button_select_all_clicked();
    void on_button_select_none_clicked();
    void on_button_select_unused_clicked();
    void on_button_save_clicked();

private:
    void set_tool(int tool);
    void use_draw_tool();
    void set_color(const QColor &color);
    void update_buttons();
    void update_selection_info();
    void show_hint(int position, const QPoint &pixel);
    void select(const QSet<int> &selection);
    QList<int> selected_rows() const;
    void insert_rows(bool above);
    QString choose_image(const QString &title);
    int paste_position() const;
    bool accept_width(const QImage &image, const QString &title);
    bool may_discard();

    Ui::TilesetImageDialog *ui;
    RPGDB *db;
    TilesetImageDocument *document;

    QString image_path;
    QDateTime image_time; //to notice changes by another program
    QList<int> tilesets;  //all that use the image
    QList<TilesetMapUse> uses;
    QVector<bool> unused; //original position -> not on any map or event
    QColor color = Qt::black;
    int draw_tool; //pencil or fill: the tool to go back to when a color was chosen
};

#endif // TILESETIMAGEDIALOG_H
