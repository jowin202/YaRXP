#include "essentialsmapfiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QRegularExpression>

#include "RXIO2/fileopener.h"
#include "RXIO2/parser.h"
#include "RXIO2/writer.h"
#include "RXIO2/rxexception.h"

//##################################################################################
//## POKEMON ESSENTIALS ONLY: the whole file, like everything in the PBS folder.
//## Pokemon Essentials is not a part of RPG Maker XP. See essentialsmapfiles.h
//##################################################################################

static const QByteArray BOM = QByteArray::fromHex("EFBBBF");

//start and length of every field of a comma separated line, without the spaces around it.
//A field in quotes may contain commas
static QList<QPair<int,int>> csv_fields(const QString &text)
{
    QList<QPair<int,int>> fields;
    const int n = text.length();
    int i = 0;
    while (true)
    {
        int j = i;
        while (j < n && text.at(j).isSpace()) j++;
        if (j < n && text.at(j) == '"')
        {
            j++;
            while (j < n && text.at(j) != '"')
                j += (text.at(j) == '\\') ? 2 : 1;
        }
        while (j < n && text.at(j) != ',') j++;
        j = qMin(j, n);
        int start = i;
        int end = j;
        while (start < end && text.at(start).isSpace()) start++;
        while (end > start && text.at(end - 1).isSpace()) end--;
        fields.append(qMakePair(start, end - start));
        if (j >= n) break;
        i = j + 1;
    }
    return fields;
}

//N, S, E or W for the edge of a connection, empty for anything else (old files have numbers there)
static QString edge_of(const QString &text)
{
    bool number;
    text.toInt(&number);
    const QString edge = text.left(1).toUpper();
    return (!number && QString("NSEW").contains(edge) && !edge.isEmpty()) ? edge : QString();
}

static QString edge_name(const QString &edge)
{
    return edge == "N" ? "north" : edge == "S" ? "south" : edge == "E" ? "east" : "west";
}

EssentialsMapFiles::EssentialsMapFiles(const QString &project_dir, const QString &data_dir)
{
    const QString pbs_dir = FileOpener(project_dir, "PBS").get_existing_directory();
    if (!pbs_dir.isEmpty())
    {
        this->read(pbs_dir, {"map_connections*.txt", "connections.txt"}, CONNECTION_FILE);
        this->read(pbs_dir, {"metadata*.txt", "map_metadata*.txt"}, METADATA_FILE);
        this->read(pbs_dir, {"town_map*.txt", "townmap.txt"}, TOWN_MAP_FILE);
    }

    this->dat_path = FileOpener(data_dir, "map_connections.dat").get_existing_file();
    if (!this->dat_path.isEmpty())
    {
        try
        {
            Parser parser(&this->dat, this->dat_path, false, true);
            this->has_dat = this->dat.isArray();
            this->dat_original = this->dat;
        }
        catch (const RXException &) { } //not readable: it is left alone
    }
}

QByteArray EssentialsMapFiles::TextFile::content() const
{
    return (this->bom ? BOM : QByteArray()) + this->lines.join(QString()).toUtf8();
}

void EssentialsMapFiles::read(const QString &pbs_dir, const QStringList &names, int kind)
{
    const QFileInfoList files = QDir(pbs_dir).entryInfoList(names, QDir::Files, QDir::Name);
    for (const QFileInfo &info : files)
    {
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        TextFile text;
        text.path = info.absoluteFilePath();
        text.kind = kind;
        text.original = file.readAll();
        //QString leaves the byte order mark out
        text.bom = text.original.startsWith(BOM);
        const QString content = QString::fromUtf8(text.original);
        text.lines = QStringList(content);
        if (text.content() != text.original) continue; //not UTF-8: writing it would change more than the numbers
        text.lines.clear();
        int start = 0;
        while (start < content.length())
        {
            int end = content.indexOf('\n', start);
            end = end < 0 ? content.length() : end + 1;
            text.lines.append(content.mid(start, end - start));
            start = end;
        }
        this->texts.append(text);
    }
}

