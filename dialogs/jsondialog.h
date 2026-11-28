#ifndef JSONDIALOG_H
#define JSONDIALOG_H

#include <QDialog>
#include <QJsonObject>
#include <functional>

namespace Ui {
class JsonDialog;
}

/*
 * JsonDialog – shows a map or an event as JSON (e.g. to hand it to an AI)
 * and imports a modified version back.
 *
 * The importer callback gets the parsed object (for maps with the tile rows
 * already converted back to the internal format) and returns an error
 * message, or an empty string on success.
 */
class JsonDialog : public QDialog
{
    Q_OBJECT
public:
    enum Kind { MAP, EVENT };
    typedef std::function<QString(QJsonObject)> Importer;
    typedef std::function<QString(QString dir, QByteArray map_json)> PackageExporter;

    JsonDialog(Kind kind, QJsonObject obj, Importer importer, QWidget *parent = nullptr);
    ~JsonDialog();

    //enables the "Save AI Package" button (maps only)
    void set_package_exporter(PackageExporter exporter);

    //map helpers: "@data" with flat "values" <-> "layers" with one string per row
    static QJsonObject map_to_readable(QJsonObject map);
    static QJsonObject map_from_readable(QJsonObject map, QString *error);

    //fills missing fields of an event/page with defaults, so hand written (AI) json works
    static QJsonObject normalize_page(QJsonObject page);
    static QJsonObject normalize_event(QJsonObject event);

private slots:
    void update_text();
    void on_button_copy_clicked();
    void on_button_paste_clicked();
    void on_button_save_clicked();
    void on_button_load_clicked();
    void on_button_reset_clicked();
    void on_button_import_clicked();
    void on_button_close_clicked();
    void on_button_ai_package_clicked();

private:
    bool parse(QJsonObject *result);
    QByteArray generate_json();

    Ui::JsonDialog *ui;
    Kind kind;
    QJsonObject obj;
    Importer importer;
    PackageExporter package_exporter;
};

#endif // JSONDIALOG_H
