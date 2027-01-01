#include "webplan.h"

#include "RXIO2/rpgdb.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <algorithm>

// ------------------------------------------------------------------ WebEngine

WebEngine::WebEngine(QString folder)
{
    this->root = folder.isEmpty() ? QString(":/web/engine") : QDir(folder).absolutePath();
}

bool WebEngine::valid() const
{
    return QFile::exists(root + "/index.html");
}

QString WebEngine::builtin_version()
{
    QFile f(":/web/engine/VERSION");
    if (!f.open(QIODevice::ReadOnly)) return "missing";
    return QString::fromUtf8(f.readAll()).trimmed();
}

QString WebEngine::version() const
{
    if (root.startsWith(":/")) return builtin_version();
    return "folder, built " + QFileInfo(root + "/index.html").lastModified().toString("yyyy-MM-dd hh:mm");
}

QStringList WebEngine::files() const
{
    QStringList list;
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        QString rel = QDir(root).relativeFilePath(it.next());
        if (rel != "VERSION") list.append(rel);
    }
    list.sort();
    return list;
}

QByteArray WebEngine::read(QString rel) const
{
    if (rel.contains("..")) return QByteArray();
    QFile f(root + "/" + rel);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}

//same as withGameLanguage() and withIcon() in essential-port/engine/cli/tasks.ts
QByteArray WebEngine::index_html(QString lang, QString icon_ext) const
{
    QString html = QString::fromUtf8(this->read("index.html"));
    if (!lang.isEmpty())
    {
        html.remove(QRegularExpression("\\s*<meta name=\"essentials-lang\"[^>]*>", QRegularExpression::CaseInsensitiveOption));
        html.replace(QRegularExpression("<head>", QRegularExpression::CaseInsensitiveOption),
                     "<head>\n    <meta name=\"essentials-lang\" content=\"" + lang + "\">");
    }
    html.remove(QRegularExpression("\\s*<link rel=\"icon\"[^>]*>", QRegularExpression::CaseInsensitiveOption));
    if (!icon_ext.isEmpty())
    {
        QString type = icon_ext == "svg" ? " type=\"image/svg+xml\"" : "";
        int head_end = html.indexOf("</head>", 0, Qt::CaseInsensitive);
        if (head_end >= 0)
            html.insert(head_end, "  <link rel=\"icon\" href=\"./favicon." + icon_ext + "\"" + type + ">\n  ");
    }
    return html.toUtf8();
}

// ------------------------------------------------------------------ MIDI files

