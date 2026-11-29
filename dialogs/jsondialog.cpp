#include "jsondialog.h"
#include "ui_jsondialog.h"

#include "RXIO2/factory.h"

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QMessageBox>
#include <QFontDatabase>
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

//a package folder is only deleted if it contains this file (never delete foreign folders)
static const char *PACKAGE_MARKER = ".yarxp_ai_package";

JsonDialog::JsonDialog(QJsonObject obj, Importer importer, QWidget *parent)
    : QDialog(parent), ui(new Ui::JsonDialog), obj(obj), importer(importer)
{
    ui->setupUi(this);

    this->ui->edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    //see set_package_exporter
    this->ui->button_ai_package->setVisible(false);
    this->ui->button_ai_folder->setVisible(false);
    this->ui->button_stop_watch->setEnabled(false);

    //AIs (and editors) often write files in several steps or via rename -> wait until it is quiet
    this->watcher = new QFileSystemWatcher(this);
    this->watch_timer = new QTimer(this);
    this->watch_timer->setSingleShot(true);
    this->watch_timer->setInterval(800);
    connect(this->watcher, &QFileSystemWatcher::fileChanged, this->watch_timer, qOverload<>(&QTimer::start));
    connect(this->watcher, &QFileSystemWatcher::directoryChanged, this->watch_timer, qOverload<>(&QTimer::start));
    connect(this->watch_timer, &QTimer::timeout, this, &JsonDialog::check_watched_files);

    connect(this->ui->check_tiles, &QCheckBox::toggled, this, &JsonDialog::update_text);
    connect(this->ui->check_rows, &QCheckBox::toggled, this, &JsonDialog::update_text);
    connect(this->ui->check_compact, &QCheckBox::toggled, this, &JsonDialog::update_text);

    this->update_text();
}

JsonDialog::~JsonDialog()
{
    //no import here: when the main window is destroyed, the map view might be gone already
    this->stop_watching(false);
    delete ui;
}

void JsonDialog::closeEvent(QCloseEvent *event)
{
    this->stop_watching(true);
    QDialog::closeEvent(event);
}

void JsonDialog::set_package_exporter(int map_id, PackageExporter exporter)
{
    this->package_map_id = map_id;
    this->package_exporter = exporter;
    this->ui->button_ai_package->setVisible(exporter != nullptr);
    this->ui->button_ai_folder->setVisible(exporter != nullptr);
}

void JsonDialog::set_source(Source source)
{
    this->source = source;
}

QJsonObject JsonDialog::generate_object()
{
    QJsonObject out = this->obj;
    if (!this->ui->check_tiles->isChecked())
        out.remove("@data");
    else if (this->ui->check_rows->isChecked())
        out = map_to_readable(out);
    return out;
}

QByteArray JsonDialog::generate_json()
{
    QJsonDocument::JsonFormat format = this->ui->check_compact->isChecked() ? QJsonDocument::Compact : QJsonDocument::Indented;
    return QJsonDocument(this->generate_object()).toJson(format);
}

void JsonDialog::update_text()
{
    this->ui->check_rows->setEnabled(this->ui->check_tiles->isChecked());
    QByteArray json = this->generate_json();
    this->ui->edit->setPlainText(QString::fromUtf8(json));

    this->ui->label_info->setText(QString("%1 characters. ").arg(json.size()) +
        "Import merges: keys contained in the JSON replace the ones of the map, missing keys stay unchanged. "
        "Can be undone with Undo.");
}

void JsonDialog::on_button_copy_clicked()
{
    QApplication::clipboard()->setText(this->ui->edit->toPlainText());
}

void JsonDialog::on_button_paste_clicked()
{
    QString text = QApplication::clipboard()->text().trimmed();
    if (text.isEmpty()) return;

    //AIs like to wrap json in a markdown code block
    if (text.startsWith("```"))
    {
        int first_newline = text.indexOf('\n');
        int last_fence = text.lastIndexOf("```");
        if (first_newline >= 0 && last_fence > first_newline)
            text = text.mid(first_newline + 1, last_fence - first_newline - 1);
    }
    this->ui->edit->setPlainText(text);
}

