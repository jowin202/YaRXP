#include "pbsparser.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QMap>
#include <QSet>

//files of Essentials v21 that may be split into several parts (base + "_" + anything)
static const QStringList KNOWN_BASES = {
    "abilities", "battle_facility_lists", "berry_plants", "dungeon_parameters", "dungeon_tilesets",
    "encounters", "items", "map_connections", "map_metadata", "metadata", "moves", "phone",
    "pokemon", "pokemon_forms", "pokemon_metrics", "regional_dexes", "ribbons", "shadow_pokemon",
    "town_map", "trainer_types", "trainers", "types"
};

//free text: commas belong to the text
static const QSet<QString> TEXT_FIELDS = {
    "Name", "NamePlural", "PortionName", "PortionNamePlural", "Description", "Pokedex", "LoseText",
    "FormName", "Category", "Message", "RealName", "Title"
};

//always a list, even with one value
static const QSet<QString> LIST_FIELDS = {
    "Types", "Abilities", "HiddenAbilities", "Moves", "TutorMoves", "EggMoves", "EggGroups",
    "Evolutions", "Flags", "Offspring", "Weaknesses", "Resistances", "Immunities", "BaseStats",
    "EVs", "IV", "EV", "Items"
};

//may occur several times in a section: collected in a list
static const QSet<QString> REPEATED_FIELDS = { "Pokemon", "Point" };

QString PBSParser::base_name(QString stem)
{
    QString best;
    for (const QString &base : KNOWN_BASES)
        if ((stem == base || stem.startsWith(base + "_")) && base.length() > best.length())
            best = base;
    return best.isEmpty() ? stem : best;
}

QJsonValue PBSParser::scalar(QString s)
{
    static const QRegularExpression integer("^-?\\d+$");
    static const QRegularExpression decimal("^-?\\d+\\.\\d+$");
    s = s.trimmed();
    if (integer.match(s).hasMatch()) return QJsonValue(double(s.toLongLong()));
    if (decimal.match(s).hasMatch()) return QJsonValue(s.toDouble());
    if (s.compare("true", Qt::CaseInsensitive) == 0) return true;
    if (s.compare("false", Qt::CaseInsensitive) == 0) return false;
    return s;
}

static QJsonArray scalars(QString s)
{
    QJsonArray out;
    for (const QString &part : s.split(','))
        out.append(PBSParser::scalar(part));
    return out;
}

static QJsonValue field_value(QString key, QString value)
{
    if (TEXT_FIELDS.contains(key)) return value.trimmed();
    QJsonArray list = scalars(value);
    if (list.count() == 1 && !LIST_FIELDS.contains(key)) return list.at(0);
    return list;
}

//section id "002" -> "2", "BULBASAUR, 1" -> "BULBASAUR,1"
static QString id_key(const QJsonArray &id)
{
    QStringList parts;
    for (const QJsonValue &v : id)
        parts.append(v.isDouble() ? QString::number(qint64(v.toDouble())) : v.toVariant().toString());
    return parts.join(',');
}

static int default_density(QString type)
{
    if (type.startsWith("Land")) return 21;
    if (type.startsWith("Cave")) return 5;
    if (type.startsWith("Water")) return 2;
    return 0;
}

//encounters.txt: "Land,21" followed by indented "40,PIDGEY,11,14"
static QJsonObject encounter_types(const QJsonArray &lines)
{
    QJsonObject types;
    QString current;
    QJsonObject table;
    QJsonArray slot_list;
    auto flush = [&]() {
        if (current.isEmpty()) return;
        table.insert("slots", slot_list);
        types.insert(current, table);
    };
    for (const QJsonValue &lv : lines)
    {
        QJsonObject line = lv.toObject();
        QJsonArray v = line.value("values").toArray();
        if (v.isEmpty()) continue;
        if (!line.value("indent").toBool())
        {
            flush();
            current = v.at(0).toVariant().toString();
            table = QJsonObject();
            slot_list = QJsonArray();
            table.insert("density", v.count() > 1 ? v.at(1).toDouble() : default_density(current));
        }
        else if (!current.isEmpty() && v.count() >= 3)
        {
            QJsonObject slot;
            slot.insert("chance", v.at(0).toDouble());
            slot.insert("species", v.at(1).toVariant().toString());
            slot.insert("min", v.at(2).toDouble());
            slot.insert("max", v.count() > 3 ? v.at(3).toDouble() : v.at(2).toDouble());
            slot_list.append(slot);
        }
    }
    flush();
    return types;
}

