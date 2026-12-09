#ifndef PBSDOCUMENT_H
#define PBSDOCUMENT_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>

#include "pbsschema.h"

typedef QPair<QString, QString> PBSKeyValue;

//"Pokemon = SPECIES,level" of trainers.txt with its indented sub fields
struct PBSPokemon
{
    QString value;
    QList<PBSKeyValue> fields;
};

struct PBSSection
{
    QString id;      //text inside [ ]
    QString comment; //text after "#" in the header line
    QString source;  //file the section was read from (split files: pokemon_Gen9.txt)
    QList<PBSKeyValue> fields; //raw values in file order, a key may occur several times ("^" fields)
    QList<PBSPokemon> pokemon; //TRAINERS only
    QStringList lines;         //SECTION_LINES: free lines

    QStringList values(QString key) const;
    QString value(QString key) const { QStringList v = values(key); return v.isEmpty() ? QString() : v.first(); }
    //replaces all occurrences (empty list = remove the key)
    void set_values(QString key, QStringList values);
};

/*
 * PBSDocument – one PBS file (with all its parts, e.g. pokemon.txt + pokemon_Gen9.txt).
 * Values are kept as raw text, so fields unknown to the schema survive. Saving writes
 * the format of Essentials (BOM, header, "#---" separators, CRLF, fields in schema order).
 * Before the first save of a session, the originals are copied to PBS/yarxp_backup/<time>/.
 */
class PBSDocument
{
public:
    PBSDocument(QString pbs_dir, PBSFileSchema schema);

    bool load(QString *error);
    bool save(QString *error);

    const PBSFileSchema &schema() const { return this->file_schema; }
    QString base() const { return this->file_schema.base; }
    QStringList files() const;
    bool exists() const;

    QList<PBSSection> sections;
    QStringList lines; //LINES files: one record per line
    bool modified = false;

    int find(QString id) const;
    QStringList ids() const;

    //CSV helpers like Essentials (quotes for values with commas)
    static QStringList split_csv(QString text);
    static QString quote_csv(QString value);

private:
    void backup();

    QString pbs_dir;
    PBSFileSchema file_schema;
    QStringList loaded_files;
    static QString backup_dir; //one per session
};

#endif // PBSDOCUMENT_H
