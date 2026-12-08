#include "mapencounterdialog.h"
#include "ui_mapencounterdialog.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgmapinfocontroller.h"
#include "RXIO2/rpgmapcontroller.h"

#include "RXIO2/writer.h"
#include "RXIO2/parser.h"
#include "RXIO2/fileopener.h"
#include "RXIO2/rxexception.h"

#include <QSaveFile>
#include <QFileInfo>
#include <QDateTime>
#include <QSet>
#include <QMenu>
#include <QTimer>
#include <QTextStream>
#include <algorithm>

#include "../pbsfactory.h"
#include "encounterwidget.h"

static QString set_name(int version)
{
    return version == 0 ? QString("Standard") : QString("Variant %1").arg(version);
}

MapEncounterDialog::MapEncounterDialog(RPGDB *db, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::MapEncounterDialog)
{
    ui->setupUi(this);
    this->db = db;
    this->setAttribute(Qt::WA_DeleteOnClose);

    QString filepath_encounters = FileOpener(db->data_dir,"encounters.dat").get_existing_file();
    QString pbs_path = FileOpener(FileOpener(db->project_dir, "PBS").get_existing_directory(), "encounters.txt").get_existing_file();
    bool create_new = false;
    try
    {
        if (filepath_encounters.isEmpty())
            throw RXException("Data/encounters.dat does not exist.");
        Parser parser(&encounters_file, filepath_encounters, false, true);
        if (!encounters_file.isObject() || !encounters_file.object().value("dict_list").isArray())
            throw RXException("Data/encounters.dat does not contain encounters.");
    }
    catch (const RXException &e)
    {
        //missing or corrupted: offer to create it (from the PBS file if there is one)
        QString question = e.message() + "\n\nCreate a new Data/encounters.dat?";
        question += pbs_path.isEmpty() ? QString("\nIt will be empty.") : QString("\nIt will be filled from PBS/encounters.txt.");
        if (!filepath_encounters.isEmpty())
            question += "\nThe old file is kept as encounters.dat.bak.";
        if (QMessageBox::question(this, "Map Encounters", question) != QMessageBox::Yes)
        {
            QTimer::singleShot(0, this, &QWidget::close);
            return;
        }
        if (!filepath_encounters.isEmpty())
        {
            QFile::remove(filepath_encounters + ".bak");
            QFile::rename(filepath_encounters, filepath_encounters + ".bak");
        }
        filepath_encounters = db->data_dir + "encounters.dat";
        encounters_file.setObject(PBSFactory().create_empty_dict());
        create_new = true;
    }

    //Essentials compiles the .dat from PBS/encounters.txt if the text file is newer: then the text file counts
    if (!pbs_path.isEmpty() && (create_new || QFileInfo(pbs_path).lastModified() > QFileInfo(filepath_encounters).lastModified()))
    {
        QFile f(pbs_path);
        if (f.open(QIODevice::ReadOnly))
        {
            PBSFactory factory;
            QJsonArray dict_list;
            QJsonArray current;
            QString current_type;
            for (QString line : QString::fromUtf8(f.readAll()).split('\n'))
            {
                line = line.remove(QChar(0xFEFF)).section('#', 0, 0).trimmed();
                if (line.isEmpty()) continue;
                if (line.startsWith('['))
                {
                    //[map] or [map,version]
                    if (!current.isEmpty()) dict_list.append(current);
                    QStringList v = line.mid(1, line.indexOf(']') - 1).split(',');
                    current = factory.create_encounter(v.at(0).trimmed().toInt(), v.count() > 1 ? v.at(1).trimmed().toInt() : 0);
                    current_type.clear();
                    continue;
                }
                if (current.isEmpty()) continue;
                QStringList v = line.split(',');
                if (!v.at(0).trimmed().isEmpty() && v.at(0).trimmed().at(0).isLetter())
                {
                    //type with optional step chance (default of the type like Essentials)
                    current_type = v.at(0).trimmed();
                    int step_chance = v.count() > 1 ? v.at(1).trimmed().toInt() : qMax(0, EncounterWidget::type_info(current_type).step_chance);
                    current = factory.encounter_add_type(current, current_type, step_chance);
                }
                else if (!current_type.isEmpty() && v.count() >= 3)
                {
                    //probability, species, level (to level)
                    int from = v.at(2).trimmed().toInt();
                    int to = v.count() > 3 ? v.at(3).trimmed().toInt() : from;
                    current = factory.encounter_add_mon(current, current_type, v.at(1).trimmed(), v.at(0).trimmed().toInt(), from, to);
                }
            }
            if (!current.isEmpty()) dict_list.append(current);
            QJsonObject obj = encounters_file.object();
            obj.insert("dict_list", dict_list);
            encounters_file.setObject(obj);
            if (!create_new)
                this->setWindowTitle(this->windowTitle() + " (from PBS/encounters.txt, it is newer than the .dat)");
        }
    }
    if (create_new)
    {
        try
        {
            Writer writer(&encounters_file, filepath_encounters, false, true);
        }
        catch (const RXException &e)
        {
            QMessageBox::critical(this, "Map Encounters", "Could not create the file: " + e.message());
            QTimer::singleShot(0, this, &QWidget::close);
            return;
        }
    }

    this->load_species();
    this->list_maps();
    this->mark_maps();
    this->ui->treeWidget->hideColumn(1);
    this->ui->treeWidget->hideColumn(2);
    this->ui->splitter->setStretchFactor(1, 1);

    //"Add Encounter Type": menu of all types, the ones of the current set are disabled
    QMenu *menu = new QMenu(this);
    this->ui->button_add_encounter->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [=]() {
        menu->clear();
        QSet<QString> used;
        for (int i = 0; i < this->ui->encounter_layout->count(); i++)
            if (EncounterWidget *w = qobject_cast<EncounterWidget*>(this->ui->encounter_layout->itemAt(i)->widget()))
                used.insert(w->type());
        for (const EncounterWidget::TypeInfo &info : EncounterWidget::type_infos())
        {
            QAction *action = menu->addAction(info.name + "  –  " + info.description);
            action->setEnabled(!used.contains(info.name));
            QString name = info.name;
            connect(action, &QAction::triggered, this, [=]() { this->add_encounter_type(name); });
        }
    });

    connect(this->ui->combo_version, SIGNAL(currentIndexChanged(int)), this, SLOT(combo_version_changed()));
    this->ui->combo_version->setEnabled(false);
    this->ui->button_add_version->setEnabled(false);
    this->ui->button_remove_version->setEnabled(false);
    this->ui->button_add_encounter->setEnabled(false);
    this->ui->label_info->setText("Choose a map on the left.");
}

