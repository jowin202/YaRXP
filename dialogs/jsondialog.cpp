#include "jsondialog.h"
#include "ui_jsondialog.h"

#include "RXIO2/factory.h"
#include "RXIO2/rpgdb.h"

#include <QFileDialog>
#include <QMessageBox>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonParseError>
#include <QFile>
#include <QDir>
#include <QSettings>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QTime>
#include <QCloseEvent>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QUrl>
#include <QScrollBar>
#include <QTreeWidgetItem>
#include <QHeaderView>
#include <algorithm>

//a package folder is only deleted if it contains this file (never delete foreign folders)
static const char *PACKAGE_MARKER = ".yarxp_ai_package";

enum { COL_NAME, COL_ID, COL_STATUS };

JsonDialog::JsonDialog(RPGDB *db, Source source, Importer importer, PackageExporter exporter, QWidget *parent)
    : QDialog(parent), ui(new Ui::JsonDialog), db(db), source(source), importer(importer), package_exporter(exporter)
{
    ui->setupUi(this);

    this->ui->tree->setHeaderLabels({"Map", "ID", "Status"});
    this->ui->tree->header()->setStretchLastSection(true);
    this->ui->tree->setColumnWidth(COL_NAME, 260);
    this->ui->tree->setColumnWidth(COL_ID, 50);
    connect(this->ui->tree, &QTreeWidget::itemChanged, this, &JsonDialog::item_changed);
    connect(this->ui->tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
        emit map_activated(item->data(COL_NAME, Qt::UserRole).toInt());
    });

    //AIs (and editors) often write files in several steps or via rename -> wait until it is quiet
    this->watcher = new QFileSystemWatcher(this);
    this->watch_timer = new QTimer(this);
    this->watch_timer->setSingleShot(true);
    this->watch_timer->setInterval(800);
    connect(this->watcher, &QFileSystemWatcher::fileChanged, this, &JsonDialog::path_changed);
    connect(this->watcher, &QFileSystemWatcher::directoryChanged, this, &JsonDialog::path_changed);
    connect(this->watch_timer, &QTimer::timeout, this, &JsonDialog::check_dirty);

    connect(this->ui->check_tiles, &QCheckBox::toggled, this->ui->check_rows, &QCheckBox::setEnabled);

    this->update_folder_label();
    this->refresh_maps();
}

JsonDialog::~JsonDialog()
{
    //no import here: when the main window is destroyed, the map data might be gone already
    this->stop_all(false);
    delete ui;
}

void JsonDialog::closeEvent(QCloseEvent *event)
{
    this->stop_all(true);
    QDialog::closeEvent(event);
}

bool JsonDialog::event(QEvent *event)
{
    //maps might have been added, renamed or moved in the main window
    //(not while a check box is handled: the tree must not be rebuilt under the clicked item)
    if (event->type() == QEvent::WindowActivate)
    {
        if (this->busy) this->refresh_pending = true;
        else this->refresh_maps();
    }
    return QDialog::event(event);
}

void JsonDialog::on_button_close_clicked()
{
    this->close();
}


// ---------------------------------------------------------------------------
// map tree
// ---------------------------------------------------------------------------

