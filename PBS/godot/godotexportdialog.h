#ifndef GODOTEXPORTDIALOG_H
#define GODOTEXPORTDIALOG_H

#include <QDialog>

class RPGDB;

namespace Ui {
class GodotExportDialog;
}

//PBS Editor -> Godot Export: options, progress and log of GodotExporter
class GodotExportDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GodotExportDialog(RPGDB *db, QWidget *parent = nullptr);
    ~GodotExportDialog();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void on_button_browse_clicked();
    void on_button_export_clicked();
    void on_button_open_clicked();
    void on_button_close_clicked();

private:
    QString settings_key(QString name);
    void update_buttons();

    Ui::GodotExportDialog *ui;
    RPGDB *db;
    bool running = false;
};

#endif // GODOTEXPORTDIALOG_H