MapEncounterDialog::~MapEncounterDialog()
{
    delete ui;
}

void MapEncounterDialog::closeEvent(QCloseEvent *e)
{
    if (this->modified)
    {
        QMessageBox::StandardButton answer = QMessageBox::question(this, "Map Encounters", "Save the changed encounters?",
                                                                   QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel)
        {
            e->ignore();
            return;
        }
        if (answer == QMessageBox::Save)
        {
            this->on_button_ok_clicked();
            if (this->modified) //saving failed or was cancelled
            {
                e->ignore();
                return;
            }
        }
    }
    QWidget::closeEvent(e);
}

//all Pokemon of the project (PBS/pokemon*.txt) with their icons, shared by all slots
void MapEncounterDialog::load_species()
{
    QString pbs_path = FileOpener(db->project_dir, "PBS").get_existing_directory();
    QString icon_path = FileOpener(FileOpener(db->graphics_dir, "Pokemon").get_existing_directory(), "Icons").get_existing_directory();
    QStringList files;
    if (!pbs_path.isEmpty())
        for (const QString &f : QDir(pbs_path).entryList({"pokemon*.txt"}, QDir::Files, QDir::Name))
            if (!f.contains("forms") && !f.contains("metrics"))
                files.append(QDir(pbs_path).filePath(f));

    QList<QPair<QString,QString>> species; //ID, name
    for (const QString &path : files)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        QTextStream in(&f);
        while (!in.atEnd())
        {
            QString line = in.readLine().trimmed();
            if (line.startsWith('[') && line.contains(']'))
                species.append(qMakePair(line.mid(1, line.indexOf(']') - 1).trimmed(), QString()));
            else if (!species.isEmpty() && line.startsWith("Name") && line.contains('=') && line.section('=', 0, 0).trimmed() == "Name")
                species.last().second = line.section('=', 1).trimmed();
        }
    }

    for (const auto &s : species)
    {
        QStandardItem *item = new QStandardItem(s.second.isEmpty() ? s.first : s.second + " (" + s.first + ")");
        item->setData(s.first, Qt::UserRole);
        if (!icon_path.isEmpty())
        {
            QImage icon(QDir(icon_path).filePath(s.first + ".png"));
            if (!icon.isNull()) //first frame of the icon sheet
                item->setIcon(QPixmap::fromImage(icon.copy(0, 0, icon.height(), icon.height()).scaled(32, 32, Qt::KeepAspectRatio)));
        }
        this->species_model.appendRow(item);
    }
}