void JsonDialog::refresh_maps()
{
    //keep the view state of the old tree
    QSet<int> expanded;
    bool first_fill = this->items.isEmpty();
    for (auto it = this->items.begin(); it != this->items.end(); ++it)
        if (it.value()->isExpanded()) expanded.insert(it.key());
    int current = this->ui->tree->currentItem() ? this->ui->tree->currentItem()->data(COL_NAME, Qt::UserRole).toInt() : -1;
    int scroll = this->ui->tree->verticalScrollBar()->value();

    this->updating = true;
    this->ui->tree->clear();
    this->items.clear();

    struct Info { int id; int parent; int order; QString name; bool expanded; };
    QList<Info> infos;
    QJsonObject mapinfos = this->db->get_mapinfos()->object();
    for (auto it = mapinfos.begin(); it != mapinfos.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QJsonObject info = it.value().toObject();
        infos.append({it.key().toInt(), info.value("@parent_id").toInt(), info.value("@order").toInt(),
                      info.value("@name").toString(), info.value("@expanded").toBool()});
    }
    std::sort(infos.begin(), infos.end(), [](const Info &a, const Info &b) {
        return a.order != b.order ? a.order < b.order : a.id < b.id;
    });

    //parents first; maps with a missing parent (or a parent loop) end up at the top level
    QList<Info> pending = infos;
    while (!pending.isEmpty())
    {
        int before = pending.count();
        for (int i = 0; i < pending.count(); i++)
        {
            const Info &info = pending.at(i);
            bool top = info.parent <= 0;
            if (!top && !this->items.contains(info.parent)) continue;

            QTreeWidgetItem *item = new QTreeWidgetItem();
            item->setText(COL_NAME, info.name);
            item->setText(COL_ID, QString::number(info.id).rightJustified(3, '0'));
            item->setData(COL_NAME, Qt::UserRole, info.id);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(COL_NAME, this->watches.contains(info.id) ? Qt::Checked : Qt::Unchecked);
            item->setText(COL_STATUS, this->status.value(info.id));
            if (top) this->ui->tree->addTopLevelItem(item);
            else this->items.value(info.parent)->addChild(item);
            this->items.insert(info.id, item);
            pending.removeAt(i--);
        }
        if (pending.count() == before) //only orphans left -> next round puts them at the top level
        {
            for (Info &info : pending) info.parent = 0;
        }
    }

    for (const Info &info : infos)
    {
        QTreeWidgetItem *item = this->items.value(info.id);
        if (first_fill ? info.expanded : expanded.contains(info.id))
            item->setExpanded(true);
    }
    //checked maps have to be visible
    for (auto it = this->watches.begin(); it != this->watches.end(); ++it)
        if (this->items.contains(it.key()))
            for (QTreeWidgetItem *p = this->items.value(it.key())->parent(); p; p = p->parent())
                p->setExpanded(true);

    if (this->items.contains(current))
        this->ui->tree->setCurrentItem(this->items.value(current));
    this->ui->tree->verticalScrollBar()->setValue(scroll);
    this->updating = false;

    //maps which do not exist anymore (e.g. other project) are not watched any longer
    for (int id : this->watches.keys())
        if (!this->items.contains(id))
            this->stop_watching(id, false);

    this->update_summary();
}

void JsonDialog::show_map(int map_id)
{
    QTreeWidgetItem *item = this->items.value(map_id);
    if (!item) return;
    this->ui->tree->setCurrentItem(item);
    this->ui->tree->scrollToItem(item);
}

void JsonDialog::forget_map(int map_id)
{
    this->stop_watching(map_id, false);
    this->status.remove(map_id);
}

void JsonDialog::item_changed(QTreeWidgetItem *item, int column)
{
    if (this->updating || column != COL_NAME) return;
    int map_id = item->data(COL_NAME, Qt::UserRole).toInt();
    bool checked = item->checkState(COL_NAME) == Qt::Checked;
    if (checked == this->watches.contains(map_id)) return;

    this->busy = true;
    if (checked)
    {
        if (!this->start_watching(map_id))
            this->set_checked(map_id, false);
    }
    else
        this->stop_watching(map_id, true);
    this->update_summary();
    this->busy = false;

    if (this->refresh_pending)
    {
        this->refresh_pending = false;
        QTimer::singleShot(0, this, &JsonDialog::refresh_maps);
    }
}

void JsonDialog::set_checked(int map_id, bool checked)
{
    QTreeWidgetItem *item = this->items.value(map_id);
    if (!item) return;
    this->updating = true;
    item->setCheckState(COL_NAME, checked ? Qt::Checked : Qt::Unchecked);
    this->updating = false;
}

void JsonDialog::set_status(int map_id, QString text, bool error)
{
    this->status.insert(map_id, text);
    QTreeWidgetItem *item = this->items.value(map_id);
    if (item)
    {
        this->updating = true;
        item->setText(COL_STATUS, text);
        item->setToolTip(COL_STATUS, text);
        item->setForeground(COL_STATUS, error ? QBrush(Qt::red) : QBrush());
        this->updating = false;
    }
}