QString EssentialsMapFiles::line(const QString &line, int kind, const MapMove &move, int kinds,
                                 QList<MapReference> *found, const std::function<QString(int)> &map_name)
{
    //without the line end, a comment, and spaces (or the byte order mark) in front
    int end = line.length();
    while (end > 0 && (line.at(end - 1) == '\n' || line.at(end - 1) == '\r')) end--;
    const int comment = line.indexOf('#');
    if (comment >= 0 && comment < end) end = comment;
    int begin = 0;
    while (begin < end && (line.at(begin).isSpace() || line.at(begin) == QChar(0xFEFF))) begin++;

    //the numbers that get replaced: start in the line, length, new value
    struct Change { int start, length, value; };
    QList<Change> changes;
    auto number = [&](int offset, const QPair<int,int> &field, bool *ok) {
        return line.mid(offset + field.first, field.second).toInt(ok);
    };

    if (kind == CONNECTION_FILE)
    {
        //map, edge, offset, map, edge, offset
        const QList<QPair<int,int>> fields = csv_fields(line.mid(begin, end - begin));
        if (fields.count() < 6) return line;
        for (int side : {0, 3})
        {
            bool ok_map, ok_offset;
            const int map = number(begin, fields.at(side), &ok_map);
            const QString edge = edge_of(line.mid(begin + fields.at(side + 1).first, fields.at(side + 1).second));
            const int offset = number(begin, fields.at(side + 2), &ok_offset);
            if (!ok_map || !ok_offset || edge.isEmpty() || map != move.map_id) continue;
            const bool along_x = (edge == "N" || edge == "S");
            if (found != nullptr)
            {
                MapReference ref;
                ref.kind = MapReferences::CONNECTIONS;
                ref.axis = along_x ? MapReference::X : MapReference::Y;
                ref.pos = QPoint(offset, offset);
                bool ok_other;
                const int other = number(begin, fields.at(3 - side), &ok_other);
                ref.what = QString("Connection at the %1 edge to %2").arg(edge_name(edge))
                        .arg(ok_other ? QString("%1: %2").arg(other, 3, 10, QChar('0')).arg(map_name(other)) : QString("?"));
                found->append(ref);
            }
            else if (kinds & MapReferences::CONNECTIONS)
                changes.append({begin + fields.at(side + 2).first, fields.at(side + 2).second, offset + (along_x ? move.dx : move.dy)});
        }
    }
    else
    {
        //Home = map,x,y,direction   HealingSpot = map,x,y   Point = x,y,name,point of interest,map,x,y,switch
        static const QRegularExpression field("^(\\w+)\\s*=\\s*");
        const QRegularExpressionMatch match = field.match(line.mid(begin, end - begin));
        if (!match.hasMatch()) return line;
        const QString key = match.captured(1);
        int first; //the field with the map id, x and y follow
        if (kind == METADATA_FILE && (key == "Home" || key == "HealingSpot")) first = 0;
        else if (kind == TOWN_MAP_FILE && key == "Point") first = 4;
        else return line;

        const int value = begin + match.capturedLength(0);
        const QList<QPair<int,int>> fields = csv_fields(line.mid(value, end - value));
        if (fields.count() < first + 3) return line;
        bool ok_map, ok_x, ok_y;
        const int map = number(value, fields.at(first), &ok_map);
        const int x = number(value, fields.at(first + 1), &ok_x);
        const int y = number(value, fields.at(first + 2), &ok_y);
        if (!ok_map || !ok_x || !ok_y || map != move.map_id) return line;
        if (found != nullptr)
        {
            MapReference ref;
            ref.kind = MapReferences::PBS_POSITIONS;
            ref.pos = QPoint(x, y);
            if (key == "Point")
            {
                QString name = line.mid(value + fields.at(2).first, fields.at(2).second);
                if (name.length() >= 2 && name.startsWith('"') && name.endsWith('"')) name = name.mid(1, name.length() - 2);
                ref.what = "Fly target of " + name;
            }
            else
                ref.what = key;
            found->append(ref);
        }
        else if (kinds & MapReferences::PBS_POSITIONS)
        {
            changes.append({value + fields.at(first + 1).first, fields.at(first + 1).second, x + move.dx});
            changes.append({value + fields.at(first + 2).first, fields.at(first + 2).second, y + move.dy});
        }
    }

    //from the back: the positions in front stay valid
    QString result = line;
    for (int i = changes.count() - 1; i >= 0; i--)
        result.replace(changes.at(i).start, changes.at(i).length, QString::number(changes.at(i).value));
    return result;
}