void MapEncounterDialog::list_maps()
{
    RPGMapInfoController mic = RPGMapInfoController(db);
    QJsonArray toplevel_maps = mic.get_toplevel_maps();
    QJsonArray non_toplevel_maps = mic.get_child_maps();

    for (int i = 0; i < toplevel_maps.count(); i++)
    {
        QStringList columns;
        columns << toplevel_maps.at(i).toObject().value("@name").toString();
        columns << QString::number(toplevel_maps.at(i).toObject().value("@order").toInt()).rightJustified(3,'0');
        columns << QString::number(toplevel_maps.at(i).toObject().value("id").toInt());
        QTreeWidgetItem *item = new QTreeWidgetItem(columns);
        this->ui->treeWidget->addTopLevelItem(item);
        this->id_map.insert(toplevel_maps.at(i).toObject().value("id").toInt(), item);
        this->ui->treeWidget->expandItem(item);
    }


    while(non_toplevel_maps.count() > 0)
    {
        int cnt1 = non_toplevel_maps.count();
        for (int i = 0; i < non_toplevel_maps.count(); i++)
        {
            if (this->id_map.contains(non_toplevel_maps.at(i).toObject().value("@parent_id").toInt()))
            {
                QStringList columns;
                columns << non_toplevel_maps.at(i).toObject().value("@name").toString();
                columns << QString::number(non_toplevel_maps.at(i).toObject().value("@order").toInt()).rightJustified(3,'0');
                columns << QString::number(non_toplevel_maps.at(i).toObject().value("id").toInt());
                QTreeWidgetItem *item = new QTreeWidgetItem(columns);
                this->id_map.value(non_toplevel_maps.at(i).toObject().value("@parent_id").toInt())->addChild(item);
                this->id_map.insert(non_toplevel_maps.at(i).toObject().value("id").toInt(), item);
                this->ui->treeWidget->expandItem(item);
                non_toplevel_maps.removeAt(i--); //do this at the end

            }
        }
        int cnt2 = non_toplevel_maps.count();
        if (cnt1 == cnt2)
            break; //break here if parent_id loop
    }
    this->ui->treeWidget->sortItems(1,Qt::SortOrder::AscendingOrder);
}


//maps with wild encounters are shown in bold
void MapEncounterDialog::mark_maps()
{
    QSet<int> maps;
    QJsonArray dict_list = encounters_file.object().value("dict_list").toArray();
    for (int i = 0; i < dict_list.count(); i++)
    {
        QJsonObject obj = dict_list.at(i).toArray().at(1).toObject();
        for (const QJsonValue &v : obj.value("@types").toObject().value("dict_list").toArray())
            if (!v.toArray().at(1).toArray().isEmpty())
                maps.insert(obj.value("@map").toInt());
    }
    for (auto it = id_map.constBegin(); it != id_map.constEnd(); ++it)
    {
        QFont font = it.value()->font(0);
        font.setBold(maps.contains(it.key()));
        it.value()->setFont(0, font);
    }
}