void JsonDialog::update_summary()
{
    if (this->watches.isEmpty())
        this->ui->label_summary->setText("No map is being edited. Check maps to export them for the AI.");
    else
    {
        QStringList ids;
        QList<int> keys = this->watches.keys();
        std::sort(keys.begin(), keys.end());
        for (int id : keys) ids.append(QString::number(id));
        this->ui->label_summary->setText(QString("%1 map(s) exported and watched: %2").arg(keys.count()).arg(ids.join(", ")));
    }
    this->ui->button_uncheck_all->setEnabled(!this->watches.isEmpty());
}

void JsonDialog::on_button_uncheck_all_clicked()
{
    this->stop_all(true);
    for (int id : this->items.keys())
        this->set_checked(id, false);
    this->update_summary();
}


// ---------------------------------------------------------------------------
// AI package folder
// ---------------------------------------------------------------------------

static bool write_file(QString path, QByteArray content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    bool ok = file.write(content) == content.size();
    file.close();
    return ok;
}

//reads a json object; returns an error message
static QString read_json_object(QString path, QJsonObject *result)
{
    QString name = QFileInfo(path).fileName();
    QFile file(path);
    if (!file.exists()) return name + " not found";
    if (!file.open(QIODevice::ReadOnly)) return name + " not readable";
    QByteArray json = file.readAll();
    file.close();

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError)
    {
        int line = json.left(err.offset).count('\n') + 1;
        return QString("%1 invalid: %2 (line %3)").arg(name, err.errorString()).arg(line);
    }
    if (!doc.isObject()) return name + " is no object";
    *result = doc.object();
    return QString();
}

//map.json + events/*.json -> map in the internal format; returns an error message
static QString read_package(QString dir, QJsonObject *result)
{
    QJsonObject map;
    QString error = read_json_object(QDir(dir).filePath("map.json"), &map);
    if (!error.isEmpty()) return error;
    map = JsonDialog::map_from_readable(map, &error);
    if (!error.isEmpty()) return "map.json: " + error;

    QDir events_dir(QDir(dir).filePath("events"));
    if (!events_dir.exists()) return "folder events not found";

    QJsonObject events;
    events.insert("RXClass", "dictionary");
    static const QRegularExpression digits("(\\d+)");
    for (const QString &name : events_dir.entryList({"*.json"}, QDir::Files, QDir::Name))
    {
        QJsonObject event;
        error = read_json_object(events_dir.filePath(name), &event);
        if (!error.isEmpty()) return "events/" + error;

        //the id inside the file counts, the file name is only the fallback
        int id = event.value("@id").toInt();
        if (id <= 0)
        {
            QRegularExpressionMatch m = digits.match(name);
            id = m.hasMatch() ? m.captured(1).toInt() : 0;
        }
        if (id <= 0) return "events/" + name + ": no @id";
        if (events.contains(QString::number(id)))
            return QString("events/%1: event id %2 is used twice").arg(name).arg(id);
        event.insert("@id", id);
        events.insert(QString::number(id), event);
    }
    map.insert("@events", events);

    *result = map;
    return QString();
}

QString JsonDialog::base_dir(bool ask_if_missing)
{
    QString base = QSettings().value("ai_package_base_dir").toString();
    if ((base.isEmpty() || !QDir(base).exists()) && ask_if_missing)
        base = this->choose_base_dir();
    return (base.isEmpty() || !QDir(base).exists()) ? QString() : base;
}

QString JsonDialog::choose_base_dir()
{
    QSettings settings;
    QString dir = settings.value("ai_package_base_dir", QDir::homePath()).toString();
    dir = QFileDialog::getExistingDirectory(this,
        "Folder for AI packages (a subfolder per map is created inside)", dir);
    if (!dir.isEmpty())
        settings.setValue("ai_package_base_dir", dir);
    this->update_folder_label();
    return dir;
}

