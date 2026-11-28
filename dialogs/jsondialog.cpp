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

JsonDialog::JsonDialog(Kind kind, QJsonObject obj, Importer importer, QWidget *parent)
    : QDialog(parent), ui(new Ui::JsonDialog), kind(kind), obj(obj), importer(importer)
{
    ui->setupUi(this);

    this->setWindowTitle(kind == MAP ? "YaRXP - Map JSON" : "YaRXP - Event JSON");
    this->ui->button_import->setText(kind == MAP ? "Import into Map" : "Import into Event");
    this->ui->edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    //tile options only make sense for maps
    this->ui->check_tiles->setVisible(kind == MAP);
    this->ui->check_rows->setVisible(kind == MAP);
    this->ui->button_ai_package->setVisible(false); //see set_package_exporter

    connect(this->ui->check_tiles, &QCheckBox::toggled, this, &JsonDialog::update_text);
    connect(this->ui->check_rows, &QCheckBox::toggled, this, &JsonDialog::update_text);
    connect(this->ui->check_compact, &QCheckBox::toggled, this, &JsonDialog::update_text);

    this->update_text();
}

JsonDialog::~JsonDialog()
{
    delete ui;
}

void JsonDialog::set_package_exporter(PackageExporter exporter)
{
    this->package_exporter = exporter;
    this->ui->button_ai_package->setVisible(exporter != nullptr);
}

QByteArray JsonDialog::generate_json()
{
    QJsonObject out = this->obj;
    if (this->kind == MAP)
    {
        if (!this->ui->check_tiles->isChecked())
            out.remove("@data");
        else if (this->ui->check_rows->isChecked())
            out = map_to_readable(out);
    }

    QJsonDocument::JsonFormat format = this->ui->check_compact->isChecked() ? QJsonDocument::Compact : QJsonDocument::Indented;
    return QJsonDocument(out).toJson(format);
}

void JsonDialog::update_text()
{
    this->ui->check_rows->setEnabled(this->ui->check_tiles->isChecked());
    QByteArray json = this->generate_json();
    this->ui->edit->setPlainText(QString::fromUtf8(json));

    QString info = QString("%1 characters. ").arg(json.size());
    if (this->kind == MAP)
        info += "Import merges: keys contained in the JSON replace the ones of the map, missing keys stay unchanged. "
                "Can be undone with Undo.";
    else
        info += "Import replaces name and pages of the event (id and position are kept). "
                "Click Ok/Apply in the event dialog afterwards to save it.";
    this->ui->label_info->setText(info);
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

void JsonDialog::on_button_ai_package_clicked()
{
    if (!this->package_exporter) return;

    QSettings settings;
    QString dir = settings.value("ai_package_dir", QDir::homePath()).toString();
    dir = QFileDialog::getExistingDirectory(this, "Save AI Package to (empty) Folder", dir);
    if (dir.isEmpty()) return;

    //generated from the map, not from the text field (which might contain an unsaved AI answer)
    QString error = this->package_exporter(dir, this->generate_json());
    if (!error.isEmpty())
    {
        QMessageBox::critical(this, "AI Package", error);
        return;
    }
    settings.setValue("ai_package_dir", dir);
    QMessageBox::information(this, "AI Package",
        "Saved to " + QDir::toNativeSeparators(dir) + "\n\n"
        "Give the AI all files of this folder (README.md explains them) and tell it what to change. "
        "Import the answer with \"Paste from Clipboard\" or \"Load from File\" and \"Import into Map\".");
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

    if (this->kind == MAP)
    {
        QString error;
        imported = map_from_readable(imported, &error);
        if (!error.isEmpty())
        {
            QMessageBox::critical(this, "Import failed", error);
            return;
        }
    }

    QString error = this->importer(imported);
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
