#ifndef SETTINGSEDITOR_H
#define SETTINGSEDITOR_H

#include <QWidget>
#include <QList>
#include <QStringList>

class QLabel;
class QLineEdit;
class QListWidget;
class QScrollArea;
class RPGDB;

//one constant of "module Settings" (or raw lines between them)
struct SettingsChunk
{
    bool is_setting = false;
    QStringList raw;     //raw lines (is_setting == false)
    QString name;        //MAX_MONEY
    QString prefix;      //"  MAX_MONEY            = "
    QString value;       //"999_999" (may span several lines)
    QString comment;     //trailing "# ..." of a one line value
    QString description; //comment lines above the constant
};

struct SettingsScript
{
    int index;      //position in Scripts.rxdata
    QString name;   //script name
    QString eol;    //line ending of the script
    QList<SettingsChunk> chunks;
    bool modified = false;

    QString text() const;
};

/*
 * SettingsEditor – edits the constants of "module Settings" in the scripts of an
 * Essentials project (Settings, BattleSettings, plugins defining Settings constants).
 * Booleans get a check box, everything else the Ruby expression as text.
 */
class SettingsEditor : public QWidget
{
    Q_OBJECT
public:
    SettingsEditor(RPGDB *db, QWidget *parent = nullptr);

    bool is_modified() const;
    bool save();
    void reload();

    //parses a script; false if it does not contain module Settings
    static bool parse(QString text, SettingsScript *script);
    static int bracket_depth(QString text);

signals:
    void modified_changed(bool modified);

private:
    void build_form(int script);
    void filter_changed(QString text);
    void mark_modified(int script);

    RPGDB *db;
    QList<SettingsScript> scripts;
    QListWidget *list;
    QLineEdit *edit_filter;
    QScrollArea *scroll;
    QLabel *label_info;
    QList<QWidget*> rows; //rows of the current form (filter)
};

#endif // SETTINGSEDITOR_H