void JsonDialog::update_folder_label()
{
    QString base = this->base_dir(false);
    this->ui->label_folder->setText(base.isEmpty() ? "AI folder: (not set)" : "AI folder: " + QDir::toNativeSeparators(base));
    this->ui->button_open_folder->setEnabled(!base.isEmpty());
}

void JsonDialog::on_button_ai_folder_clicked()
{
    this->choose_base_dir();
}

void JsonDialog::on_button_open_folder_clicked()
{
    QString base = this->base_dir(false);
    if (!base.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(base));
}

bool JsonDialog::remove_package_dir(QString dir)
{
    if (dir.isEmpty() || !QDir(dir).exists()) return true;
    if (!QFile::exists(QDir(dir).filePath(PACKAGE_MARKER))) return false; //not created by us
    return QDir(dir).removeRecursively();
}

QJsonObject JsonDialog::generate_object(int map_id)
{
    QJsonObject out = this->source(map_id);
    if (!this->ui->check_tiles->isChecked())
        out.remove("@data");
    else if (this->ui->check_rows->isChecked())
        out = map_to_readable(out);
    return out;
}

QString JsonDialog::write_package(int map_id, QString dir)
{
    QJsonObject map = this->generate_object(map_id);
    if (map.isEmpty())
        return QString("Map %1 could not be read.").arg(map_id);

    QDir d(dir);
    if (d.exists() && !remove_package_dir(dir)) //left over e.g. after a crash
        return "The folder " + QDir::toNativeSeparators(dir) + " already exists and was not created by YaRXP.";
    if (!d.mkpath("events"))
        return "Could not create " + QDir::toNativeSeparators(dir);
    write_file(d.filePath(PACKAGE_MARKER), "This folder is deleted by YaRXP when watching stops.\n");

    QJsonObject events = map.value("@events").toObject();
    map.remove("@events");

    QJsonDocument::JsonFormat format = this->ui->check_compact->isChecked() ? QJsonDocument::Compact : QJsonDocument::Indented;
    if (!write_file(d.filePath("map.json"), QJsonDocument(map).toJson(format)))
        return "Could not write map.json";

    for (auto it = events.begin(); it != events.end(); ++it)
    {
        if (it.key() == "RXClass") continue;
        QString name = QString("events/EV%1.json").arg(it.key().toInt(), 3, 10, QChar('0'));
        if (!write_file(d.filePath(name), QJsonDocument(it.value().toObject()).toJson(QJsonDocument::Indented)))
            return "Could not write " + name;
    }

    return this->package_exporter(map_id, dir);
}

bool JsonDialog::start_watching(int map_id)
{
    QString base = this->base_dir(true);
    if (base.isEmpty()) return false;
    QString dir = QDir(base).filePath(QString::number(map_id));

    QString error = this->write_package(map_id, dir);
    QJsonObject baseline;
    //the current content is the baseline, only later changes are imported
    if (error.isEmpty())
        error = read_package(dir, &baseline);
    if (!error.isEmpty())
    {
        remove_package_dir(dir);
        this->set_status(map_id, "Export failed: " + error, true);
        QMessageBox::critical(this, "Export for AI", QString("Map %1: %2").arg(map_id).arg(error));
        return false;
    }

    this->watches.insert(map_id, {dir, baseline});
    this->rewatch(dir);
    this->set_status(map_id, QTime::currentTime().toString("HH:mm:ss") + " Watching " + QDir::toNativeSeparators(dir));
    return true;
}

void JsonDialog::stop_watching(int map_id, bool import_pending)
{
    if (!this->watches.contains(map_id)) return;

    //changes within the last moment have not been imported yet
    if (import_pending)
        this->check(map_id);

    QString dir = this->watches.take(map_id).dir;
    this->dirty.remove(map_id);
    QStringList paths;
    for (const QString &path : this->watcher->files() + this->watcher->directories())
        if (path == dir || path.startsWith(dir + "/"))
            paths.append(path);
    if (!paths.isEmpty()) this->watcher->removePaths(paths);

    if (remove_package_dir(dir))
    {
        //keep an error of the last import visible
        if (!this->status.value(map_id).contains("failed"))
            this->set_status(map_id, QTime::currentTime().toString("HH:mm:ss") + " Stopped, folder deleted");
    }
    else
        this->set_status(map_id, "Stopped, could not delete " + QDir::toNativeSeparators(dir), true);
    this->set_checked(map_id, false);
    this->update_summary();
}