void EssentialsMapFiles::move(const MapMove &move, int kinds)
{
    if (!move.moves() || !(kinds & MapReferences::PBS)) return;
    for (TextFile &text : this->texts)
        for (QString &line : text.lines)
            line = EssentialsMapFiles::line(line, text.kind, move, kinds, nullptr, {});

    if (!this->has_dat || !(kinds & MapReferences::CONNECTIONS)) return;
    QJsonArray connections = this->dat.array();
    for (int i = 0; i < connections.count(); i++)
    {
        QJsonArray connection = connections.at(i).toArray();
        if (connection.count() < 6) continue;
        for (int side : {0, 3})
        {
            const QString edge = connection.at(side + 1).isString() ? edge_of(connection.at(side + 1).toString()) : QString();
            if (edge.isEmpty() || connection.at(side).toInt() != move.map_id) continue;
            connection[side + 2] = connection.at(side + 2).toInt() + ((edge == "N" || edge == "S") ? move.dx : move.dy);
        }
        connections[i] = connection;
    }
    this->dat.setArray(connections);
}

QList<MapReference> EssentialsMapFiles::references(int map_id, const std::function<QString(int)> &map_name) const
{
    MapMove target;
    target.map_id = map_id;
    QList<MapReference> found;
    bool has_connection_file = false;
    for (const TextFile &text : this->texts)
    {
        has_connection_file = has_connection_file || text.kind == CONNECTION_FILE;
        for (int i = 0; i < text.lines.count(); i++)
        {
            const int before = found.count();
            EssentialsMapFiles::line(text.lines.at(i), text.kind, target, 0, &found, map_name);
            for (int j = before; j < found.count(); j++)
                found[j].where = QString("PBS/%1, line %2").arg(QFileInfo(text.path).fileName()).arg(i + 1);
        }
    }

    //the compiled connections only if there is no text file, they say the same
    if (this->has_dat && !has_connection_file)
    {
        const QJsonArray connections = this->dat.array();
        for (int i = 0; i < connections.count(); i++)
        {
            const QJsonArray connection = connections.at(i).toArray();
            if (connection.count() < 6) continue;
            for (int side : {0, 3})
            {
                const QString edge = connection.at(side + 1).isString() ? edge_of(connection.at(side + 1).toString()) : QString();
                if (edge.isEmpty() || connection.at(side).toInt() != map_id) continue;
                MapReference ref;
                ref.kind = MapReferences::CONNECTIONS;
                ref.axis = (edge == "N" || edge == "S") ? MapReference::X : MapReference::Y;
                ref.pos = QPoint(connection.at(side + 2).toInt(), connection.at(side + 2).toInt());
                const int other = connection.at(3 - side).toInt();
                ref.what = QString("Connection at the %1 edge to %2: %3").arg(edge_name(edge)).arg(other, 3, 10, QChar('0')).arg(map_name(other));
                ref.where = QString("Data/map_connections.dat, entry %1").arg(i + 1);
                found.append(ref);
            }
        }
    }
    return found;
}

void EssentialsMapFiles::save()
{
    auto write = [](const QString &path, const QByteArray &content) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
            throw RXException("Could not write " + path + ": " + file.errorString());
    };

    QList<TextFile*> written;
    try
    {
        //the text files first: Essentials compiles them again if they are newer than the compiled data
        for (TextFile &text : this->texts)
        {
            if (text.content() == text.original) continue;
            write(text.path, text.content());
            written.append(&text);
        }
        if (this->has_dat && this->dat != this->dat_original)
            Writer writer(&this->dat, this->dat_path, false, true);
    }
    catch (const RXException &e)
    {
        QStringList failed;
        for (TextFile *text : written)
        {
            try { write(text->path, text->original); }
            catch (const RXException &) { failed.append(QFileInfo(text->path).fileName()); }
        }
        if (failed.isEmpty()) throw;
        throw RXException(e.message() + "\n\nThese files could not be restored: " + failed.join(", "));
    }

    for (TextFile &text : this->texts)
        text.original = text.content();
    this->dat_original = this->dat;
}
