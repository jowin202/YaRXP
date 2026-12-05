#ifndef MAPENCOUNTERDIALOG_H
#define MAPENCOUNTERDIALOG_H

#include <QWidget>
#include <QHash>
#include <QTreeWidgetItem>
#include <QMessageBox>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QCloseEvent>
#include <QInputDialog>
#include <QStandardItemModel>

class RPGDB;

namespace Ui {
class MapEncounterDialog;
}

class MapEncounterDialog : public QWidget
{
    Q_OBJECT

public:
    explicit MapEncounterDialog(RPGDB *db, QWidget *parent = nullptr);
    ~MapEncounterDialog();

    void keyPressEvent(QKeyEvent *e) override {
        if(e->key() == Qt::Key_Escape)
            this->close();
    }
    void closeEvent(QCloseEvent *e) override;

    void list_maps();
    void load_species();
    void mark_maps();
    void refresh_versions(int select_version);
    void change_current(int version_index);
    void add_encounter_type(const QString &type);
    QString write_pbs_file();


private slots:
    void on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
    void combo_version_changed();

    void on_button_cancel_clicked();

    void on_button_ok_clicked();

    void on_button_add_version_clicked();

    void on_button_remove_version_clicked();

private:
    Ui::MapEncounterDialog *ui;
    RPGDB *db;
    QJsonDocument encounters_file;
    QHash<int,QTreeWidgetItem*> id_map;
    QStandardItemModel species_model;
    int current_id = -1;
    int pending_version = -1; //variant added by the user, created when it gets its first encounter type
    bool modified = false;
};

#endif // MAPENCOUNTERDIALOG_H
