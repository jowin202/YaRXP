#include "webexporter.h"

#include "RXIO2/rpgdb.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

WebExporter::WebExporter(RPGDB *db, Options options) : db(db), opt(options)
{
}

void WebExporter::warn(QString message)
{
    this->warnings++;
    if (this->log) this->log("  ! " + message);
}

bool WebExporter::is_web_export(QString folder)
{
    QDir d(folder);
    return d.exists("index.html") && d.exists("assets") && (d.exists("game/files.json") || d.exists("game.zip"));
}

bool WebExporter::run()
{
    if (this->db->project_dir.isEmpty())
    {
        if (this->log) this->log("No project is open.");
        return false;
    }
    WebEngine engine(this->opt.engine_folder);
    if (!engine.valid())
    {
        if (this->log) this->log("The engine is missing (" + (this->opt.engine_folder.isEmpty() ? QString("built-in") : this->opt.engine_folder) + ").");
        return false;
    }
    if (!QDir().mkpath(this->opt.target))
    {
        if (this->log) this->log("Cannot create " + QDir::toNativeSeparators(this->opt.target));
        return false;
    }

    if (this->log) this->log("Engine: " + engine.version());
    if (!this->write_engine(engine)) return false;

    MidiRenderer midi(this->opt.midi, this->db->project_dir);
    WebPlan plan(this->db, midi);
    if (this->log)
    {
        this->log(QString("%1 files").arg(plan.files.count()));
        if (plan.midi_count && midi.ready())
            this->log(QString("%1 MIDI tracks are converted to %2 (%3 transposed versions), SoundFont %4")
                      .arg(plan.midi_count).arg(midi.extension().mid(1).toUpper()).arg(plan.midi_variants)
                      .arg(QFileInfo(midi.soundfont()).fileName()));
        else if (plan.midi_count)
            this->log(QString("%1 MIDI tracks stay silent in the browser: %2.").arg(plan.midi_count).arg(midi.problem()));
    }

    return this->opt.zip ? this->write_zip(plan, midi) : this->write_folder(plan, midi);
}

bool WebExporter::write_engine(const WebEngine &engine)
{
    QDir target(this->opt.target);
    QSet<QString> wanted;
    for (const QString &rel : engine.files())
    {
        QByteArray data = rel == "index.html" ? engine.index_html(this->opt.lang) : engine.read(rel);
        QString path = target.filePath(rel);
        wanted.insert(QDir::cleanPath(path));
        QFile old(path);
        if (old.open(QIODevice::ReadOnly) && old.readAll() == data) continue;
        old.close();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        {
            if (this->log) this->log("Cannot write " + QDir::toNativeSeparators(path));
            return false;
        }
    }
    //old engine builds (file names contain a hash)
    QDirIterator it(target.filePath("assets"), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        QString f = QDir::cleanPath(it.next());
        if (!wanted.contains(f)) QFile::remove(f);
    }
    return true;
}

QString WebExporter::source_of(const WebFile &f, MidiRenderer &midi, QString &rel)
{
    rel = f.rel;
    if (!f.midi) return f.source;
    QString out = midi.render(f.source, f.key_shift);
    if (!out.isEmpty()) return out;
    this->warn("MIDI conversion failed: " + QFileInfo(f.source).fileName() + " (" + midi.last_error + ")");
    //a MIDI that could not be converted stays in the list as .mid (silent in the browser)
    if (f.key_shift) return QString();
    rel = WebPlan::web_name(QDir(this->db->project_dir).relativeFilePath(f.source));
    return f.source;
}

bool WebExporter::copy_if_changed(QString from, QString to)
{
    QFileInfo a(from), b(to);
    if (b.exists() && a.size() == b.size() && a.lastModified() == b.lastModified())
        return true;
    QDir().mkpath(b.absolutePath());
    QFile::remove(to);
    if (!QFile::copy(from, to)) return false;
    QFile copy(to);
    if (copy.open(QIODevice::ReadWrite))
        copy.setFileTime(a.lastModified(), QFileDevice::FileModificationTime);
    this->files_written++;
    return true;
}

