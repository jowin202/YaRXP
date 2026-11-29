#ifndef JSONDIALOG_H
#define JSONDIALOG_H

#include <QDialog>
#include <QJsonObject>
#include <functional>

class QFileSystemWatcher;
class QTimer;

namespace Ui {
class JsonDialog;
}

/*
 * JsonDialog – shows a map (incl. events) as JSON and imports a modified version back.
 *
 * "Export for AI" writes the map into <AI folder>/<map id>/:
 *   map.json           map without events
 *   events/EV001.json  one file per event
 *   + images and text files from the package exporter (see AIExporter)
 * The folder is watched, every change is imported automatically. When watching
 * is stopped or the dialog is closed, the folder is deleted again.
 *
 * The importer callback gets the parsed object (with the tile rows already
 * converted back to the internal format) and returns an error message, or an
 * empty string on success.
 */
class JsonDialog : public QDialog
{
    Q_OBJECT
public:
    typedef std::function<QString(QJsonObject)> Importer;
    //writes the additional files (images, README, ...) into dir, returns an error message
    typedef std::function<QString(QString dir)> PackageExporter;
    typedef std::function<QJsonObject()> Source;

    JsonDialog(QJsonObject obj, Importer importer, QWidget *parent = nullptr);
    ~JsonDialog();

    //enables "Export for AI", map_id is the name of the package folder
    void set_package_exporter(int map_id, PackageExporter exporter);
    //returns the current state (used to refresh the text after automatic imports)
    void set_source(Source source);

    //map helpers: "@data" with flat "values" <-> "layers" with one string per row
    static QJsonObject map_to_readable(QJsonObject map);
    static QJsonObject map_from_readable(QJsonObject map, QString *error);

    //fills missing fields of an event/page with defaults, so hand written (AI) json works
    static QJsonObject normalize_page(QJsonObject page);
    static QJsonObject normalize_event(QJsonObject event);

protected:
    void closeEvent(QCloseEvent *event) override;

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
    void on_button_stop_watch_clicked();
    void on_button_ai_folder_clicked();
    void check_watched_files();

private:
    bool parse(QJsonObject *result);
    QJsonObject generate_object(); //map as shown, depending on the options
    QByteArray generate_json();

    //package folder
    QString choose_base_dir();
    QString write_package(QString dir); //returns an error message
    void start_watching(QString dir);
    void stop_watching(bool import_pending); //also deletes the package folder
    void rewatch();
    static bool remove_package_dir(QString dir);

    Ui::JsonDialog *ui;
    QJsonObject obj;
    Importer importer;
    PackageExporter package_exporter;
    Source source;
    int package_map_id = 0;

    //watch mode
    QFileSystemWatcher *watcher = nullptr;
    QTimer *watch_timer = nullptr;
    QString watch_dir;
    QJsonObject watch_last; //last seen/imported content of the folder (internal format)
};

#endif // JSONDIALOG_H
