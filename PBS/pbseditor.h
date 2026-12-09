#ifndef PBSEDITOR_H
#define PBSEDITOR_H

#include <QWidget>
#include <QHash>

#include "PBS/editor/pbsschema.h"

class QTreeWidgetItem;
class RPGDB;
class PBSProject;
class PBSFileEditor;
class SettingsEditor;

namespace Ui {
class PBSEditor;
}

/*
 * PBSEditor – editor for everything a Pokémon Essentials project defines in its PBS
 * files (Pokémon, moves, items, trainers, metadata, ...) and in "module Settings".
 * Sidebar with all files and tools, the editor of the selected entry on the right.
 */
class PBSEditor : public QWidget
{
    Q_OBJECT

public:
    explicit PBSEditor(RPGDB *db, QWidget *parent = nullptr);
    ~PBSEditor();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void item_changed(QTreeWidgetItem *current);
    void save_current();
    void save_all();
    void reload_current();
    void on_button_mapencounter_clicked();
    void on_button_mapConnection_clicked();
    void on_button_trainer_editor_clicked();
    void on_button_godot_export_clicked();

private:
    void build_tree();
    QTreeWidgetItem *add_file(QTreeWidgetItem *group, const PBSFileSchema &schema);
    QWidget *page(QTreeWidgetItem *item);
    void update_modified(QWidget *page, bool modified);
    bool is_modified(QWidget *page) const;
    bool check_saved();
    void open_tool(QWidget *tool);

    Ui::PBSEditor *ui;
    RPGDB *db;
    PBSProject *project;
    QHash<QTreeWidgetItem*, QWidget*> pages;
    QHash<QWidget*, QTreeWidgetItem*> page_items;
    QHash<QTreeWidgetItem*, PBSFileSchema> schemas;
};

#endif // PBSEDITOR_H