namespace {

quint32 read_be(const QByteArray &b, int pos, int n)
{
    quint32 v = 0;
    for (int i = 0; i < n; i++) v = (v << 8) | quint8(b.at(pos + i));
    return v;
}

/*
 * Walks through a Standard MIDI File: transposes all notes except drums (channel 10)
 * by key_shift semitones (like mkxp-z) and returns the length in seconds, -1 if the
 * file cannot be read.
 */
double process_midi(QByteArray &data, int key_shift)
{
    if (data.size() < 14 || !data.startsWith("MThd")) return -1;
    int header_len = read_be(data, 4, 4);
    int tracks = read_be(data, 10, 2);
    int division = read_be(data, 12, 2);
    int pos = 8 + header_len;

    QList<QPair<quint64, quint32>> tempos; //tick -> microseconds per quarter note
    quint64 end_tick = 0;

    for (int t = 0; t < tracks && pos + 8 <= data.size(); t++)
    {
        if (data.mid(pos, 4) != "MTrk") return -1;
        int len = read_be(data, pos + 4, 4);
        int p = pos + 8;
        int end = qMin(p + len, int(data.size()));
        quint64 tick = 0;
        int status = 0;
        auto varlen = [&](int &q) {
            quint32 v = 0;
            for (int i = 0; i < 4 && q < end; i++)
            {
                quint8 c = data.at(q++);
                v = (v << 7) | (c & 0x7f);
                if (!(c & 0x80)) break;
            }
            return v;
        };
        while (p < end)
        {
            tick += varlen(p);
            if (p >= end) break;
            quint8 c = data.at(p);
            if (c == 0xff) //meta
            {
                if (p + 1 >= end) break;
                quint8 type = data.at(p + 1);
                p += 2;
                quint32 l = varlen(p);
                if (type == 0x51 && l == 3 && p + 3 <= end) tempos.append({tick, read_be(data, p, 3)});
                p += l;
                if (type == 0x2f) break; //end of track
                continue;
            }
            if (c == 0xf0 || c == 0xf7) //sysex
            {
                p++;
                p += varlen(p);
                continue;
            }
            if (c & 0x80) { status = c; p++; }
            if (!status) return -1;
            int kind = status & 0xf0;
            int channel = status & 0x0f;
            int n = (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
            if (p + n > end) break;
            if (key_shift && channel != 9 && (kind == 0x80 || kind == 0x90 || kind == 0xa0))
                data[p] = char(qBound(0, int(quint8(data.at(p))) + key_shift, 127));
            p += n;
        }
        end_tick = qMax(end_tick, tick);
        pos += 8 + len;
    }

    if (division & 0x8000) //SMPTE
    {
        int fps = 256 - ((division >> 8) & 0xff);
        int per_frame = division & 0xff;
        return fps && per_frame ? double(end_tick) / (fps * per_frame) : -1;
    }
    if (!division) return -1;
    std::stable_sort(tempos.begin(), tempos.end(), [](auto a, auto b) { return a.first < b.first; });
    double seconds = 0;
    quint64 last = 0;
    quint32 tempo = 500000;
    for (auto &e : tempos)
    {
        if (e.first >= end_tick) break;
        seconds += double(e.first - last) * tempo / division / 1e6;
        last = e.first;
        tempo = e.second;
    }
    seconds += double(end_tick - last) * tempo / division / 1e6;
    return seconds;
}

QString find_program(QString configured, QString name)
{
    if (!configured.isEmpty())
        return QFileInfo(configured).isExecutable() ? configured : QString();
    QString found = QStandardPaths::findExecutable(name);
    //apps started from the Finder or the start menu often do not see the PATH of the shell
    if (found.isEmpty())
        found = QStandardPaths::findExecutable(name, MidiRenderer::default_program_dirs(name));
    return found;
}

} // namespace

// ------------------------------------------------------------------ MidiRenderer

MidiRenderer::MidiRenderer(MidiSettings settings, QString project_dir)
{
    this->fluidsynth_path = find_program(settings.fluidsynth, "fluidsynth");
    this->ffmpeg_path = find_program(settings.ffmpeg, "ffmpeg");

    if (!this->ffmpeg_path.isEmpty())
    {
        static QHash<QString, QPair<QString, QStringList>> encoders; //ffmpeg -> (ext, args)
        if (!encoders.contains(this->ffmpeg_path))
        {
            QProcess p;
            p.start(this->ffmpeg_path, {"-hide_banner", "-encoders"});
            p.waitForFinished(15000);
            QString list = QString::fromUtf8(p.readAllStandardOutput());
            QPair<QString, QStringList> enc;
            if (list.contains("libmp3lame")) enc = {".mp3", {"-c:a", "libmp3lame", "-q:a", "4"}};
            else if (list.contains("libvorbis")) enc = {".ogg", {"-c:a", "libvorbis", "-q:a", "4"}};
            else if (list.contains("libopus")) enc = {".ogg", {"-c:a", "libopus", "-b:a", "96k"}};
            encoders.insert(this->ffmpeg_path, enc);
        }
        this->ext = encoders.value(this->ffmpeg_path).first;
        this->encoder_args = encoders.value(this->ffmpeg_path).second;
    }

    if (!settings.soundfont.isEmpty())
    {
        if (QFileInfo(settings.soundfont).isFile()) this->soundfont_path = settings.soundfont;
    }
    else if (!project_dir.isEmpty())
    {
        //mkxp.json "midiSoundFont", otherwise any *.sf2 in the main folder (like findSoundFont())
        QFile cfg(project_dir + "/mkxp.json");
        if (cfg.open(QIODevice::ReadOnly))
        {
            QString text = QString::fromUtf8(cfg.readAll()).remove(QRegularExpression("//[^\\n]*"));
            auto m = QRegularExpression("\"midiSoundFont\"\\s*:\\s*\"([^\"]+)\"").match(text);
            if (m.hasMatch() && QFileInfo(project_dir + "/" + m.captured(1)).isFile())
                this->soundfont_path = QDir(project_dir).absoluteFilePath(m.captured(1));
        }
        if (this->soundfont_path.isEmpty())
        {
            QStringList sf = QDir(project_dir).entryList({"*.sf2", "*.SF2"}, QDir::Files, QDir::Name);
            if (!sf.isEmpty()) this->soundfont_path = QDir(project_dir).absoluteFilePath(sf.first());
        }
    }
    //no SoundFont in the game: the usual places of the operating system
    if (settings.soundfont.isEmpty() && this->soundfont_path.isEmpty())
    {
        for (const QString &place : default_soundfonts())
        {
            QFileInfo fi(place);
            if (fi.isFile()) { this->soundfont_path = place; break; }
            if (fi.isDir())
            {
                QStringList sf = QDir(place).entryList({"*.sf2", "*.SF2"}, QDir::Files, QDir::Name);
                if (!sf.isEmpty()) { this->soundfont_path = QDir(place).absoluteFilePath(sf.first()); break; }
            }
        }
    }
}

QStringList MidiRenderer::default_program_dirs(QString program)
{
    QString home = QDir::homePath();
#if defined(Q_OS_WIN)
    QString local = qEnvironmentVariable("LOCALAPPDATA"), pf = qEnvironmentVariable("ProgramFiles", "C:/Program Files");
    QStringList dirs = {local + "/Microsoft/WinGet/Links",           //winget
                        "C:/ProgramData/chocolatey/bin",              //Chocolatey
                        home + "/scoop/shims"};                       //Scoop
    if (program == "fluidsynth")
        dirs += {pf + "/fluidsynth/bin", "C:/fluidsynth/bin", "C:/tools/fluidsynth/bin"};
    else
        dirs += {pf + "/ffmpeg/bin", "C:/ffmpeg/bin", "C:/tools/ffmpeg/bin"};
    return dirs;
#elif defined(Q_OS_MACOS)
    Q_UNUSED(program);
    return {"/opt/homebrew/bin",   //Homebrew (Apple Silicon)
            "/usr/local/bin",      //Homebrew (Intel), manual installs
            "/opt/local/bin",      //MacPorts
            home + "/.local/bin", "/usr/bin"};
#else
    Q_UNUSED(program);
    return {"/usr/bin", "/usr/local/bin", "/snap/bin", home + "/.local/bin",
            "/home/linuxbrew/.linuxbrew/bin"};
#endif
}

QStringList MidiRenderer::default_soundfonts()
{
    QString home = QDir::homePath();
#if defined(Q_OS_WIN)
    return {home + "/soundfonts", "C:/soundfonts", qEnvironmentVariable("ProgramFiles", "C:/Program Files") + "/fluidsynth/share/soundfonts"};
#elif defined(Q_OS_MACOS)
    return {home + "/Library/Audio/Sounds/Banks",   //where macOS apps keep SoundFonts
            "/Library/Audio/Sounds/Banks",
            "/opt/homebrew/share/soundfonts", "/usr/local/share/soundfonts", "/opt/local/share/sounds/sf2"};
#else
    return {"/usr/share/sounds/sf2/FluidR3_GM.sf2",   //Debian/Ubuntu: fluid-soundfont-gm
            "/usr/share/soundfonts/FluidR3_GM.sf2",   //Fedora, Arch
            "/usr/share/soundfonts/default.sf2",
            "/usr/share/sounds/sf2", "/usr/share/soundfonts", home + "/.local/share/soundfonts"};
#endif
}

QString MidiRenderer::install_hint()
{
#if defined(Q_OS_WIN)
    return "winget install FluidSynth.FluidSynth Gyan.FFmpeg";
#elif defined(Q_OS_MACOS)
    return "brew install fluid-synth ffmpeg";
#else
    return "sudo apt install fluidsynth fluid-soundfont-gm ffmpeg   (Fedora: sudo dnf install fluidsynth fluid-soundfont-gm ffmpeg)";
#endif
}

QString MidiRenderer::problem() const
{
    if (this->fluidsynth_path.isEmpty()) return "fluidsynth was not found";
    if (this->ffmpeg_path.isEmpty()) return "ffmpeg was not found";
    if (this->ext.isEmpty()) return "ffmpeg has no MP3/Vorbis/Opus encoder";
    if (this->soundfont_path.isEmpty()) return "no SoundFont (.sf2)";
    return QString();
}

int MidiRenderer::key_shift(int pitch)
{
    double v = pitch / 100.0;
    return qRound((v > 1 ? 14 : 24) * (v - 1));
}

QString MidiRenderer::cache_dir()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/web_midi";
}

