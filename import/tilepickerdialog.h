#ifndef TILEPICKERDIALOG_H
#define TILEPICKERDIALOG_H

#include <QDialog>
#include <QImage>

class RPGDB;

namespace Ui {
class TilePickerDialog;
}

/*
 * TilePickerDialog – lets the user choose one tile of a tileset
 * (used to correct the automatic tile matching of the map import).
 * selected_id(): 0 = empty, 48*n = autotile n, 384+ = tileset tile, -1 = nothing chosen
 */
class TilePickerDialog : public QDialog
{
    Q_OBJECT

public:
    TilePickerDialog(RPGDB *db, int tileset_id, QImage source_tile, QString info, int current_id, QWidget *parent = nullptr);
    ~TilePickerDialog();

    int selected_id() { return this->id; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void on_button_empty_clicked();
    void on_button_ok_clicked();
    void on_button_cancel_clicked();

private:
    Ui::TilePickerDialog *ui;
    int id = -1;
};

#endif // TILEPICKERDIALOG_H