void JsonDialog::stop_all(bool import_pending)
{
    this->watch_timer->stop();
    for (int id : this->watches.keys())
        this->stop_watching(id, import_pending);
}

void JsonDialog::rewatch(QString dir)
{
    //files replaced by rename drop out of the watcher, new event files appear -> add them again
    QStringList dirs = { dir, QDir(dir).filePath("events") };
    QStringList files = { QDir(dir).filePath("map.json") };
    QDir events_dir(dirs.last());
    for (const QString &name : events_dir.entryList({"*.json"}, QDir::Files))
        files.append(events_dir.filePath(name));

    for (const QString &path : dirs + files)
    {
        if (!QFileInfo::exists(path)) continue;
        bool is_dir = QFileInfo(path).isDir();
        if (!(is_dir ? this->watcher->directories() : this->watcher->files()).contains(path))
            this->watcher->addPath(path);
    }
}

void JsonDialog::path_changed(const QString &path)
{
    for (auto it = this->watches.begin(); it != this->watches.end(); ++it)
        if (path == it.value().dir || path.startsWith(it.value().dir + "/"))
            this->dirty.insert(it.key());
    this->watch_timer->start();
}

void JsonDialog::check_dirty()
{
    QSet<int> ids = this->dirty;
    this->dirty.clear();
    for (int id : ids)
        this->check(id);
}

void JsonDialog::check(int map_id)
{
    if (!this->watches.contains(map_id)) return;
    Watch &watch = this->watches[map_id];
    this->rewatch(watch.dir);

    QString time = QTime::currentTime().toString("HH:mm:ss");
    QJsonObject current;
    QString error = read_package(watch.dir, &current);
    if (!error.isEmpty())
    {
        //probably still being written, wait for the next change
        this->set_status(map_id, time + " " + error + " - waiting for next change", true);
        return;
    }
    if (current == watch.last) return; //only formatting changed

    error = this->importer(map_id, current);
    watch.last = current; //do not retry the same content
    if (!error.isEmpty())
    {
        this->set_status(map_id, time + " Import failed: " + error, true);
        return;
    }

    //give the AI fresh images (the json files stay untouched)
    QString status = time + " Imported";
    QString export_error = this->package_exporter(map_id, watch.dir);
    if (!export_error.isEmpty()) status += " (refreshing images failed: " + export_error + ")";
    this->set_status(map_id, status, !export_error.isEmpty());
}


// ---------------------------------------------------------------------------
// json helpers
// ---------------------------------------------------------------------------

QJsonObject JsonDialog::map_to_readable(QJsonObject map)
{
    QJsonObject data = map.value("@data").toObject();
    if (!data.contains("values")) return map;

    QJsonArray values = data.value("values").toArray();
    int x = data.value("x").toInt();
    int y = data.value("y").toInt();
    int z = data.value("z").toInt();
    if (x <= 0 || y <= 0 || z <= 0 || values.count() != x*y*z) return map;

    QJsonArray layers;
    for (int l = 0; l < z; l++)
    {
        QJsonArray rows;
        for (int j = 0; j < y; j++)
        {
            QStringList row;
            for (int i = 0; i < x; i++)
                row.append(QString("%1").arg(values.at(i + j*x + l*x*y).toInt(), 4));
            rows.append(row.join(' ').trimmed());
        }
        layers.append(rows);
    }

    data.remove("values");
    data.insert("layers", layers);
    data.insert("layers_format", "layers[layer][y] is a string with x tile ids separated by spaces. "
                                 "0 = empty, 48-383 = autotiles (48 per autotile), 384+ = tileset tiles (384 + 8*row + column).");
    map.insert("@data", data);
    return map;
}