QString MidiRenderer::cache_file(QString mid_path, int key_shift) const
{
    QFile f(mid_path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(f.readAll());
    hash.addData(QByteArray::number(QFileInfo(this->soundfont_path).size()));
    hash.addData(this->soundfont_path.toUtf8());
    if (key_shift) hash.addData("key" + QByteArray::number(key_shift));
    return cache_dir() + "/" + QString(hash.result().toHex().left(16)) + this->ext;
}

bool MidiRenderer::is_cached(QString mid_path, int key_shift) const
{
    if (!this->ready()) return false;
    QString out = cache_file(mid_path, key_shift);
    return !out.isEmpty() && QFileInfo(out).size() > 0;
}

QString MidiRenderer::render(QString mid_path, int key_shift)
{
    this->last_error.clear();
    if (!this->ready()) { this->last_error = this->problem(); return QString(); }
    QString out = cache_file(mid_path, key_shift);
    if (out.isEmpty()) { this->last_error = "cannot read " + mid_path; return QString(); }
    if (QFileInfo(out).size() > 0) return out;
    QDir().mkpath(cache_dir());

    QFile f(mid_path);
    if (!f.open(QIODevice::ReadOnly)) { this->last_error = "cannot read " + mid_path; return QString(); }
    QByteArray data = f.readAll();
    double seconds = process_midi(data, key_shift);
    if (seconds < 0) { this->last_error = "not a valid MIDI file"; return QString(); }

    QTemporaryDir tmp;
    QString mid = tmp.filePath("in.mid"), wav = tmp.filePath("out.wav");
    QFile m(mid);
    if (!m.open(QIODevice::WriteOnly) || m.write(data) != data.size()) { this->last_error = "cannot write a temporary file"; return QString(); }
    m.close();

    QProcess synth;
    synth.start(this->fluidsynth_path, {"-ni", "-q", "-g", "0.6", "-r", "44100", "-F", wav, this->soundfont_path, mid});
    if (!synth.waitForFinished(600000) || synth.exitCode() != 0 || !QFileInfo(wav).size())
    {
        this->last_error = "fluidsynth failed: " + QString::fromUtf8(synth.readAllStandardError()).trimmed();
        return QString();
    }

    //RPG Maker loops BGM, so the release tail at the end is kept short (like essential-port)
    QProcess enc;
    enc.start(this->ffmpeg_path, QStringList{"-hide_banner", "-loglevel", "error", "-y", "-i", wav,
                                             "-t", QString::number(seconds + 1, 'f', 3)} + this->encoder_args + QStringList{out + ".part" + this->ext});
    if (!enc.waitForFinished(600000) || enc.exitCode() != 0)
    {
        this->last_error = "ffmpeg failed: " + QString::fromUtf8(enc.readAllStandardError()).trimmed();
        QFile::remove(out + ".part" + this->ext);
        return QString();
    }
    QFile::remove(out);
    QFile::rename(out + ".part" + this->ext, out);
    return out;
}

// ------------------------------------------------------------------ WebPlan

bool WebPlan::skipped(QString rel)
{
    //SKIP in essential-port/engine/cli/tasks.ts
    static const QRegularExpression skip(
        "\\.(exe|dll|rxproj|url|lnk|bak|psd|xcf|sf2)$|(^|/)(\\.ds_store|thumbs\\.db|desktop\\.ini|\\.git/.*)$|^pbs/[^/]+ backup/",
        QRegularExpression::CaseInsensitiveOption);
    //NOT_GAME: hidden files and folders (.github, .gitignore, .env ...), Python caches, documents
    //in the main folder (README.md ...), the helper files of the Essentials kit (town map
    //generator, notes on animmaker/extendtext, mkxp-z settings) and the icon of the game
    static const QRegularExpression not_game(
        "(^|/)(\\.[^/]*|__pycache__)(/|$)|^[^/]+\\.md$|"
        "^(townmapgen\\.html|knownpoint\\.bmp|selpoint\\.bmp|animmaker\\.txt|extendtext\\.txt|mkxp\\.json|icon\\.(ico|png|svg))$",
        QRegularExpression::CaseInsensitiveOption);
    return skip.match(rel).hasMatch() || not_game.match(rel).hasMatch();
}

QString WebPlan::web_icon(QString project_dir)
{
    if (project_dir.isEmpty()) return QString();
    QDir dir(project_dir);
    const QStringList names = dir.entryList(QDir::Files);
    for (const QString &wanted : {QString("icon.ico"), QString("icon.png"), QString("icon.svg")})
        for (const QString &name : names)
            if (name.compare(wanted, Qt::CaseInsensitive) == 0) return dir.absoluteFilePath(name);
    return QString();
}

// ------------------------------------------------------------------ WebIgnore

//ignorePattern() in essential-port/engine/cli/tasks.ts
QString WebIgnore::pattern_regex(QString pattern)
{
    pattern.replace('\\', '/'); //"docker\" written on Windows
    bool folder = pattern.endsWith('/');
    while (pattern.endsWith('/')) pattern.chop(1);
    bool anchored = pattern.contains('/'); //like .gitignore: a slash ties the pattern to the game folder
    while (pattern.startsWith('/')) pattern.remove(0, 1);
    QString re;
    for (int i = 0; i < pattern.length(); i++)
    {
        QChar c = pattern.at(i);
        if (c == '*' && pattern.mid(i + 1, 1) == "*")
        {
            if (pattern.mid(i + 2, 1) == "/")
            {
                re += "(?:[^/]+/)*"; //"**/": any number of folders
                i += 2;
            }
            else
            {
                re += ".*";
                i += 1;
            }
        }
        else if (c == '*') re += "[^/]*";
        else if (c == '?') re += "[^/]";
        else re += QRegularExpression::escape(QString(c));
    }
    return QString(anchored ? "^" : "(?:^|/)") + re + (folder ? "/" : "(?:/|$)");
}

WebIgnore::WebIgnore(QString project_dir)
{
    QFile f(project_dir + "/.pkmn2webignore");
    if (project_dir.isEmpty() || !f.open(QIODevice::ReadOnly)) return;
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QRegularExpression("\\r?\\n"));
    for (const QString &raw : lines)
    {
        //names are compared in one Unicode form (macOS lists file names decomposed)
        QString line = raw.trimmed().normalized(QString::NormalizationForm_C);
        if (line.isEmpty() || line.startsWith('#')) continue;
        QRegularExpression re(pattern_regex(line), QRegularExpression::CaseInsensitiveOption);
        if (re.isValid()) this->rules.append(re);
    }
}

