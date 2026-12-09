#include "pbsdocument.h"
#include "PBS/godot/pbsparser.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

QString PBSDocument::backup_dir;

static const char *SEPARATOR = "#-------------------------------\r\n";

QStringList PBSSection::values(QString key) const
{
    QStringList out;
    for (const PBSKeyValue &kv : fields)
        if (kv.first == key) out.append(kv.second);
    return out;
}

void PBSSection::set_values(QString key, QStringList new_values)
{
    int first = -1;
    for (int i = fields.count() - 1; i >= 0; i--)
        if (fields.at(i).first == key)
        {
            first = i;
            fields.removeAt(i);
        }
    if (first < 0) first = fields.count();
    for (int i = 0; i < new_values.count(); i++)
        fields.insert(first + i, PBSKeyValue(key, new_values.at(i)));
}

PBSDocument::PBSDocument(QString pbs_dir, PBSFileSchema schema) : pbs_dir(pbs_dir), file_schema(schema)
{
}

QStringList PBSDocument::files() const
{
    QStringList out;
    QDir dir(this->pbs_dir);
    for (const QString &f : dir.entryList({"*.txt"}, QDir::Files, QDir::Name))
    {
        QString stem = QFileInfo(f).completeBaseName();
        if (stem == this->base()) out.prepend(f);
        else if (stem.startsWith(this->base() + "_") && PBSParser::base_name(stem) == this->base()) out.append(f);
    }
    return out;
}

bool PBSDocument::exists() const
{
    return !this->files().isEmpty();
}

QStringList PBSDocument::split_csv(QString text)
{
    QStringList out;
    QString current;
    bool quoted = false, was_quoted = false;
    for (int i = 0; i < text.length(); i++)
    {
        QChar c = text.at(i);
        if (quoted)
        {
            if (c == '\\' && i + 1 < text.length()) current += text.at(++i);
            else if (c == '"') quoted = false;
            else current += c;
        }
        else if (c == '"' && current.trimmed().isEmpty())
        {
            quoted = true;
            was_quoted = true;
            current.clear();
        }
        else if (c == ',')
        {
            out.append(was_quoted ? current : current.trimmed());
            current.clear();
            was_quoted = false;
        }
        else current += c;
    }
    out.append(was_quoted ? current : current.trimmed());
    return out;
}

QString PBSDocument::quote_csv(QString value)
{
    if (!value.contains(',') && !value.contains('"')) return value;
    value.replace("\\", "\\\\").replace("\"", "\\\"");
    return "\"" + value + "\"";
}

int PBSDocument::find(QString id) const
{
    static const QRegularExpression number("^\\d+$");
    id = id.trimmed();
    bool numeric = number.match(id).hasMatch();
    for (int i = 0; i < this->sections.count(); i++)
    {
        QString other = this->sections.at(i).id.trimmed();
        if (other == id) return i;
        if (numeric && number.match(other).hasMatch() && other.toInt() == id.toInt()) return i;
        //"BULBASAUR, 1" == "BULBASAUR,1"
        if (split_csv(other) == split_csv(id)) return i;
    }
    return -1;
}

QStringList PBSDocument::ids() const
{
    QStringList out;
    for (const PBSSection &s : this->sections) out.append(s.id);
    return out;
}

