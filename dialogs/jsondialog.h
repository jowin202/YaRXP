#ifndef JSONDIALOG_H
#define JSONDIALOG_H

#include <QDialog>
#include <QJsonObject>
#include <QHash>
#include <QSet>
#include <functional>

class QFileSystemWatcher;
class QTimer;
class QTreeWidgetItem;
class RPGDB;

namespace Ui {
class JsonDialog;
}

/*
 * JsonDialog – lets an AI edit maps as JSON files.
 *
 * The dialog shows the map tree of the project. Every checked map is exported into
 * <AI folder>/<map id>/:
 *   map.json           map without events
 *   events/EV001.json  one file per event
 *   + images and text files from the package exporter (see AIExporter)
 * The folder is watched, every change is imported automatically. When a map is
 * unchecked or the dialog is closed, pending changes are imported and the folder
 * is deleted again.
 *
 * Only one instance should exist (MainWindow keeps it in a QPointer).
 */
class JsonDialog : public QDialog
{
    Q_OBJECT
public:
    //current state of a map (internal format, incl. events)
    typedef std::function<QJsonObject(int map_id)> Source;
    //gets the parsed object (tile rows already converted back), returns an error message or ""
    typedef std::function<QString(int map_id, QJsonObject)> Importer;
    //writes the additional files (images, README, ...) into dir, returns an error message
    typedef std::function<QString(int map_id, QString dir)> PackageExporter;

    JsonDialog(RPGDB *db, Source source, Importer importer, PackageExporter exporter, QWidget *parent = nullptr);
    ~JsonDialog();

    //map helpers: "@data" with flat "values" <-> "layers" with one string per row
    static QJsonObject map_to_readable(QJsonObject map);
    static QJsonObject map_from_readable(QJsonObject map, QString *error);

    //fills missing fields of an event/page with defaults, so hand written (AI) json works
    static QJsonObject normalize_page(QJsonObject page);
    static QJsonObject normalize_event(QJsonObject event);

public slots:
    //rebuilds the map tree (maps may have been added, renamed or moved)
    void refresh_maps();
    //scrolls to and selects the given map
    void show_map(int map_id);
    //called before a map gets deleted: stops watching it without importing
    void forget_map(int map_id);

signals:
    //double click on a map
    void map_activated(int map_id);

protected:
    void closeEvent(QCloseEvent *event) override;
    bool event(QEvent *event) override;

private slots:
    void item_changed(QTreeWidgetItem *item, int column);
    void path_changed(const QString &path);
    void check_dirty();
    void on_button_ai_folder_clicked();
    void on_button_open_folder_clicked();
    void on_button_uncheck_all_clicked();
    void on_button_close_clicked();

private:
    struct Watch {
        QString dir;
        QJsonObject last; //last seen/imported content of the folder (internal format)
    };

    QJsonObject generate_object(int map_id); //map as written, depending on the options

    QString base_dir(bool ask_if_missing);
    QString choose_base_dir();
    void update_folder_label();
    QString write_package(int map_id, QString dir); //returns an error message
    bool start_watching(int map_id); //exports the map, returns false on failure
    void stop_watching(int map_id, bool import_pending); //also deletes the package folder
    void stop_all(bool import_pending);
    void check(int map_id);
    void rewatch(QString dir);
    static bool remove_package_dir(QString dir);

    void set_status(int map_id, QString text, bool error = false);
    void set_checked(int map_id, bool checked); //without triggering item_changed
    void update_summary();

    Ui::JsonDialog *ui;
    RPGDB *db;
    Source source;
    Importer importer;
    PackageExporter package_exporter;

    QHash<int, QTreeWidgetItem*> items;
    QHash<int, QString> status; //survives refresh_maps
    bool updating = false;
    bool busy = false; //inside item_changed (message boxes may activate the window again)
    bool refresh_pending = false;

    QFileSystemWatcher *watcher = nullptr;
    QTimer *watch_timer = nullptr;
    QHash<int, Watch> watches;
    QSet<int> dirty; //maps with changed files, checked when the timer fires
};

#endif // JSONDIALOG_H