bool WebIgnore::matches(QString rel) const
{
    if (this->rules.isEmpty()) return false;
    rel = rel.normalized(QString::NormalizationForm_C);
    for (const QRegularExpression &re : this->rules)
        if (re.match(rel).hasMatch()) return true;
    return false;
}

// ------------------------------------------------------------------ WebPlan: the file list

QStringList WebPlan::project_files(QString project_dir)
{
    QStringList list;
    QDir root(project_dir);
    QDirIterator it(project_dir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        list.append(root.relativeFilePath(it.next()));
    list.sort();
    return list;
}

QString WebPlan::web_name(QString rel)
{
#ifdef Q_OS_DARWIN
    //Qt writes file names decomposed on macOS: files.json has to list the names exactly as they
    //are written, or a case and normalization sensitive web server (Linux) does not find them
    return rel.normalized(QString::NormalizationForm_D);
#else
    return rel;
#endif
}

static bool is_midi(const QString &f)
{
    return f.endsWith(".mid", Qt::CaseInsensitive) || f.endsWith(".midi", Qt::CaseInsensitive);
}

static QString without_ext(const QString &f)
{
    int dot = f.lastIndexOf('.');
    return dot > f.lastIndexOf('/') ? f.left(dot) : f;
}

WebPlan::WebPlan(RPGDB *db, const MidiRenderer &midi)
{
    QString dir = db->project_dir;
    QStringList all;
    QHash<QString, QString> real; //name in the web version -> name from QDirIterator
    WebIgnore ignore(dir);
    for (const QString &rel : project_files(dir))
    {
        if (skipped(rel)) continue;
        if (ignore.matches(rel))
        {
            this->ignored_count++;
            continue;
        }
        QString name = web_name(rel);
        all.append(name);
        real.insert(name, rel);
    }

    //MIDI tracks without OGG/MP3 next to them
    QSet<QString> lower;
    for (const QString &f : all) lower.insert(f.toLower());
    QSet<QString> convert;
    for (const QString &f : all)
    {
        if (!is_midi(f)) continue;
        QString base = without_ext(f).toLower();
        if (lower.contains(base + ".ogg") || lower.contains(base + ".mp3")) continue;
        this->midi_count++;
        if (midi.ready()) convert.insert(f);
    }

    for (const QString &rel : all)
    {
        WebFile wf;
        wf.source = dir + "/" + real.value(rel);
        if (convert.contains(rel))
        {
            wf.rel = without_ext(rel) + midi.extension();
            wf.midi = true;
        }
        else wf.rel = rel;
        this->files.append(wf);
    }

    if (!convert.isEmpty())
    {
        auto shifts = this->used_midi_shifts(db, all);
        for (auto it = shifts.constBegin(); it != shifts.constEnd(); ++it)
        {
            if (!convert.contains(it.key())) continue;
            QList<int> keys = it.value().values();
            std::sort(keys.begin(), keys.end());
            for (int k : keys)
            {
                WebFile wf;
                wf.source = dir + "/" + real.value(it.key());
                wf.rel = without_ext(it.key()) + ".key" + QString::number(k) + midi.extension();
                wf.midi = true;
                wf.key_shift = k;
                this->files.append(wf);
                this->midi_variants++;
            }
        }
    }

    for (int i = 0; i < this->files.count(); i++)
        this->index.insert(this->files.at(i).rel.normalized(QString::NormalizationForm_C).toLower(), i);
}

const WebFile *WebPlan::find(QString rel) const
{
    auto it = this->index.constFind(rel.normalized(QString::NormalizationForm_C).toLower());
    return it == this->index.constEnd() ? nullptr : &this->files.at(it.value());
}

QStringList WebPlan::list() const
{
    QStringList l;
    for (const WebFile &f : this->files) l.append(f.rel);
    return l;
}

//usedMidiShifts() in essential-port/engine/src/convert/midipitch.ts
QMap<QString, QSet<int>> WebPlan::used_midi_shifts(RPGDB *db, const QStringList &all)
{
    static const QStringList audio_ext = {".ogg", ".mp3", ".wav", ".m4a", ".opus", ".mid", ".midi"};
    QHash<QString, QString> exact;
    QHash<QString, QStringList> no_ext;
    for (const QString &f : all)
    {
        exact.insert(f.toLower(), f);
        no_ext[without_ext(f).toLower()].append(f);
    }
    auto resolve = [&](QString path) -> QString {
        QString n = path.toLower();
        if (exact.contains(n)) return exact.value(n);
        const QStringList cands = no_ext.value(n);
        for (const QString &e : audio_ext)
            for (const QString &c : cands)
                if (c.endsWith(e, Qt::CaseInsensitive)) return c;
        return QString();
    };

    QMap<QString, QSet<int>> out;
    auto add = [&](QString folder, QJsonObject ref) {
        QString name = ref.value("@name").toString();
        if (name.isEmpty()) return;
        int shift = MidiRenderer::key_shift(ref.value("@pitch").toInt(100));
        if (!shift) return;
        QString real = resolve("Audio/" + folder + "/" + name);
        if (real.isEmpty() || !is_midi(real)) return;
        out[real].insert(shift);
    };
    static const QRegularExpression call("pb(BGM|ME|BGS)Play\\(\\s*[\"']([^\"']+)[\"']\\s*,\\s*\\d+\\s*,\\s*(\\d+)");
    auto scan = [&](QJsonArray list) {
        for (const QJsonValue &v : list)
        {
            QJsonObject c = v.toObject();
            int code = c.value("@code").toInt();
            QJsonArray p = c.value("@parameters").toArray();
            if (code == 241 || code == 132) add("BGM", p.at(0).toObject());
            else if (code == 249 || code == 133) add("ME", p.at(0).toObject());
            else if (code == 245) add("BGS", p.at(0).toObject());
            else if (code == 355 || code == 655)
            {
                auto it = call.globalMatch(p.at(0).toString());
                while (it.hasNext())
                {
                    auto m = it.next();
                    QJsonObject ref;
                    ref.insert("@name", m.captured(2));
                    ref.insert("@pitch", m.captured(3).toInt());
                    add(m.captured(1), ref);
                }
            }
        }
    };

    for (const QString &key : db->get_mapinfos()->object().keys())
    {
        QJsonDocument *doc = db->get_mapfile_by_id(key.toInt());
        if (!doc) continue;
        QJsonObject map = doc->object();
        if (map.value("@autoplay_bgm").toBool()) add("BGM", map.value("@bgm").toObject());
        if (map.value("@autoplay_bgs").toBool()) add("BGS", map.value("@bgs").toObject());
        QJsonObject events = map.value("@events").toObject();
        for (const QString &e : events.keys())
            for (const QJsonValue &page : events.value(e).toObject().value("@pages").toArray())
                scan(page.toObject().value("@list").toArray());
    }
    for (const QJsonValue &ce : db->get_common_events())
        if (ce.isObject()) scan(ce.toObject().value("@list").toArray());
    add("BGM", db->get_system().value("@title_bgm").toObject());
    return out;
}
