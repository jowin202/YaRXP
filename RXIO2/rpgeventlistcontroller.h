#ifndef RPGEVENTLISTCONTROLLER_H
#define RPGEVENTLISTCONTROLLER_H

#include <QObject>
#include <QAction>
#include <QJsonArray>
#include <QListWidget>

#include <functional>

class RPGDB;
class RPGMapController;
class RPGMapInfoController;
class EventStructure;

//Editing of an event command list shown in a QListWidget.
//Everything works on whole commands (see EventStructure): the selection snaps to
//complete commands, so a block is always handled with all its branches and its
//end, a text with all its lines. Branch lines, block ends and the empty lines that
//end a branch can not be deleted, copied or moved on their own.
//Commands are inserted and pasted with the indent of the place they go to,
//moving re-indents when a command enters or leaves a block.
class RPGEventListController : public QObject
{
    Q_OBJECT
public:
    RPGEventListController(RPGMapController *mc, QListWidget *listwidget, QObject *parent = nullptr);
    ~RPGEventListController();

    void fill_list(QJsonArray list); //load a list (clears the undo history)
    void set_list(QJsonArray list);  //replace the list, as one step that can be undone
    QJsonArray get_list();

    void insert_command();  //command dialog for the current line
    void edit_command();    //dialog of the current command, on an empty line insert
    void delete_selection();
    bool copy_selection(); //false if nothing could be copied
    void cut_selection();
    void paste();
    void move_selection(bool up);
    void select_all();
    void undo();
    void redo();

    static QJsonArray clipboard_commands();

signals:
    void changed(); //the list was edited (fill_list does not count)

private:
    struct State { QJsonArray list; int row; };

    void snap_selection();
    bool selected_range(const EventStructure &s, int *first, int *last);
    void select_range(int first, int last, int current);
    void model_changed();
    void flush();
    void begin_edit();
    void end_edit();
    void push_undo(const QJsonArray &before, int row);
    void restore(const State &state);
    void fill_items(const QJsonArray &list);
    void insert_rows(int pos, const QJsonArray &rows);
    void remove_rows(int first, int last);
    void show_context_menu(const QPoint &pos);
    void setup_action(QAction &action, const QString &text, const QList<QKeySequence> &keys, std::function<void()> slot);

    RPGDB *db;
    RPGMapController *mc;
    RPGMapInfoController *mic;
    QListWidget *listwidget;

    QAction action_insert;
    QAction action_edit;
    QAction action_cut;
    QAction action_copy;
    QAction action_paste;
    QAction action_delete;
    QAction action_move_up;
    QAction action_move_down;
    QAction action_select_all;
    QAction action_undo;
    QAction action_redo;

    QList<State> undo_stack;
    QList<State> redo_stack;
    QJsonArray last_list;  //the list as of the last undo step
    bool pending = false;  //changes by a command dialog, not yet an undo step
    int pending_row = -1;
    int edit_row = -1;
    int quiet = 0;         //own edits and loading: no change tracking
    bool snapping = false;
};

#endif // RPGEVENTLISTCONTROLLER_H
