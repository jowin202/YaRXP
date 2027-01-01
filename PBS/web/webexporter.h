#ifndef WEBEXPORTER_H
#define WEBEXPORTER_H

#include "webplan.h"

#include <functional>

class RPGDB;

/*
 * WebExporter – writes a web version like `pkmn2web export` / `pkmn2web itch`
 * (exportWeb() in essential-port/engine/cli/tasks.ts):
 *
 *   index.html, assets/     the engine (start language as <meta name="essentials-lang">)
 *   favicon.ico/.png/.svg   the icon of the game (icon.* in its main folder), linked in index.html
 *   game/                   the project files of the WebPlan, game/files.json lists them
 *   game.zip                instead of game/: everything in one ZIP (e.g. for itch.io); maps, scripts
 *                           and other data are compressed, images and music are stored as they are
 *
 * Only changed files are copied again, files that are no longer part of the game are
 * removed from game/ (watch mode re-exports on every change).
 */
class WebExporter
{
public:
    struct Options {
        QString target;
        bool zip = false;
        QString lang = "en"; //"en", "de"
        QString engine_folder; //"" = built-in engine
        MidiSettings midi;
    };

    WebExporter(RPGDB *db, Options options);

    std::function<void(QString)> log;
    std::function<void(int, int)> progress;

    bool run(); //false on a fatal error (message in log)
    int warning_count() const { return warnings; }
    int file_count() const { return files_written; }
    qint64 byte_count() const { return bytes; }

    //a folder written by an earlier web export (index.html + assets/ + game/ or game.zip)
    static bool is_web_export(QString folder);

private:
    bool write_engine(const WebEngine &engine);
    bool write_folder(const WebPlan &plan, MidiRenderer &midi);
    bool write_zip(const WebPlan &plan, MidiRenderer &midi);
    //the file to copy for an entry of the plan, renders MIDI; "" if it cannot be provided
    QString source_of(const WebFile &f, MidiRenderer &midi, QString &rel);
    bool copy_if_changed(QString from, QString to);
    void warn(QString message);

    RPGDB *db;
    Options opt;
    int warnings = 0;
    int files_written = 0;
    qint64 bytes = 0;
};

#endif // WEBEXPORTER_H
