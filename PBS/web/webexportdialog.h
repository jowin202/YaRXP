#ifndef WEBEXPORTDIALOG_H
#define WEBEXPORTDIALOG_H

#include <QDialog>
#include <QHash>
#include <QDateTime>

#include "webplan.h"

class RPGDB;
class WebServer;
class QLineEdit;
class QTimer;

namespace Ui {
class WebExportDialog;
}

/*
 * PBS Editor -> Web Export: Essentials Web (essential-port) inside YaRXP.
 * Export as a folder or ZIP, MIDI conversion settings, a local test server
 * and a watch mode that reloads the browser (and re-exports) when the project changes.
 */
class WebExportDialog : public QDialog
{
    Q_OBJECT

public:
    explicit WebExportDialog(RPGDB *db, QWidget *parent = nullptr);
    ~WebExportDialog();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QString settings_key(QString name);
    void save_settings();
    MidiSettings midi_settings();
    QString engine_folder();
    QString lang();
    void update_state();
    void update_midi_info();
    void log(QString message);
    bool do_export(bool quiet);
    void play(bool from_export);
    bool prepare_midi();
    void stop_server();
    void check_changes();
    QHash<QString, QPair<qint64, qint64>> fingerprint();
    void connect_browse(class QToolButton *button, QLineEdit *edit, bool folder, QString title);

    RPGDB *db;
    WebServer *server;
    QTimer *watch_timer;
    bool running = false;
    bool server_from_export = false;

    Ui::WebExportDialog *ui;

    QHash<QString, QPair<qint64, qint64>> last_state; //rel -> (size, mtime)
    bool change_pending = false;
};

#endif // WEBEXPORTDIALOG_H
