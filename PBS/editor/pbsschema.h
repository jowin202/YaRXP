#ifndef PBSSCHEMA_H
#define PBSSCHEMA_H

#include <QString>
#include <QStringList>
#include <QList>

/*
 * Schemas of the PBS files of Pokémon Essentials v21.1 (from the SCHEMA hashes of the
 * GameData classes). A field type uses the notation of Essentials (pbGetCsvRecord):
 *
 *   u  integer >= 0      v  integer > 0      i  integer      f  decimal
 *   b  true/false        s  text             q  text with commas (not split)
 *   m  ID (symbol)       e  value of a list (see enums)
 *   upper case = optional component
 *   "*" in front: the rest repeats (e.g. "*ue" = level, move, level, move, ...)
 *   "^" in front: the key may occur several times, one record per line
 *
 * enums gives the list for each component: "" = none, "@Type", "@Species", "@Item",
 * "@Move", "@Ability", "@TrainerType" = IDs of that PBS file, other names = fixed
 * lists of Essentials (PBSSchema::enum_values).
 */
struct PBSField
{
    QString key;
    QString type;
    QStringList enums;
    QString description;
    QStringList labels; //column/component names, optional
};

struct PBSFileSchema
{
    enum Kind {
        SECTIONS,     //[ID] + "Key = value"
        TRAINERS,     //sections with "Pokemon = ..." and indented sub fields
        SECTION_LINES,//[ID] + free lines (regional dexes)
        LINES         //no sections, one record per line (battle tower Pokémon)
    };

    QString base;          //file name without .txt, "" = several files (see title)
    QString title;
    QString group;
    Kind kind = SECTIONS;
    QString id_type;       //type of the section ID, e.g. "m", "u", "ev"
    QStringList id_enums;
    QString id_description;
    QList<PBSField> fields;
    QList<PBSField> alt_fields; //metadata.txt: sections other than [0] (player characters)
    QList<PBSField> sub_fields; //trainers.txt: fields of one Pokémon
    QString description;
    bool comments = false; //section headers carry a comment ("[002] # Route 1")

    const QList<PBSField> &fields_for(QString section_id) const
    {
        return (!alt_fields.isEmpty() && section_id.trimmed() != "0") ? alt_fields : fields;
    }
};

class PBSSchema
{
public:
    static const QList<PBSFileSchema> &files();
    static const PBSFileSchema *find(QString base);
    //schema for a battle facility file (trainers/Pokémon lists), named in battle_facility_lists.txt
    static PBSFileSchema facility_trainers(QString base);
    static PBSFileSchema facility_pokemon(QString base);

    //fixed lists of Essentials: GenderRatio, GrowthRate, Evolution, Nature, ...
    static QStringList enum_values(QString name);
};

#endif // PBSSCHEMA_H
