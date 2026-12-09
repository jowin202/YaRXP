#ifndef PBSPARSER_H
#define PBSPARSER_H

#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>

/*
 * PBSParser – reads the PBS text files of Pokémon Essentials (v19-v21) into JSON.
 *
 * Files split into several parts (pokemon.txt + pokemon_Gen9.txt, ...) are merged
 * like Essentials does. Result per file (without ".txt"):
 *
 *   section files    { "file", "sources", "order": [ids], "entries": { id: { fields } } }
 *                    ids: parts joined with ",", numbers without leading zeros
 *                    ([002] -> "2", [BULBASAUR,1] -> "BULBASAUR,1")
 *                    every entry also has "id" (list of the parts) and "comment" (text after #)
 *                    "Pokemon = SPECIES,level" with indented sub fields (trainers) ->
 *                    "Pokemon": [ { "species", "level", sub fields } ]
 *   encounters       entries: { "map", "version", "types": { "Land": { "density", "slots": [ { chance, species, min, max } ] } } }
 *   map_connections  { "connections": [ { map1, edge1, offset1, map2, edge2, offset2 } ] }
 *   other line based lines without a key are kept: section "lines" / top level "lines"
 *
 * Values: integers and decimals become numbers, true/false booleans, a comma separated
 * value a list. Text fields (Name, Description, Pokedex, ...) stay one string.
 */
class PBSParser
{
public:
    //all PBS/*.txt of the folder: base name -> json; problems are appended to warnings
    static QJsonObject parse_directory(QString pbs_dir, QStringList *warnings = nullptr);

    //one (merged) file
    static QJsonObject parse(QString base, QStringList texts, QStringList sources);

    //"pokemon_Gen9" -> "pokemon", "pokemon_forms" -> "pokemon_forms", "cup_poke_pkmn" -> "cup_poke_pkmn"
    static QString base_name(QString file_stem);

    static QJsonValue scalar(QString s);
};

#endif // PBSPARSER_H