bool PBSDocument::load(QString *error)
{
    static const QRegularExpression header("^\\[([^\\]]*)\\]\\s*(?:#\\s*(.*))?$");
    static const QRegularExpression keyval("^([A-Za-z_][\\w ]*?)\\s*=\\s*(.*)$");

    this->sections.clear();
    this->lines.clear();
    this->loaded_files = this->files();
    this->modified = false;

    for (const QString &name : this->loaded_files)
    {
        QFile file(QDir(this->pbs_dir).filePath(name));
        if (!file.open(QIODevice::ReadOnly))
        {
            if (error) *error = "Could not read PBS/" + name;
            return false;
        }
        QString text = QString::fromUtf8(file.readAll());
        file.close();
        if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);

        PBSSection *section = nullptr;
        for (const QString &raw : text.split(QRegularExpression("\\r?\\n")))
        {
            QString line = raw.trimmed();
            if (line.isEmpty() || line.startsWith('#')) continue;

            if (this->file_schema.kind == PBSFileSchema::LINES)
            {
                this->lines.append(line);
                continue;
            }

            QRegularExpressionMatch h = header.match(line);
            if (h.hasMatch())
            {
                PBSSection s;
                s.id = h.captured(1).trimmed();
                s.comment = h.captured(2).trimmed();
                s.source = name;
                this->sections.append(s);
                section = &this->sections.last();
                continue;
            }
            if (section == nullptr) continue; //text before the first section

            bool indented = raw.startsWith(' ') || raw.startsWith('\t');
            QRegularExpressionMatch kv = keyval.match(line);
            if (kv.hasMatch() && this->file_schema.kind != PBSFileSchema::SECTION_LINES)
            {
                QString key = kv.captured(1).trimmed();
                QString value = kv.captured(2).trimmed();
                if (this->file_schema.kind == PBSFileSchema::TRAINERS)
                {
                    if (key == "Pokemon")
                    {
                        section->pokemon.append(PBSPokemon{value, {}});
                        continue;
                    }
                    if (indented && !section->pokemon.isEmpty())
                    {
                        section->pokemon.last().fields.append(PBSKeyValue(key, value));
                        continue;
                    }
                }
                section->fields.append(PBSKeyValue(key, value));
                continue;
            }
            section->lines.append(line);
        }
    }
    return true;
}

void PBSDocument::backup()
{
    if (backup_dir.isEmpty())
        backup_dir = QDir(this->pbs_dir).filePath("yarxp_backup/" + QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
    QDir().mkpath(backup_dir);
    for (const QString &name : this->loaded_files)
    {
        QString target = QDir(backup_dir).filePath(name);
        if (!QFile::exists(target)) //keep the state before the first change of this session
            QFile::copy(QDir(this->pbs_dir).filePath(name), target);
    }
}

static void write_fields(QString &out, const QList<PBSKeyValue> &fields, const QList<PBSField> &schema, QString indent)
{
    QSet<QString> known;
    for (const PBSField &f : schema)
    {
        known.insert(f.key);
        for (const PBSKeyValue &kv : fields)
            if (kv.first == f.key && !kv.second.trimmed().isEmpty())
                out += indent + kv.first + " = " + kv.second.trimmed() + "\r\n";
    }
    for (const PBSKeyValue &kv : fields) //fields the schema does not know: keep them
        if (!known.contains(kv.first) && !kv.second.trimmed().isEmpty())
            out += indent + kv.first + " = " + kv.second.trimmed() + "\r\n";
}

bool PBSDocument::save(QString *error)
{
    this->backup();

    QString main_file = this->base() + ".txt";
    QStringList targets = this->loaded_files;
    if (!targets.contains(main_file)) targets.prepend(main_file);

    for (const QString &name : targets)
    {
        QString out = QString(QChar(0xFEFF)) + "# See the documentation on the wiki to learn how to edit this file.\r\n";
        if (this->file_schema.kind == PBSFileSchema::LINES)
        {
            if (name != main_file) continue;
            out += SEPARATOR;
            for (const QString &l : this->lines)
                if (!l.trimmed().isEmpty()) out += l.trimmed() + "\r\n";
        }
        else
        {
            for (const PBSSection &s : this->sections)
            {
                QString source = s.source.isEmpty() ? main_file : s.source;
                if (source != name) continue;
                out += SEPARATOR;
                out += "[" + s.id.trimmed() + "]";
                if (!s.comment.isEmpty()) out += "   # " + s.comment;
                out += "\r\n";
                write_fields(out, s.fields, this->file_schema.fields_for(s.id), "");
                for (const PBSPokemon &p : s.pokemon)
                {
                    out += "Pokemon = " + p.value.trimmed() + "\r\n";
                    write_fields(out, p.fields, this->file_schema.sub_fields, "    ");
                }
                for (const QString &l : s.lines)
                    if (!l.trimmed().isEmpty()) out += l.trimmed() + "\r\n";
            }
        }

        QSaveFile file(QDir(this->pbs_dir).filePath(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(out.toUtf8()) < 0 || !file.commit())
        {
            if (error) *error = "Could not write PBS/" + name;
            return false;
        }
    }
    this->loaded_files = this->files();
    this->modified = false;
    return true;
}