bool WebExporter::write_folder(const WebPlan &plan, MidiRenderer &midi)
{
    QDir target(this->opt.target);
    QFile::remove(target.filePath("game.zip"));
    QString game = target.filePath("game");
    //only a game/ folder of an earlier export is cleaned up
    bool own_folder = !QDir(game).exists() || QFile::exists(game + "/files.json");
    QSet<QString> wanted;
    QJsonArray list;
    int done = 0;
    for (const WebFile &f : plan.files)
    {
        if (this->progress) this->progress(done++, plan.files.count());
        if (f.midi && this->log && !midi.is_cached(f.source, f.key_shift))
            this->log("Converting music: " + f.rel);
        QString rel;
        QString from = this->source_of(f, midi, rel);
        if (from.isEmpty()) continue;
        QString to = QDir::cleanPath(game + "/" + rel);
        if (!this->copy_if_changed(from, to))
        {
            this->warn("Cannot copy " + rel);
            continue;
        }
        wanted.insert(to.normalized(QString::NormalizationForm_C));
        list.append(rel);
        this->bytes += QFileInfo(to).size();
    }
    QString files_json = QDir::cleanPath(game + "/files.json");
    wanted.insert(files_json.normalized(QString::NormalizationForm_C));

    //files that are no longer part of the game
    QDirIterator it(game, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    QStringList remove;
    while (own_folder && it.hasNext())
    {
        QString f = QDir::cleanPath(it.next());
        //compared in one Unicode form: QDirIterator and the plan can differ on macOS
        if (!wanted.contains(f.normalized(QString::NormalizationForm_C))) remove.append(f);
    }
    for (const QString &f : remove) QFile::remove(f);
    QDirIterator dirs(game, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    QStringList all_dirs;
    while (own_folder && dirs.hasNext()) all_dirs.append(dirs.next());
    std::sort(all_dirs.begin(), all_dirs.end(), [](const QString &a, const QString &b) { return a.length() > b.length(); });
    for (const QString &d : all_dirs) QDir().rmdir(d); //only empty ones

    QSaveFile f(files_json);
    QByteArray json = QJsonDocument(list).toJson(QJsonDocument::Compact);
    if (!f.open(QIODevice::WriteOnly) || f.write(json) != json.size() || !f.commit())
    {
        if (this->log) this->log("Cannot write " + QDir::toNativeSeparators(files_json));
        return false;
    }
    if (this->progress) this->progress(plan.files.count(), plan.files.count());
    if (this->log)
        this->log(QString("%1 files (%2 MB), %3 copied, %4 removed -> %5")
                  .arg(list.count()).arg(this->bytes / 1e6, 0, 'f', 1).arg(this->files_written).arg(remove.count())
                  .arg(QDir::toNativeSeparators(game)));
    return true;
}

// ------------------------------------------------------------------ ZIP (stored, no compression)

namespace {

quint32 crc32(const QByteArray &data)
{
    static quint32 table[256];
    static bool init = false;
    if (!init)
    {
        for (quint32 i = 0; i < 256; i++)
        {
            quint32 c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    quint32 c = 0xffffffffu;
    for (char ch : data) c = table[(c ^ quint8(ch)) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

void le16(QByteArray &b, quint16 v) { b.append(char(v & 0xff)); b.append(char(v >> 8)); }
void le32(QByteArray &b, quint32 v) { le16(b, v & 0xffff); le16(b, v >> 16); }

} // namespace

bool WebExporter::write_zip(const WebPlan &plan, MidiRenderer &midi)
{
    QDir target(this->opt.target);
    QString zip_path = target.filePath("game.zip");
    QSaveFile zip(zip_path);
    if (!zip.open(QIODevice::WriteOnly))
    {
        if (this->log) this->log("Cannot write " + QDir::toNativeSeparators(zip_path));
        return false;
    }

    QDateTime now = QDateTime::currentDateTime();
    quint16 dos_time = (now.time().hour() << 11) | (now.time().minute() << 5) | (now.time().second() / 2);
    quint16 dos_date = ((now.date().year() - 1980) << 9) | (now.date().month() << 5) | now.date().day();

    QByteArray central;
    quint64 offset = 0;
    int count = 0, done = 0;
    for (const WebFile &f : plan.files)
    {
        if (this->progress) this->progress(done++, plan.files.count());
        if (f.midi && this->log && !midi.is_cached(f.source, f.key_shift))
            this->log("Converting music: " + f.rel);
        QString rel;
        QString from = this->source_of(f, midi, rel);
        if (from.isEmpty()) continue;
        QFile in(from);
        if (!in.open(QIODevice::ReadOnly))
        {
            this->warn("Cannot read " + rel);
            continue;
        }
        QByteArray data = in.readAll();
        QByteArray name = rel.toUtf8();
        quint32 crc = crc32(data);
        if (offset + data.size() + name.size() + 30 > 0xffffffffull)
        {
            if (this->log) this->log("The game is larger than 4 GB, too large for a ZIP without ZIP64. Export as a folder.");
            zip.cancelWriting();
            return false;
        }

        QByteArray header;
        le32(header, 0x04034b50);
        le16(header, 20); le16(header, 0x0800); le16(header, 0); //version, UTF-8 names, stored
        le16(header, dos_time); le16(header, dos_date);
        le32(header, crc); le32(header, data.size()); le32(header, data.size());
        le16(header, name.size()); le16(header, 0);
        header.append(name);

        le32(central, 0x02014b50);
        le16(central, 20); le16(central, 20); le16(central, 0x0800); le16(central, 0);
        le16(central, dos_time); le16(central, dos_date);
        le32(central, crc); le32(central, data.size()); le32(central, data.size());
        le16(central, name.size()); le16(central, 0); le16(central, 0); le16(central, 0); le16(central, 0);
        le32(central, 0); le32(central, quint32(offset));
        central.append(name);

        if (zip.write(header) != header.size() || zip.write(data) != data.size())
        {
            if (this->log) this->log("Cannot write " + QDir::toNativeSeparators(zip_path));
            zip.cancelWriting();
            return false;
        }
        offset += header.size() + data.size();
        this->bytes += data.size();
        count++;
    }
    if (count > 0xffff)
    {
        if (this->log) this->log("More than 65535 files, too many for a ZIP without ZIP64. Export as a folder.");
        zip.cancelWriting();
        return false;
    }
    QByteArray end;
    le32(end, 0x06054b50);
    le16(end, 0); le16(end, 0); le16(end, count); le16(end, count);
    le32(end, central.size()); le32(end, quint32(offset));
    le16(end, 0);
    zip.write(central);
    zip.write(end);
    if (!zip.commit())
    {
        if (this->log) this->log("Cannot write " + QDir::toNativeSeparators(zip_path));
        return false;
    }
    //the folder variant is replaced by the ZIP
    if (QFile::exists(target.filePath("game/files.json")))
        QDir(target.filePath("game")).removeRecursively();
    this->files_written = count;
    if (this->progress) this->progress(plan.files.count(), plan.files.count());
    if (this->log)
        this->log(QString("%1 files (%2 MB) -> %3").arg(count).arg(this->bytes / 1e6, 0, 'f', 1).arg(QDir::toNativeSeparators(zip_path)));
    return true;
}