//fills the set combo box for the current map and selects the given version
void MapEncounterDialog::refresh_versions(int select_version)
{
    QList<QPair<int,int>> versions; //version, index in dict_list
    QJsonArray dict_list = encounters_file.object().value("dict_list").toArray();
    for (int i = 0; i < dict_list.count(); i++)
    {
        QJsonObject obj = dict_list.at(i).toArray().at(1).toObject();
        if (obj.value("@map").toInt() == current_id)
            versions.append(qMakePair(obj.value("@version").toInt(), i));
    }
    std::stable_sort(versions.begin(), versions.end());

    this->ui->combo_version->blockSignals(true);
    this->ui->combo_version->clear();
    //the standard set is always there, it is created with its first encounter type
    if (versions.isEmpty() || versions.first().first != 0)
        this->ui->combo_version->addItem(set_name(0), -1);
    QSet<int> seen;
    for (const auto &v : versions)
    {
        QString text = set_name(v.first);
        if (v.first > 0) text += QString(" (encounter_version %1)").arg(v.first);
        if (seen.contains(v.first)) text += " - DUPLICATE, remove it";
        seen.insert(v.first);
        this->ui->combo_version->addItem(text, v.second);
    }
    if (pending_version > 0 && !seen.contains(pending_version))
        this->ui->combo_version->addItem(set_name(pending_version) + QString(" (encounter_version %1)").arg(pending_version), -pending_version - 1);

    int select = 0;
    for (int i = 0; i < this->ui->combo_version->count(); i++)
    {
        int data = this->ui->combo_version->itemData(i).toInt();
        int version = data < 0 ? -data - 1 : dict_list.at(data).toArray().at(1).toObject().value("@version").toInt();
        if (version == select_version) { select = i; break; }
    }
    this->ui->combo_version->setCurrentIndex(select);
    this->ui->combo_version->blockSignals(false);
    this->combo_version_changed();
}

//writes the widgets of the current set back into the file data
void MapEncounterDialog::change_current(int version_index)
{
    QJsonObject file_obj = encounters_file.object();
    QJsonArray dict_list = file_obj.value("dict_list").toArray();
    QJsonArray entry = dict_list.at(version_index).toArray();
    QJsonObject obj = entry.at(1).toObject();

    PBSFactory factory;
    EncounterWidget *w;
    QJsonArray new_encounter = factory.create_encounter(obj.value("@map").toInt(), obj.value("@version").toInt());
    for (int i = 0; i < this->ui->encounter_layout->count(); i++)
    {
        if ((w=qobject_cast<EncounterWidget*>(this->ui->encounter_layout->itemAt(i)->widget())) != nullptr)
        {
            new_encounter = factory.encounter_add_type(new_encounter, w->type(), w->step_chance());
            new_encounter = w->add_slot_data(new_encounter);
        }
    }
    //only the encounters change, other attributes (e.g. of newer Essentials versions) stay
    obj.insert("@step_chances", new_encounter.at(1).toObject().value("@step_chances"));
    obj.insert("@types", new_encounter.at(1).toObject().value("@types"));
    entry.replace(1, obj);
    dict_list.replace(version_index, entry);
    file_obj.insert("dict_list", dict_list);
    encounters_file.setObject(file_obj);
    this->modified = true;
    this->mark_maps();
}

void MapEncounterDialog::on_treeWidget_currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous)
{
    Q_UNUSED(previous); //don't use this
    if (current == nullptr) return;
    this->current_id = current->text(2).toInt();
    this->pending_version = -1;
    this->ui->combo_version->setEnabled(true);
    this->ui->button_add_version->setEnabled(true);
    this->ui->button_add_encounter->setEnabled(true);
    this->refresh_versions(0);
}