QJsonObject JsonDialog::map_from_readable(QJsonObject map, QString *error)
{
    if (!map.contains("@data")) return map;
    QJsonObject data = map.value("@data").toObject();
    data.remove("layers_format");
    if (!data.contains("layers"))
    {
        map.insert("@data", data);
        return map;
    }

    QJsonArray layers = data.value("layers").toArray();
    int z = layers.count();
    int y = -1, x = -1;
    QJsonArray values;
    QList<QList<int>> parsed_layers;

    for (int l = 0; l < z; l++)
    {
        QJsonArray rows = layers.at(l).toArray();
        if (y == -1) y = rows.count();
        if (rows.count() != y)
        {
            *error = QString("Layer %1 has %2 rows, expected %3.").arg(l).arg(rows.count()).arg(y);
            return map;
        }
        QList<int> layer_values;
        for (int j = 0; j < rows.count(); j++)
        {
            QStringList numbers;
            if (rows.at(j).isString())
                numbers = rows.at(j).toString().split(' ', Qt::SkipEmptyParts);
            else //also accept arrays of numbers
                for (const QJsonValue &v : rows.at(j).toArray())
                    numbers.append(QString::number(v.toInt()));

            if (x == -1) x = numbers.count();
            if (numbers.count() != x)
            {
                *error = QString("Layer %1, row %2 has %3 tiles, expected %4.").arg(l).arg(j).arg(numbers.count()).arg(x);
                return map;
            }
            for (const QString &n : numbers)
            {
                bool ok;
                int id = n.toInt(&ok);
                if (!ok || id < 0)
                {
                    *error = QString("Layer %1, row %2: invalid tile id \"%3\".").arg(l).arg(j).arg(n);
                    return map;
                }
                layer_values.append(id);
            }
        }
        parsed_layers.append(layer_values);
    }

    for (const QList<int> &layer : parsed_layers)
        for (int id : layer)
            values.append(id);

    data.remove("layers");
    data.insert("values", values);
    data.insert("x", qMax(x, 0));
    data.insert("y", qMax(y, 0));
    data.insert("z", z);
    if (!data.contains("RXClass")) data.insert("RXClass", "Table");
    if (!data.contains("shitty_num")) data.insert("shitty_num", 3);
    map.insert("@data", data);
    return map;
}

//inserts keys of b which are missing in a, nested objects are merged too
static QJsonObject fill_missing(QJsonObject a, const QJsonObject &b)
{
    for (auto it = b.begin(); it != b.end(); ++it)
    {
        if (!a.contains(it.key()))
            a.insert(it.key(), it.value());
        else if (a.value(it.key()).isObject() && it.value().isObject())
            a.insert(it.key(), fill_missing(a.value(it.key()).toObject(), it.value().toObject()));
    }
    return a;
}

QJsonObject JsonDialog::normalize_page(QJsonObject page)
{
    QJsonObject default_page = Factory().create_event(0,0,0).value("@pages").toArray().at(0).toObject();
    page = fill_missing(page, default_page);

    //the command list has to end with an empty command (code 0, indent 0)
    QJsonArray list = page.value("@list").toArray();
    QJsonArray fixed_list;
    for (const QJsonValue &v : list)
    {
        QJsonObject cmd = fill_missing(v.toObject(), Factory().create_empty_event_command());
        fixed_list.append(cmd);
    }
    if (fixed_list.isEmpty()
            || fixed_list.last().toObject().value("@code").toInt() != 0
            || fixed_list.last().toObject().value("@indent").toInt() != 0)
        fixed_list.append(Factory().create_empty_event_command());
    page.insert("@list", fixed_list);
    return page;
}

QJsonObject JsonDialog::normalize_event(QJsonObject event)
{
    QJsonArray pages;
    for (const QJsonValue &v : event.value("@pages").toArray())
        pages.append(normalize_page(v.toObject()));
    if (pages.isEmpty())
        pages = Factory().create_event(0,0,0).value("@pages").toArray();
    event.insert("@pages", pages);
    if (!event.contains("RXClass")) event.insert("RXClass", "RPG::Event");
    if (!event.contains("@name")) event.insert("@name", QString("Event %1").arg(event.value("@id").toInt()));
    return event;
}