void JsonDialog::on_button_save_clicked()
{
    QSettings settings;
    QString dir = settings.value("json_export_dir", QDir::homePath()).toString();
    QString path = QFileDialog::getSaveFileName(this, "Save JSON", dir, "JSON (*.json);;All Files (*)");
    if (path.isEmpty()) return;
    if (!path.contains('.')) path += ".json";

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        QMessageBox::critical(this, "Error", "Could not write " + path);
        return;
    }
    file.write(this->ui->edit->toPlainText().toUtf8());
    file.close();
    settings.setValue("json_export_dir", QFileInfo(path).absolutePath());
}

void JsonDialog::on_button_load_clicked()
{
    QSettings settings;
    QString dir = settings.value("json_export_dir", QDir::homePath()).toString();
    QString path = QFileDialog::getOpenFileName(this, "Load JSON", dir, "JSON (*.json);;All Files (*)");
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        QMessageBox::critical(this, "Error", "Could not read " + path);
        return;
    }
    this->ui->edit->setPlainText(QString::fromUtf8(file.readAll()));
    file.close();
    settings.setValue("json_export_dir", QFileInfo(path).absolutePath());
}

void JsonDialog::on_button_reset_clicked()
{
    this->update_text();
}

void JsonDialog::on_button_close_clicked()
{
    this->close();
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

QString JsonDialog::choose_base_dir()
{
    QSettings settings;
    QString dir = settings.value("ai_package_base_dir", QDir::homePath()).toString();
    dir = QFileDialog::getExistingDirectory(this,
        "Folder for AI packages (a subfolder per map is created inside)", dir);
    if (!dir.isEmpty())
        settings.setValue("ai_package_base_dir", dir);
    return dir;
}

void JsonDialog::on_button_ai_folder_clicked()
{
    this->choose_base_dir();
}

bool JsonDialog::remove_package_dir(QString dir)
{
    if (dir.isEmpty() || !QDir(dir).exists()) return true;
    if (!QFile::exists(QDir(dir).filePath(PACKAGE_MARKER))) return false; //not created by us
    return QDir(dir).removeRecursively();
}

QString JsonDialog::write_package(QString dir)
{
    QDir d(dir);
    if (d.exists() && !remove_package_dir(dir)) //left over e.g. after a crash
        return "The folder " + QDir::toNativeSeparators(dir) + " already exists and was not created by YaRXP.";
    if (!d.mkpath("events"))
        return "Could not create " + QDir::toNativeSeparators(dir);
    write_file(d.filePath(PACKAGE_MARKER), "This folder is deleted by YaRXP when watching stops.\n");

    QJsonObject map = this->generate_object();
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

    return this->package_exporter(dir);
}

void JsonDialog::on_button_ai_package_clicked()
{
    if (!this->package_exporter) return;

    QSettings settings;
    QString base = settings.value("ai_package_base_dir").toString();
    if (base.isEmpty() || !QDir(base).exists())
        base = this->choose_base_dir();
    if (base.isEmpty()) return;

    QString dir = QDir(base).filePath(QString::number(this->package_map_id));

    //a new export replaces the old package (pending changes are imported first)
    this->stop_watching(true);

    QString error = this->write_package(dir);
    if (!error.isEmpty())
    {
        QMessageBox::critical(this, "Export for AI", error);
        return;
    }
    this->start_watching(dir);
}

void JsonDialog::on_button_stop_watch_clicked()
{
    this->stop_watching(true);
}

void JsonDialog::start_watching(QString dir)
{
    //the current content is the baseline, only later changes are imported
    QJsonObject baseline;
    QString error = read_package(dir, &baseline);
    if (!error.isEmpty())
    {
        QMessageBox::critical(this, "Export for AI", error + "\n" + QDir::toNativeSeparators(dir));
        remove_package_dir(dir);
        return;
    }

    this->watch_dir = dir;
    this->watch_last = baseline;
    this->rewatch();
    this->ui->button_stop_watch->setEnabled(true);
    this->ui->label_watch->setText("Watching " + QDir::toNativeSeparators(dir));
}

void JsonDialog::stop_watching(bool import_pending)
{
    if (this->watch_dir.isEmpty()) return;

    //changes within the last moment have not been imported yet
    if (import_pending)
        this->check_watched_files();

    this->watch_timer->stop();
    if (!this->watcher->files().isEmpty()) this->watcher->removePaths(this->watcher->files());
    if (!this->watcher->directories().isEmpty()) this->watcher->removePaths(this->watcher->directories());

    QString dir = this->watch_dir;
    this->watch_dir.clear();
    this->watch_last = QJsonObject();
    this->ui->button_stop_watch->setEnabled(false);
    if (remove_package_dir(dir))
        this->ui->label_watch->setText("Stopped watching, folder deleted");
    else
        this->ui->label_watch->setText("Stopped watching, could not delete " + QDir::toNativeSeparators(dir));
}

void JsonDialog::rewatch()
{
    //files replaced by rename drop out of the watcher, new event files appear -> add them again
    QStringList dirs = { this->watch_dir, QDir(this->watch_dir).filePath("events") };
    QStringList files = { QDir(this->watch_dir).filePath("map.json") };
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

void JsonDialog::check_watched_files()
{
    if (this->watch_dir.isEmpty()) return;
    this->watch_timer->stop();
    this->rewatch();

    QString time = QTime::currentTime().toString("HH:mm:ss");
    QJsonObject current;
    QString error = read_package(this->watch_dir, &current);
    if (!error.isEmpty())
    {
        //probably still being written, wait for the next change
        this->ui->label_watch->setText(time + " " + error + " - waiting for next change");
        return;
    }
    if (current == this->watch_last) return; //only formatting changed

    error = this->importer(current);
    this->watch_last = current; //do not retry the same content
    if (!error.isEmpty())
    {
        this->ui->label_watch->setText(time + " Import failed: " + error);
        return;
    }

    //show the new state and give the AI fresh images (the json files stay untouched)
    if (this->source)
    {
        this->obj = this->source();
        this->update_text();
    }
    QString status = time + " Imported";
    QString export_error = this->package_exporter ? this->package_exporter(this->watch_dir) : QString();
    if (!export_error.isEmpty()) status += " (refreshing images failed: " + export_error + ")";
    this->ui->label_watch->setText(status);
}

bool JsonDialog::parse(QJsonObject *result)
{
    QByteArray json = this->ui->edit->toPlainText().toUtf8();
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError)
    {
        //show line and column of the error
        int line = json.left(err.offset).count('\n') + 1;
        int column = err.offset - json.left(err.offset).lastIndexOf('\n');
        QMessageBox::critical(this, "Invalid JSON", QString("%1\nLine %2, column %3").arg(err.errorString()).arg(line).arg(column));
        return false;
    }
    if (!doc.isObject())
    {
        QMessageBox::critical(this, "Invalid JSON", "The JSON has to be an object ({ ... }).");
        return false;
    }
    *result = doc.object();
    return true;
}

void JsonDialog::on_button_import_clicked()
{
    QJsonObject imported;
    if (!this->parse(&imported)) return;

    QString error;
    imported = map_from_readable(imported, &error);
    if (!error.isEmpty())
    {
        QMessageBox::critical(this, "Import failed", error);
        return;
    }

    error = this->importer(imported);
    if (!error.isEmpty())
    {
        QMessageBox::critical(this, "Import failed", error);
        return;
    }

    QMessageBox::information(this, "Import", "Import successful.");
    this->close();
}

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