void MapEncounterDialog::combo_version_changed()
{
    QLayoutItem *item;
    while ( (item = this->ui->encounter_layout->takeAt(0)) != 0)
    {
        delete item->widget();
        delete item;
    }

    bool ok;
    int version_index = this->ui->combo_version->currentData().toInt(&ok);
    if (!ok) return;

    if (version_index < 0) //set without data yet
    {
        int version = -version_index - 1;
        this->ui->button_remove_version->setEnabled(version > 0);
        if (version == 0)
            this->ui->label_info->setText("This map has no wild Pokémon yet. Click \"Add Encounter Type\" and choose how they appear, e.g. Land for tall grass or Water for surfing.");
        else
            this->ui->label_info->setText(QString("Variant %1 is still empty. Add encounter types to it. It replaces the standard set while a script has set $PokemonGlobal.encounter_version = %1.").arg(version));
        return;
    }

    this->ui->button_remove_version->setEnabled(true);
    QJsonArray encounters_data = encounters_file.object().value("dict_list").toArray().at(version_index).toArray();
    int version = encounters_data.at(1).toObject().value("@version").toInt();
    if (version == 0)
        this->ui->label_info->setText("The game uses this set. Every encounter type below is a way to meet wild Pokémon on this map.");
    else
        this->ui->label_info->setText(QString("This set replaces the standard set while a script has set $PokemonGlobal.encounter_version = %1 (e.g. after a story event).").arg(version));

    int encounter_types = encounters_data.at(1).toObject().value("@types").toObject().value("dict_list").toArray().count();
    for (int i = 0; i < encounter_types; i++)
    {
        EncounterWidget *w = new EncounterWidget(encounters_data, i, &this->species_model);
        this->ui->encounter_layout->addWidget(w);
        connect(w, &EncounterWidget::data_changed, this, [=]() {
            this->change_current(version_index);
        });
        connect(w, &EncounterWidget::encounter_widget_deleted, this, [=]() {
            //the widget emitted this signal itself: delete it later
            this->ui->encounter_layout->removeWidget(w);
            w->hide();
            w->deleteLater();
            this->change_current(version_index);
        });
    }
    if (encounter_types == 0)
        this->ui->label_info->setText(this->ui->label_info->text() + " There are no encounter types yet: click \"Add Encounter Type\".");
}

void MapEncounterDialog::add_encounter_type(const QString &type)
{
    bool ok;
    int version_index = this->ui->combo_version->currentData().toInt(&ok);
    if (!ok || current_id < 0) return;

    PBSFactory factory;
    QJsonObject obj = encounters_file.object();
    QJsonArray dict_list = obj.value("dict_list").toArray();
    int step_chance = qMax(0, EncounterWidget::type_info(type).step_chance);
    int version;
    if (version_index < 0)
    {
        //first encounter type of this set: create it
        version = -version_index - 1;
        QJsonArray encounter = factory.create_encounter(current_id, version);
        dict_list.append(factory.encounter_add_type(encounter, type, step_chance));
        if (version == pending_version)
            pending_version = -1;
    }
    else
    {
        QJsonArray encounter = dict_list.at(version_index).toArray();
        version = encounter.at(1).toObject().value("@version").toInt();
        dict_list.replace(version_index, factory.encounter_add_type(encounter, type, step_chance));
    }
    obj.insert("dict_list", dict_list);
    encounters_file.setObject(obj);
    this->modified = true;
    this->refresh_versions(version);
}


void MapEncounterDialog::on_button_cancel_clicked()
{
    this->close();
}