QJsonObject PBSParser::parse(QString base, QStringList texts, QStringList sources)
{
    static const QRegularExpression header("^\\[([^\\]]*)\\]\\s*(?:#\\s*(.*))?$");
    static const QRegularExpression keyval("^([A-Za-z_][\\w ]*?)\\s*=\\s*(.*)$");

    QJsonObject entries;
    QJsonArray order;
    QJsonArray top_lines;

    QString key;          //current section
    QJsonObject section;
    QJsonArray lines;     //lines of the current section without "key = value"
    bool has_section = false;
    int pokemon_index = -1; //last "Pokemon = ..." of the section (for indented sub fields)

    auto flush = [&]() {
        if (!has_section) return;
        if (!lines.isEmpty()) section.insert("lines", lines);
        if (!entries.contains(key)) order.append(key);
        entries.insert(key, section); //a later part of a split file replaces the section
    };

    for (const QString &raw_text : texts)
    {
        QString text = raw_text;
        if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
        for (const QString &raw : text.split(QRegularExpression("\\r?\\n")))
        {
            QString line = raw.trimmed();
            if (line.isEmpty() || line.startsWith('#')) continue;

            QRegularExpressionMatch h = header.match(line);
            if (h.hasMatch())
            {
                flush();
                QJsonArray id = scalars(h.captured(1));
                key = id_key(id);
                section = QJsonObject();
                section.insert("id", id);
                if (!h.captured(2).isEmpty()) section.insert("comment", h.captured(2).trimmed());
                lines = QJsonArray();
                has_section = true;
                pokemon_index = -1;
                continue;
            }

            bool indented = raw.startsWith(' ') || raw.startsWith('\t');
            QRegularExpressionMatch kv = keyval.match(line);
            if (kv.hasMatch() && has_section)
            {
                QString k = kv.captured(1).trimmed();
                QJsonValue value = field_value(k, kv.captured(2));

                //sub field of the last Pokémon (trainers.txt)
                if (indented && pokemon_index >= 0)
                {
                    QJsonArray list = section.value("Pokemon").toArray();
                    QJsonObject pkmn = list.at(pokemon_index).toObject();
                    pkmn.insert(k, value);
                    list.replace(pokemon_index, pkmn);
                    section.insert("Pokemon", list);
                    continue;
                }

                if (REPEATED_FIELDS.contains(k))
                {
                    QJsonArray list = section.value(k).toArray();
                    if (k == "Pokemon")
                    {
                        QJsonArray v = value.isArray() ? value.toArray() : QJsonArray{value};
                        QJsonObject pkmn;
                        pkmn.insert("species", v.at(0));
                        if (v.count() > 1) pkmn.insert("level", v.at(1));
                        list.append(pkmn);
                        pokemon_index = list.count() - 1;
                    }
                    else
                        list.append(value);
                    section.insert(k, list);
                }
                else
                    section.insert(k, value);
                continue;
            }

            QJsonObject free_line;
            free_line.insert("indent", indented);
            free_line.insert("values", scalars(line));
            if (has_section) lines.append(free_line);
            else top_lines.append(free_line);
        }
    }
    flush();

    QJsonObject result;
    result.insert("file", base);
    result.insert("sources", QJsonArray::fromStringList(sources));

    if (base == "map_connections")
    {
        QJsonArray connections;
        for (const QJsonValue &lv : top_lines)
        {
            QJsonArray v = lv.toObject().value("values").toArray();
            if (v.count() < 6) continue;
            QJsonObject c;
            c.insert("map1", v.at(0).toDouble());
            c.insert("edge1", v.at(1).toVariant().toString().left(1).toUpper());
            c.insert("offset1", v.at(2).toDouble());
            c.insert("map2", v.at(3).toDouble());
            c.insert("edge2", v.at(4).toVariant().toString().left(1).toUpper());
            c.insert("offset2", v.at(5).toDouble());
            connections.append(c);
        }
        result.insert("connections", connections);
        return result;
    }

    if (base == "encounters")
    {
        for (auto it = entries.begin(); it != entries.end(); ++it)
        {
            QJsonObject s = it.value().toObject();
            QJsonArray id = s.value("id").toArray();
            QJsonObject e;
            e.insert("id", id);
            if (s.contains("comment")) e.insert("comment", s.value("comment"));
            e.insert("map", id.at(0).toDouble());
            e.insert("version", id.count() > 1 ? id.at(1).toDouble() : 0);
            e.insert("types", encounter_types(s.value("lines").toArray()));
            it.value() = e;
        }
    }

    result.insert("order", order);
    result.insert("entries", entries);
    if (!top_lines.isEmpty()) result.insert("lines", top_lines);
    return result;
}

QJsonObject PBSParser::parse_directory(QString pbs_dir, QStringList *warnings)
{
    QJsonObject result;
    QDir dir(pbs_dir);
    if (pbs_dir.isEmpty() || !dir.exists()) return result;

    //group the parts of split files, the base file first
    QMap<QString, QStringList> groups;
    QStringList files = dir.entryList({"*.txt"}, QDir::Files, QDir::Name);
    for (const QString &f : files)
        groups[base_name(QFileInfo(f).completeBaseName())].append(f);

    for (auto it = groups.begin(); it != groups.end(); ++it)
    {
        QStringList parts = it.value();
        std::stable_sort(parts.begin(), parts.end(), [&](const QString &a, const QString &b) {
            bool a_base = QFileInfo(a).completeBaseName() == it.key();
            bool b_base = QFileInfo(b).completeBaseName() == it.key();
            return a_base && !b_base;
        });

        QStringList texts;
        for (const QString &f : parts)
        {
            QFile file(dir.filePath(f));
            if (!file.open(QIODevice::ReadOnly))
            {
                if (warnings) warnings->append("Could not read PBS/" + f);
                continue;
            }
            texts.append(QString::fromUtf8(file.readAll()));
            file.close();
        }
        result.insert(it.key(), parse(it.key(), texts, parts));
    }
    return result;
}
