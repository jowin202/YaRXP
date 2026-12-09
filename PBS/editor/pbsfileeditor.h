#ifndef PBSFILEEDITOR_H
#define PBSFILEEDITOR_H

#include <QWidget>
#include <QList>

#include "pbsschema.h"

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QTableWidget;
class QVBoxLayout;
class QHBoxLayout;
class PBSDocument;
class PBSFieldWidget;
class PBSProject;

/*
 * PBSFileEditor – edits one PBS file with a form generated from its schema:
 * entry list on the left (filter, new, duplicate, delete), fields on the right.
 * Trainers additionally get their team, line based files a table.
 */
class PBSFileEditor : public QWidget
{
    Q_OBJECT
public:
    PBSFileEditor(PBSProject *project, PBSFileSchema schema, QWidget *parent = nullptr);

    PBSDocument *document() const { return this->doc; }
    bool save();
    void reload();
    //selects an entry by ID (e.g. from another editor)
    void select(QString id);

signals:
    void modified_changed(bool modified);

private slots:
    void filter_changed(QString text);
    void current_changed();
    void new_entry();
    void duplicate_entry();
    void delete_entry();

private:
    void build_list();
    QString item_text(int index) const;
    void update_item(int index);
    void build_form(int index);
    void clear_form();
    void field_changed(PBSFieldWidget *w);
    void id_changed(QString id);
    void mark_modified();
    void update_preview(int index);
    int current_index() const;
    bool ask_id(QString title, QString *id);

    //trainers
    void build_team(QVBoxLayout *layout);
    void show_pokemon(int index);
    void update_team_list();

    //LINES files
    void build_lines_table();
    void lines_changed();

    PBSProject *project;
    PBSFileSchema schema;
    PBSDocument *doc = nullptr;

    QLabel *label_files = nullptr;
    QLineEdit *edit_filter = nullptr;
    QListWidget *list = nullptr;
    QPushButton *button_new = nullptr, *button_duplicate = nullptr, *button_delete = nullptr;
    QScrollArea *scroll = nullptr;
    QWidget *form = nullptr;
    QList<PBSFieldWidget*> field_widgets;
    PBSFieldWidget *id_widget = nullptr;
    QWidget *preview = nullptr;
    QHBoxLayout *preview_layout = nullptr;
    QString form_id; //ID the form was built for (metadata: [0] and players differ)

    QListWidget *team_list = nullptr;
    QWidget *pokemon_form = nullptr;
    QVBoxLayout *pokemon_layout = nullptr;
    QList<PBSFieldWidget*> pokemon_widgets;

    QTableWidget *lines_table = nullptr;
    QPlainTextEdit *section_lines = nullptr;
    bool updating = false;
};

#endif // PBSFILEEDITOR_H