void MapEncounterDialog::on_button_ok_clicked()
{
    //sets without any Pokemon are not needed
    QJsonObject file_obj = encounters_file.object();
    QJsonArray dict_list = file_obj.value("dict_list").toArray();
    for (int i = dict_list.count() - 1; i >= 0; i--)
    {
        bool has_pokemon = false;
        for (const QJsonValue &v : dict_list.at(i).toArray().at(1).toObject().value("@types").toObject().value("dict_list").toArray())
            if (!v.toArray().at(1).toArray().isEmpty())
                has_pokemon = true;
        if (!has_pokemon)
            dict_list.removeAt(i);
    }
    file_obj.insert("dict_list", dict_list);
    encounters_file.setObject(file_obj);

    //the same map and version twice: Essentials stops compiling encounters.txt
    RPGMapInfoController mic(db);
    QSet<QPair<int,int>> seen;
    QSet<int> standard;
    QStringList duplicates, only_variants;
    for (int i = 0; i < dict_list.count(); i++)
    {
        QJsonObject obj = dict_list.at(i).toArray().at(1).toObject();
        QPair<int,int> key(obj.value("@map").toInt(), obj.value("@version").toInt());
        if (seen.contains(key))
            duplicates.append(QString("%1 (map %2), %3").arg(mic.get_name(key.first)).arg(key.first).arg(set_name(key.second)));
        seen.insert(key);
        if (key.second == 0) standard.insert(key.first);
    }
    for (const auto &key : seen)
        if (!standard.contains(key.first))
            only_variants.append(QString("%1 (map %2)").arg(mic.get_name(key.first)).arg(key.first));
    only_variants.removeDuplicates();

    QString warning;
    if (!duplicates.isEmpty())
        warning += "These sets are defined twice, Pokemon Essentials does not accept this (remove one of them):\n" + duplicates.join("\n") + "\n\n";
    if (!only_variants.isEmpty())
        warning += "These maps only have variants and no standard set. Without a script setting $PokemonGlobal.encounter_version, no wild Pokémon appear there:\n" + only_variants.join("\n") + "\n\n";
    if (!warning.isEmpty()
            && QMessageBox::warning(this, "Map Encounters", warning + "Save anyway?", QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
    {
        this->refresh_versions(0);
        return;
    }

    try
    {
        //the PBS text file first: Essentials recompiles encounters.dat if a PBS file is newer
        QString pbs_path = this->write_pbs_file();
        Writer writer(&encounters_file, db->data_dir + "encounters.dat", false, true);
        this->modified = false;

        QString message = "Saved " + QDir::toNativeSeparators(db->data_dir + "encounters.dat");
        if (!pbs_path.isEmpty())
            message += "\nand " + QDir::toNativeSeparators(pbs_path);
        QMessageBox::information(this, "Map Encounters", message);
    }
    catch (const RXException &e)
    {
        QMessageBox::critical(this, "Map Encounters", "Saving failed: " + e.message());
    }
    if (current_id >= 0)
        this->refresh_versions(0);
}

//writes PBS/encounters.txt in the format of Pokemon Essentials, returns its path ("" if there is no PBS folder)
QString MapEncounterDialog::write_pbs_file()
{
    QString pbs_path = FileOpener(db->project_dir, "PBS").get_existing_directory();
    if (pbs_path.isEmpty())
        return "";
    QDir pbs_dir(pbs_path);

    //encounters sorted by map and version
    QJsonArray dict_list = encounters_file.object().value("dict_list").toArray();
    QList<QPair<QPair<int,int>,QJsonObject>> encounters;
    for (int i = 0; i < dict_list.count(); i++)
    {
        QJsonObject obj = dict_list.at(i).toArray().at(1).toObject();
        encounters.append(qMakePair(qMakePair(obj.value("@map").toInt(), obj.value("@version").toInt()), obj));
    }
    std::stable_sort(encounters.begin(), encounters.end(), [](const QPair<QPair<int,int>,QJsonObject> &a, const QPair<QPair<int,int>,QJsonObject> &b){ return a.first < b.first; });

    RPGMapInfoController mic(db);
    QString text = QString(QChar(0xFEFF)) + "# See the documentation on the wiki to learn how to edit this file.\r\n";
    for (const auto &e : encounters)
    {
        const QJsonObject &obj = e.second;
        int map = e.first.first, version = e.first.second;
        text += "#-------------------------------\r\n";
        if (version > 0)
            text += QString("[%1,%2]").arg(map, 3, 10, QChar('0')).arg(version);
        else
            text += QString("[%1]").arg(map, 3, 10, QChar('0'));
        QString map_name = mic.get_name(map);
        if (!map_name.isEmpty())
            text += " # " + map_name;
        text += "\r\n";

        QHash<QString,int> step_chances;
        for (const QJsonValue &v : obj.value("@step_chances").toObject().value("dict_list").toArray())
            step_chances.insert(v.toArray().at(0).toObject().value("symbol_value").toString(), v.toArray().at(1).toInt());

        for (const QJsonValue &v : obj.value("@types").toObject().value("dict_list").toArray())
        {
            QString type = v.toArray().at(0).toObject().value("symbol_value").toString();
            QJsonArray mons = v.toArray().at(1).toArray();
            if (mons.isEmpty()) continue; //like Essentials: types without slots are not written
            int step_chance = step_chances.value(type, 0);
            text += step_chance > 0 ? QString("%1,%2\r\n").arg(type).arg(step_chance) : type + "\r\n";
            for (const QJsonValue &mon : mons)
            {
                QJsonArray a = mon.toArray();
                int prob = a.at(0).toInt(), from = a.at(2).toInt(), to = a.at(3).toInt();
                QString species = a.at(1).toObject().value("symbol_value").toString();
                if (from == to)
                    text += QString("    %1,%2,%3\r\n").arg(prob).arg(species).arg(from);
                else
                    text += QString("    %1,%2,%3,%4\r\n").arg(prob).arg(species).arg(from).arg(to);
            }
        }
    }

    QString path = pbs_dir.filePath("encounters.txt");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        throw RXException("Could not open " + path + " for writing: " + file.errorString());
    file.write(text.toUtf8());
    if (!file.commit())
        throw RXException("Could not write " + path + ": " + file.errorString());
    return path;
}



void MapEncounterDialog::on_button_add_version_clicked()
{
    //next free number as suggestion
    int next = 1;
    QJsonArray dict_list = encounters_file.object().value("dict_list").toArray();
    for (int i = 0; i < dict_list.count(); i++)
    {
        QJsonObject obj = dict_list.at(i).toArray().at(1).toObject();
        if (obj.value("@map").toInt() == current_id)
            next = qMax(next, obj.value("@version").toInt() + 1);
    }

    bool ok;
    int version = QInputDialog::getInt(this, "Add Variant",
                                       "A variant replaces the standard encounters of this map\n"
                                       "while a script has set $PokemonGlobal.encounter_version to its number.\n\n"
                                       "Number of the variant:", next, 1, 100, 1, &ok);
    if (!ok)
        return;
    //an existing variant is just selected (Essentials refuses duplicates)
    this->pending_version = version;
    this->refresh_versions(version);
}


void MapEncounterDialog::on_button_remove_version_clicked()
{
    bool ok;
    int version_index = this->ui->combo_version->currentData().toInt(&ok);
    if (!ok) return;

    if (version_index < 0) //empty variant, not in the file yet
    {
        this->pending_version = -1;
        this->refresh_versions(0);
        return;
    }

    if (QMessageBox::question(this, "Remove Set", QString("Do you really want to remove all encounters of \"%1\" on this map?").arg(this->ui->combo_version->currentText())) != QMessageBox::Yes)
        return;

    QJsonObject obj = encounters_file.object();
    QJsonArray dict_list = obj.value("dict_list").toArray();
    dict_list.removeAt(version_index);
    obj.insert("dict_list", dict_list);
    encounters_file.setObject(obj);
    this->modified = true;
    this->mark_maps();
    this->refresh_versions(0);
}
