#ifndef WEBPLAN_H
#define WEBPLAN_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QByteArray>
#include <QDateTime>
#include <QRegularExpression>
#include <functional>

class RPGDB;

/*
 * Web export of Essentials Web (essential-port), the parts that need no browser:
 *
 *   WebEngine   the compiled browser engine (index.html, assets/), from the Qt resource
 *               :/web/engine (PBS/web/update_engine.sh) or from a folder (engine/dist of essential-port)
 *   WebPlan     the file list of the web version, same rules as planWebFiles() in
 *               essential-port/engine/cli/tasks.ts: editor files are left out, MIDI tracks
 *               without an OGG/MP3 next to them are replaced by a rendered version
 *               (plus one transposed version for every pitch the game uses)
 *   MidiRenderer  MIDI -> WAV with fluidsynth and the SoundFont, WAV -> MP3/OGG with ffmpeg
 */

struct WebEngine
{
    //folder with index.html and assets/, empty = built-in engine (Qt resource)
    explicit WebEngine(QString folder = QString());

    bool valid() const;
    QString version() const; //"c660304 2026-12-19" or "folder ..."
    QStringList files() const; //relative paths, e.g. "index.html", "assets/index-xyz.js"
    QByteArray read(QString rel) const;
    //index.html with the start language of the game (<meta name="essentials-lang">, lang "" = English)
    //and a link to the icon of the game, copied next to it as favicon.ico/.png/.svg
    //(icon_ext = "ico", "png", "svg" or "" without an icon)
    QByteArray index_html(QString lang, QString icon_ext = QString()) const;

    static QString builtin_version();

private:
    QString root;
};

/*
 * Files of the game folder that are left out of every export, on top of the fixed rules:
 * one pattern per line in ".pkmn2webignore" (simplified .gitignore syntax, e.g. "Anleitung/"
 * or "*.pdf"; "#" starts a comment). Same as ignoreRules() in essential-port/engine/cli/tasks.ts.
 */
struct WebIgnore
{
    explicit WebIgnore(QString project_dir = QString());
    bool empty() const { return rules.isEmpty(); }
    bool matches(QString rel) const;

    //one pattern as a regular expression
    static QString pattern_regex(QString pattern);

private:
    QList<QRegularExpression> rules;
};

struct WebFile
{
    QString rel;           //path in the web version, relative to game/ (see web_name())
    QString source;        //absolute path of the file in the project (for MIDI: the .mid)
    bool midi = false;     //rendered from source
    int key_shift = 0;     //semitones (MIDI only)
};

struct MidiSettings
{
    QString fluidsynth;    //program, "" = search in PATH and default_program_dirs()
    QString ffmpeg;        //program, "" = search in PATH and default_program_dirs()
    QString soundfont;     //.sf2, "" = from the project (mkxp.json "midiSoundFont" or any .sf2 in the main folder),
                           //otherwise from default_soundfonts()
};

class MidiRenderer
{
public:
    MidiRenderer(MidiSettings settings, QString project_dir);

    //program paths that were found, "" if missing
    QString fluidsynth() const { return fluidsynth_path; }
    QString ffmpeg() const { return ffmpeg_path; }
    QString soundfont() const { return soundfont_path; }
    QString extension() const { return ext; } //".mp3", ".ogg" or "" without a usable ffmpeg encoder
    bool ready() const { return !fluidsynth_path.isEmpty() && !ext.isEmpty() && !soundfont_path.isEmpty(); }
    //why MIDI cannot be converted ("" if ready)
    QString problem() const;

    //returns the finished file in the cache, renders it if needed; "" on failure (error in last_error)
    QString render(QString mid_path, int key_shift);
    bool is_cached(QString mid_path, int key_shift) const;
    QString last_error;

    static QString cache_dir();
    //where fluidsynth/ffmpeg and SoundFonts are usually installed on this operating system
    //(searched after the PATH and after the project folder)
    static QStringList default_program_dirs(QString program);
    static QStringList default_soundfonts();
    //command line that installs fluidsynth and ffmpeg on this operating system
    static QString install_hint();
    //same formula as mkxp-z: RPG Maker pitch -> semitones
    static int key_shift(int pitch);

private:
    QString cache_file(QString mid_path, int key_shift) const;

    QString fluidsynth_path, ffmpeg_path, soundfont_path;
    QString ext;
    QStringList encoder_args;
};

class WebPlan
{
public:
    //scans the project folder; MIDI files are only planned as rendered when midi.ready()
    WebPlan(RPGDB *db, const MidiRenderer &midi);

    QList<WebFile> files;
    int midi_count = 0;        //MIDI tracks without OGG/MP3 (converted or silent)
    int midi_variants = 0;     //transposed versions
    int ignored_count = 0;     //files left out by .pkmn2webignore

    //case-insensitive lookup of a path in the web version, nullptr if missing
    const WebFile *find(QString rel) const;
    QStringList list() const;

    //what is never part of the web version: Windows programs, editor files, backups, hidden
    //files and folders, documents in the main folder, helper files of the Essentials kit
    //and the icon of the game (it becomes the favicon, see web_icon())
    static bool skipped(QString rel);
    //the icon of the game for the browser tab: icon.ico, icon.png or icon.svg in the
    //main folder (absolute path), "" if there is none
    static QString web_icon(QString project_dir);
    //name of a project file in the web version, the same as the copy gets on disk
    static QString web_name(QString rel);
    //all files of the project, relative and with forward slashes
    static QStringList project_files(QString project_dir);

private:
    //MIDI path relative to the project -> transpositions the game uses (pitch != 100)
    QMap<QString, QSet<int>> used_midi_shifts(RPGDB *db, const QStringList &all);
    QHash<QString, int> index; //lower case rel -> position in files
};

#endif // WEBPLAN_H
