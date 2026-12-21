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
#include "PBS/web/webexportdialog.h"
#include "RXIO2/rpgdb.h"

#include <QCloseEvent>
#include <QDir>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QTreeWidget>

enum ItemKind { KIND_GROUP, KIND_FILE, KIND_SETTINGS, KIND_TOOL };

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
    connect(ui->tree, &QTreeWidget::itemClicked, this, &PBSEditor::item_clicked);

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
    const QList<QPair<QString,QString>> tools = {
        {"Map Connections", "Connects maps at their edges on a world view (PBS/map_connections.txt). Opens a window."},
        {"Encounters", "Wild encounters per map with a graphical editor (PBS/encounters.txt). Opens a window."},
        {"Trainer Editor (.dat)", "The older trainer editor working on the compiled Data files. Opens a window."},
        {"Godot Export", "Exports maps, tilesets, PBS data and a playable base project for Godot 4. Opens a window."},
        {"Web Export", "Plays the game in the browser with Essentials Web: export as a folder or ZIP, local test server with live reload. Opens a window."}};
    for (const auto &tool : tools)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(group("Tools"), {tool.first});
        item->setData(0, Qt::UserRole, KIND_TOOL);
        item->setToolTip(0, tool.second);
    }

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
        if ((*it)->text(0) == last && ((*it)->data(0, Qt::UserRole).toInt() == KIND_FILE || (*it)->data(0, Qt::UserRole).toInt() == KIND_SETTINGS)) select = *it;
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
    if (w == nullptr) return nullptr;
    ui->stack->addWidget(w);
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

void PBSEditor::open_tool(QString name)
{
    if (!this->check_saved()) return;
    QWidget *tool = nullptr;
    if (name == "Map Connections") tool = new MapConnectionDialog(this->db);
    else if (name == "Encounters") tool = new MapEncounterDialog(this->db);
    else if (name == "Trainer Editor (.dat)") tool = new TrainerEditor(this->db);
    else if (name == "Godot Export") tool = new GodotExportDialog(this->db);
    else if (name == "Web Export") tool = new WebExportDialog(this->db);
    if (tool == nullptr) return;
    tool->setAttribute(Qt::WA_DeleteOnClose);
    tool->show();
}

void PBSEditor::item_clicked(QTreeWidgetItem *item)
{
    if (item == nullptr || item->data(0, Qt::UserRole).toInt() != KIND_TOOL) return;
    this->open_tool(item->text(0));
    //keep the editor page selected
    ui->tree->blockSignals(true);
    ui->tree->setCurrentItem(this->last_page_item);
    ui->tree->blockSignals(false);
}

void PBSEditor::item_changed(QTreeWidgetItem *current)
{
    if (current == nullptr) return;
    int kind = current->data(0, Qt::UserRole).toInt();
    if (kind != KIND_FILE && kind != KIND_SETTINGS) return;
    QWidget *w = this->page(current);
    if (w == nullptr) return;
    this->last_page_item = current;
    ui->stack->setCurrentWidget(w);
    QSettings().setValue("pbs_editor_last", current->text(0));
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
