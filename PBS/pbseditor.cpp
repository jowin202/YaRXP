#include "pbseditor.h"
#include "ui_pbseditor.h"

#include "PBS/editor/pbsdocument.h"
#include "PBS/editor/pbsfileeditor.h"
#include "PBS/editor/pbswidgets.h"
#include "PBS/editor/settingseditor.h"
#include "PBS/mapconnection/mapconnectiondialog.h"
#include "PBS/mapencounter/mapencounterdialog.h"
#include "PBS/trainers/trainereditor.h"
#include "PBS/godot/godotexportdialog.h"
#include "RXIO2/rpgdb.h"

#include <QCloseEvent>
#include <QDir>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QTreeWidget>

enum ItemKind { KIND_GROUP, KIND_FILE, KIND_SETTINGS, KIND_TOOLS };

PBSEditor::PBSEditor(RPGDB *db, QWidget *parent) : QWidget(parent), ui(new Ui::PBSEditor), db(db)
{
    ui->setupUi(this);
    this->setWindowFlag(Qt::Window);
    this->setAttribute(Qt::WA_DeleteOnClose);
    this->project = new PBSProject(db, this);
    ui->splitter->setStretchFactor(1, 1);
    ui->splitter->setSizes({240, 960});

    connect(ui->button_save, &QPushButton::clicked, this, &PBSEditor::save_current);
    connect(ui->button_save_all, &QPushButton::clicked, this, &PBSEditor::save_all);
    connect(ui->button_reload, &QPushButton::clicked, this, &PBSEditor::reload_current);
    connect(ui->tree, &QTreeWidget::currentItemChanged, this, &PBSEditor::item_changed);

    this->build_tree();
    if (!QDir(this->project->pbs_dir()).exists())
        ui->label_status->setText("The project has no PBS folder. Is it a Pokémon Essentials project?");
}

PBSEditor::~PBSEditor()
{
    delete ui;
}

QTreeWidgetItem *PBSEditor::add_file(QTreeWidgetItem *group, const PBSFileSchema &schema)
{
    QTreeWidgetItem *item = new QTreeWidgetItem(group, {schema.title});
    item->setData(0, Qt::UserRole, KIND_FILE);
    item->setToolTip(0, "PBS/" + schema.base + ".txt\n" + schema.description);
    this->schemas.insert(item, schema);
    if (!PBSDocument(this->project->pbs_dir(), schema).exists())
        item->setForeground(0, QBrush(Qt::gray));
    return item;
}

void PBSEditor::build_tree()
{
    QHash<QString, QTreeWidgetItem*> groups;
    auto group = [&](QString name) {
        if (!groups.contains(name))
        {
            QTreeWidgetItem *g = new QTreeWidgetItem(ui->tree, {name});
            g->setData(0, Qt::UserRole, KIND_GROUP);
            QFont f = g->font(0);
            f.setBold(true);
            g->setFont(0, f);
            g->setFlags(Qt::ItemIsEnabled);
            g->setExpanded(true);
            groups.insert(name, g);
        }
        return groups.value(name);
    };

    QTreeWidgetItem *settings = new QTreeWidgetItem(group("Game"), {"Settings (Scripts)"});
    settings->setData(0, Qt::UserRole, KIND_SETTINGS);
    settings->setToolTip(0, "Constants of module Settings: game version, max level, shiny chance, bag pockets, ...");
    QTreeWidgetItem *tools = new QTreeWidgetItem(group("Game"), {"Tools"});
    tools->setData(0, Qt::UserRole, KIND_TOOLS);
    tools->setToolTip(0, "Encounters, map connections, Godot export, ...");

    for (const PBSFileSchema &schema : PBSSchema::files())
        this->add_file(group(schema.group), schema);

    //battle facility trainer/Pokémon lists: from battle_facility_lists.txt, plus files following the naming
    QStringList trainers, pokemon;
    const PBSFileSchema *lists = PBSSchema::find("battle_facility_lists");
    if (lists)
    {
        PBSDocument *doc = this->project->document(*lists);
        if (doc)
            for (const PBSSection &s : doc->sections)
            {
                QString t = s.value("Trainers").trimmed(), p = s.value("Pokemon").trimmed();
                if (t.endsWith(".txt") && !trainers.contains(t.chopped(4))) trainers.append(t.chopped(4));
                if (p.endsWith(".txt") && !pokemon.contains(p.chopped(4))) pokemon.append(p.chopped(4));
            }
    }
    for (const QString &f : QDir(this->project->pbs_dir()).entryList({"*.txt"}, QDir::Files, QDir::Name))
    {
        QString stem = f.chopped(4);
        if (PBSSchema::find(stem)) continue;
        if (stem.contains("_trainers") && !trainers.contains(stem)) trainers.append(stem);
        else if ((stem.contains("_pkmn") || stem.endsWith("_pokemon")) && !pokemon.contains(stem)) pokemon.append(stem);
    }
    QTreeWidgetItem *facilities = group("Battle Facilities");
    for (const QString &t : trainers)
    {
        PBSFileSchema s = PBSSchema::facility_trainers(t);
        s.title = "Trainers: " + t;
        this->add_file(facilities, s);
    }
    for (const QString &p : pokemon)
    {
        PBSFileSchema s = PBSSchema::facility_pokemon(p);
        s.title = "Pokémon: " + p;
        this->add_file(facilities, s);
    }

    QSettings settings_store;
    QString last = settings_store.value("pbs_editor_last").toString();
    QTreeWidgetItem *select = settings;
    for (QTreeWidgetItemIterator it(ui->tree); *it; ++it)
        if ((*it)->text(0) == last && (*it)->data(0, Qt::UserRole).toInt() != KIND_GROUP) select = *it;
    ui->tree->setCurrentItem(select);
}

