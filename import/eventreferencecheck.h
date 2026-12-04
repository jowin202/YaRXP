#ifndef EVENTREFERENCECHECK_H
#define EVENTREFERENCECHECK_H

#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QMap>
#include <QSet>

class RPGDB;

/*
 * EventReferenceCheck – finds everything a map from another project refers to
 * that is different in this project:
 *  - switches, variables, common events, items, actors, ... with another name (or missing)
 *  - transfer targets (map ids of the other project)
 *  - graphic and audio files that are missing here (these can be copied)
 *  - script calls (cannot be checked)
 */
class EventReferenceCheck
{
public:
    EventReferenceCheck(RPGDB *source, RPGDB *target);

    void check_map(QJsonObject map);

    bool has_issues() const { return !this->issues.isEmpty() || !this->missing_files.isEmpty(); }
    QString summary() const;  //one line per kind of problem
    QString details() const;  //everything, with the events where it occurs

    int missing_file_count() const { return this->missing_files.count(); }
    //returns the number of copied files, errors are appended to *errors
    int copy_missing_files(QStringList *errors) const;

private:
    void check_list(const QJsonArray &list, const QString &where);
    void check_move_route(const QJsonObject &route, const QString &where);

    void ref_object(int type, int id, const QString &where);
    void ref_switch(int id, const QString &where);
    void ref_variable(int id, const QString &where);
    void ref_map(int id, const QString &where);
    void ref_image(const QString &source_dir, const QString &target_dir, const QString &name, const QString &where);
    void ref_audio(const QString &source_dir, const QString &target_dir, const QJsonValue &audio, const QString &where);

    void add_issue(const QString &category, const QString &text, const QString &where);

    RPGDB *source;
    RPGDB *target;

    //category -> problem -> events where it occurs
    QMap<QString, QMap<QString, QSet<QString>>> issues;
    //source path -> target directory
    QMap<QString, QString> missing_files;
    QMap<QString, QSet<QString>> missing_file_places;
};

#endif // EVENTREFERENCECHECK_H
