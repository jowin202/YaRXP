#ifndef EVENTSTRUCTURE_H
#define EVENTSTRUCTURE_H

#include <QJsonArray>
#include <QList>
#include <QString>
#include <QVector>

class QListWidget;

//Structure of an event command list, by the rules of RPG Maker XP (the Interpreter
//relies on the indent): a block command (Conditional Branch, Show Choices, Loop,
//Battle Processing with branches) has its branch headers and its end at the indent
//of the command. The commands of a branch are one level deeper, and every branch
//ends with an empty command (code 0) at that level. A list ends with an empty
//command at indent 0.
//
//  111 Conditional Branch   (n)       102 Show Choices   (n)
//    ...                    (n+1)     402 When [Yes]     (n)
//    0                      (n+1)       ...              (n+1)
//  411 Else                 (n)         0                (n+1)
//    ...                    (n+1)     403 When Cancel    (n)
//    0                      (n+1)       0                (n+1)
//  412 Branch End           (n)       404 Branch End     (n)
//
//Lines that do not fit are kept as single commands (STRAY), so a damaged list
//can still be repaired line by line.
class EventStructure
{
public:
    enum Kind {
        COMMAND,      //first line of a command: simple, multi-line or block
        CONTINUATION, //further line of a multi-line command (401, 408, 509, 605, 655)
        HEADER,       //branch header of a block (402, 403, 411, 601, 602, 603)
        END,          //end of a block (404, 412, 413, 604)
        TERMINATOR,   //empty command at the end of a branch
        LIST_END,     //empty command at the end of the list
        STRAY         //does not fit the structure, treated as a single command
    };

    struct Branch {
        int header;     //header line, the block command itself for the first branch of 111 and 112
        int last;       //last line of the branch: its terminator, or the last content line if that is missing
        int terminator; //empty command ending the branch, -1 if missing
    };

    EventStructure() {}
    explicit EventStructure(const QJsonArray &list);
    explicit EventStructure(QListWidget *list);

    int count() const { return codes.count(); }
    int code(int row) const { return valid(row) ? codes.at(row) : -1; }
    int indent(int row) const { return valid(row) ? indents.at(row) : 0; }
    Kind kind(int row) const { return valid(row) ? kinds.at(row) : STRAY; }

    //first line of the command a line belongs to (continuation lines belong to their
    //command, headers, ends and terminators to their block), -1 for the end of the list
    int command_of(int row) const { return valid(row) ? owner.at(row) : -1; }
    //last line of the command starting at start
    int command_end(int start) const { return valid(start) ? ends.at(start) : start; }
    bool is_block(int start) const;
    QList<Branch> branches(int start) const;

    //true if every block is complete and no header or end is misplaced
    bool is_balanced() const { return balanced; }
    QString problem() const { return first_problem; }

    //extends first..last to whole commands of the same level;
    //empty lines at the edges are left out (first > last if nothing is left)
    void snap(int &first, int &last) const;

    //where a new command goes when row is the current line, and its indent
    int insert_position(int row, int *indent) const;

    //moving the whole commands first..last one step up or down:
    //target is the position in the list without the moved lines, indent_delta the change
    bool move_target(int first, int last, bool up, int *target, int *indent_delta) const;

    static bool is_continuation_code(int code) { return code == 401 || code == 408 || code == 509 || code == 605 || code == 655; }
    static int head_code_of(int continuation) { return continuation == 605 ? 302 : continuation - 300; }
    static bool is_structure_code(int code);

private:
    bool valid(int row) const { return row >= 0 && row < codes.count(); }
    void parse();

    QVector<int> codes;
    QVector<int> indents;
    QVector<Kind> kinds;
    QVector<int> owner;
    QVector<int> ends;
    bool balanced = true;
    QString first_problem;
};

#endif // EVENTSTRUCTURE_H