QWidget *PBSEditor::page(QTreeWidgetItem *item)
{
    if (this->pages.contains(item)) return this->pages.value(item);
    QWidget *w = nullptr;
    int kind = item->data(0, Qt::UserRole).toInt();
    if (kind == KIND_FILE)
    {
        PBSFileEditor *e = new PBSFileEditor(this->project, this->schemas.value(item), ui->stack);
        connect(e, &PBSFileEditor::modified_changed, this, [this, e](bool m) { this->update_modified(e, m); });
        w = e;
    }
    else if (kind == KIND_SETTINGS)
    {
        SettingsEditor *e = new SettingsEditor(this->db, ui->stack);
        connect(e, &SettingsEditor::modified_changed, this, [this, e](bool m) { this->update_modified(e, m); });
        w = e;
    }
    else if (kind == KIND_TOOLS)
        w = ui->page_tools;
    if (w == nullptr) return nullptr;
    if (w != ui->page_tools) ui->stack->addWidget(w);
    this->pages.insert(item, w);
    this->page_items.insert(w, item);
    return w;
}

bool PBSEditor::check_saved()
{
    for (PBSDocument *d : this->project->loaded_documents())
        if (d->modified)
        {
            QMessageBox::information(this, "PBS Editor", "There are unsaved changes in the PBS editor. Save them first, the tools read the files themselves.");
            return false;
        }
    return true;
}

void PBSEditor::open_tool(QWidget *tool)
{
    tool->setAttribute(Qt::WA_DeleteOnClose);
    tool->show();
}

void PBSEditor::on_button_mapencounter_clicked()
{
    if (this->check_saved()) this->open_tool(new MapEncounterDialog(this->db));
}

void PBSEditor::on_button_mapConnection_clicked()
{
    if (this->check_saved()) this->open_tool(new MapConnectionDialog(this->db));
}

void PBSEditor::on_button_trainer_editor_clicked()
{
    if (this->check_saved()) this->open_tool(new TrainerEditor(this->db));
}

void PBSEditor::on_button_godot_export_clicked()
{
    if (this->check_saved()) this->open_tool(new GodotExportDialog(this->db));
}

void PBSEditor::item_changed(QTreeWidgetItem *current)
{
    if (current == nullptr) return;
    if (current->data(0, Qt::UserRole).toInt() == KIND_GROUP) return;
    QWidget *w = this->page(current);
    if (w == nullptr) return;
    ui->stack->setCurrentWidget(w);
    QSettings().setValue("pbs_editor_last", current->text(0));
    bool editable = current->data(0, Qt::UserRole).toInt() != KIND_TOOLS;
    ui->button_save->setEnabled(editable);
    ui->button_reload->setEnabled(editable);
}

bool PBSEditor::is_modified(QWidget *page) const
{
    if (PBSFileEditor *e = qobject_cast<PBSFileEditor*>(page)) return e->document() && e->document()->modified;
    if (SettingsEditor *e = qobject_cast<SettingsEditor*>(page)) return e->is_modified();
    return false;
}

void PBSEditor::update_modified(QWidget *page, bool modified)
{
    QTreeWidgetItem *item = this->page_items.value(page);
    if (item)
    {
        QFont f = item->font(0);
        f.setItalic(modified);
        item->setFont(0, f);
        QString text = item->text(0);
        if (text.endsWith(" *")) text.chop(2);
        item->setText(0, modified ? text + " *" : text);
        if (!modified && item->foreground(0).color() == Qt::gray) item->setForeground(0, QBrush());
    }
    int count = 0;
    for (QWidget *w : this->pages) count += this->is_modified(w) ? 1 : 0;
    ui->label_status->setText(count == 0 ? QString() : QString("%1 file(s) with unsaved changes").arg(count));
    this->setWindowTitle(count == 0 ? "PBS Editor" : "PBS Editor *");
}

void PBSEditor::save_current()
{
    QWidget *w = ui->stack->currentWidget();
    if (PBSFileEditor *e = qobject_cast<PBSFileEditor*>(w)) e->save();
    else if (SettingsEditor *e = qobject_cast<SettingsEditor*>(w)) e->save();
}

void PBSEditor::save_all()
{
    for (QWidget *w : this->pages)
    {
        if (!this->is_modified(w)) continue;
        bool ok = true;
        if (PBSFileEditor *e = qobject_cast<PBSFileEditor*>(w)) ok = e->save();
        else if (SettingsEditor *e = qobject_cast<SettingsEditor*>(w)) ok = e->save();
        if (!ok) return;
    }
}

void PBSEditor::reload_current()
{
    QWidget *w = ui->stack->currentWidget();
    if (this->is_modified(w) && QMessageBox::question(this, "Reload", "Discard the changes?") != QMessageBox::Yes)
        return;
    if (PBSFileEditor *e = qobject_cast<PBSFileEditor*>(w)) e->reload();
    else if (SettingsEditor *e = qobject_cast<SettingsEditor*>(w)) e->reload();
}

void PBSEditor::closeEvent(QCloseEvent *event)
{
    QStringList names;
    for (QWidget *w : this->pages)
        if (this->is_modified(w)) names.append(this->page_items.value(w)->text(0));
    if (!names.isEmpty())
    {
        QMessageBox::StandardButton b = QMessageBox::question(this, "PBS Editor",
            "Save the changes?\n\n" + names.join("\n"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (b == QMessageBox::Cancel) { event->ignore(); return; }
        if (b == QMessageBox::Save)
        {
            this->save_all();
            for (QWidget *w : this->pages)
                if (this->is_modified(w)) { event->ignore(); return; }
        }
    }
    event->accept();
}
