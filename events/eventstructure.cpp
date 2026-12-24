#include "eventstructure.h"

#include "eventlistitem.h"

#include <QJsonObject>
#include <QListWidget>

namespace {

//the block command a branch header or end belongs to
int block_code_of(int code)
{
    switch (code)
    {
    case 402: case 403: case 404: return 102; //Show Choices
    case 411: case 412: return 111; //Conditional Branch
    case 413: return 112; //Loop
    case 601: case 602: case 603: case 604: return 301; //Battle Processing
    }
    return -1;
}

bool is_end_code(int code)
{
    return code == 404 || code == 412 || code == 413 || code == 604;
}

}

bool EventStructure::is_structure_code(int code)
{
    return block_code_of(code) > 0;
}

EventStructure::EventStructure(const QJsonArray &list)
{
    codes.reserve(list.count());
    indents.reserve(list.count());
    for (const QJsonValue &value : list)
    {
        QJsonObject obj = value.toObject();
        codes.append(obj.value("@code").toInt());
        indents.append(obj.value("@indent").toInt());
    }
    parse();
}

EventStructure::EventStructure(QListWidget *list)
{
    codes.reserve(list->count());
    indents.reserve(list->count());
    for (int i = 0; i < list->count(); i++)
    {
        EventListItem *item = dynamic_cast<EventListItem*>(list->item(i));
        QJsonObject obj = item != nullptr ? item->get_obj() : QJsonObject();
        codes.append(item != nullptr ? obj.value("@code").toInt() : -1);
        indents.append(obj.value("@indent").toInt());
    }
    parse();
}

void EventStructure::parse()
{
    int n = codes.count();
    kinds.fill(COMMAND, n);
    owner.resize(n);
    ends.resize(n);
    for (int i = 0; i < n; i++)
        owner[i] = ends[i] = i;

    struct Open { int head; int indent; int code; QList<int> lines; };
    QList<Open> open;

    auto problem = [&](int row, const QString &what) {
        if (balanced)
            first_problem = QString("line %1: %2").arg(row + 1).arg(what);
        balanced = false;
    };
    //a block without end: its lines are single commands
    auto drop = [&](const Open &block) {
        problem(block.head, "block without end");
        kinds[block.head] = STRAY;
        ends[block.head] = block.head;
        for (int line : block.lines)
        {
            kinds[line] = STRAY;
            owner[line] = ends[line] = line;
        }
    };

    for (int r = 0; r < n; r++)
    {
        int c = codes.at(r);
        int ind = indents.at(r);

        //blocks this line is not part of are unfinished
        while (!open.isEmpty())
        {
            const Open &block = open.last();
            if (ind > block.indent) break; //content
            if (ind == block.indent && is_structure_code(c)) break; //header or end of it (or misplaced)
            drop(block);
            open.removeLast();
        }

        if (is_continuation_code(c))
        {
            int prev = r - 1;
            if (prev >= 0 && indents.at(prev) == ind
                    && ((codes.at(prev) == head_code_of(c) && kinds.at(prev) == COMMAND)
                        || (codes.at(prev) == c && kinds.at(prev) == CONTINUATION)))
            {
                int head = owner.at(prev);
                kinds[r] = CONTINUATION;
                owner[r] = head;
                ends[head] = r;
            }
            else
                kinds[r] = STRAY; //a line without its command, harmless
        }
        else if (is_structure_code(c))
        {
            if (!open.isEmpty() && open.last().indent == ind && open.last().code == block_code_of(c))
            {
                Open &block = open.last();
                owner[r] = block.head;
                if (is_end_code(c))
                {
                    kinds[r] = END;
                    ends[block.head] = r;
                    open.removeLast();
                }
                else
                {
                    kinds[r] = HEADER;
                    block.lines.append(r);
                }
            }
            else
            {
                kinds[r] = STRAY;
                problem(r, "branch line outside of its block");
            }
        }
        else if (c == 0)
        {
            if (!open.isEmpty() && ind == open.last().indent + 1 && r + 1 < n
                    && indents.at(r + 1) == open.last().indent && block_code_of(codes.at(r + 1)) == open.last().code)
            {
                kinds[r] = TERMINATOR;
                owner[r] = open.last().head;
                open.last().lines.append(r);
            }
            else if (r == n - 1 && ind == 0 && open.isEmpty())
            {
                kinds[r] = LIST_END;
                owner[r] = -1;
            }
            else
                kinds[r] = STRAY; //an empty command in between, harmless
        }
        else if (c == 102 || c == 111 || c == 112
                 || (c == 301 && r + 1 < n && codes.at(r + 1) == 601 && indents.at(r + 1) == ind))
        {
            open.append({r, ind, c, {}});
        }
        //else: a single line command
    }
    while (!open.isEmpty())
    {
        drop(open.last());
        open.removeLast();
    }
}

bool EventStructure::is_block(int start) const
{
    return valid(start) && kinds.at(start) == COMMAND && ends.at(start) > start && kinds.at(ends.at(start)) == END;
}

QList<EventStructure::Branch> EventStructure::branches(int start) const
{
    QList<Branch> result;
    if (!is_block(start))
        return result;
    int end = ends.at(start);
    //the first branch of a Conditional Branch or Loop has no header line
    int header = (codes.at(start) == 111 || codes.at(start) == 112) ? start : -1;
    for (int r = start + 1; r <= end; r++)
    {
        if (owner.at(r) != start || (kinds.at(r) != HEADER && kinds.at(r) != END))
            continue;
        if (header >= 0)
        {
            int terminator = (kinds.at(r - 1) == TERMINATOR && owner.at(r - 1) == start) ? r - 1 : -1;
            result.append({header, r - 1, terminator});
        }
        header = kinds.at(r) == HEADER ? r : -1;
    }
    return result;
}

void EventStructure::snap(int &first, int &last) const
{
    if (first > last)
        std::swap(first, last);
    first = qMax(first, 0);
    last = qMin(last, count() - 1);

    auto empty_line = [&](int r) { return kinds.at(r) == TERMINATOR || kinds.at(r) == LIST_END; };
    while (first <= last && empty_line(first)) first++;
    while (last >= first && empty_line(last)) last--;
    if (first > last)
        return;

    //every line pulls in its whole command, until nothing changes
    //(a selection across a branch line becomes the whole block)
    bool changed = true;
    while (changed)
    {
        changed = false;
        for (int r = first; r <= last; r++)
        {
            int start = owner.at(r);
            if (start < 0) continue;
            if (start < first) { first = start; changed = true; }
            if (ends.at(start) > last) { last = ends.at(start); changed = true; }
        }
    }
}

int EventStructure::insert_position(int row, int *indent) const
{
    int n = count();
    if (n == 0)
    {
        *indent = 0;
        return 0;
    }
    if (row < 0 || row >= n)
        row = n - 1;

    switch (kinds.at(row))
    {
    case CONTINUATION: //above the whole command
        row = owner.at(row);
        break;
    case HEADER: //first line of this branch
        *indent = indents.at(row) + 1;
        return row + 1;
    case END: //last line of the last branch
        *indent = indents.at(row) + 1;
        if (row > 0 && kinds.at(row - 1) == TERMINATOR && owner.at(row - 1) == owner.at(row))
            return row - 1;
        return row;
    default:
        break;
    }
    //above the command, or above the empty line of a branch or of the list
    *indent = indents.at(row);
    return row;
}

bool EventStructure::move_target(int first, int last, bool up, int *target, int *indent_delta) const
{
    int n = count();
    if (first < 0 || last >= n || first > last)
        return false;
    int level = indents.at(first);
    int size = last - first + 1;
    *indent_delta = 0;

    if (up)
    {
        int p = first - 1;
        if (p < 0)
            return false;
        int above = owner.at(p);
        if (above >= 0 && ends.at(above) == p && indents.at(above) == level
                && (kinds.at(above) == COMMAND || kinds.at(above) == STRAY))
        {
            if (is_block(above))
            {
                //into the block above, at the end of its last branch
                *target = (kinds.at(p - 1) == TERMINATOR && owner.at(p - 1) == above) ? p - 1 : p;
                *indent_delta = 1;
            }
            else
                *target = above;
            return true;
        }
        if (kinds.at(p) == HEADER && indents.at(p) == level - 1)
        {
            int block = owner.at(p);
            if (kinds.at(p - 1) == TERMINATOR && owner.at(p - 1) == block)
                *target = p - 1; //end of the branch before
            else
            {
                *target = block; //first branch: out of the block, above it
                *indent_delta = -1;
            }
            return true;
        }
        if (is_block(p) && indents.at(p) == level - 1)
        {
            *target = p; //first branch of a Conditional Branch or Loop: out of the block, above it
            *indent_delta = -1;
            return true;
        }
        return false;
    }

    int q = last + 1;
    if (q >= n)
        return false;
    if ((kinds.at(q) == COMMAND || kinds.at(q) == STRAY) && indents.at(q) == level)
    {
        if (is_block(q))
        {
            //into the block below, at the start of its first branch
            int start = (kinds.at(q + 1) == HEADER && owner.at(q + 1) == q) ? q + 2 : q + 1;
            *target = start - size;
            *indent_delta = 1;
        }
        else
            *target = ends.at(q) + 1 - size;
        return true;
    }
    int next = q;
    if (kinds.at(q) == TERMINATOR && indents.at(q) == level)
        next = q + 1;
    if (next < n && indents.at(next) == level - 1 && (kinds.at(next) == HEADER || kinds.at(next) == END)
            && (next == q || owner.at(next) == owner.at(q)))
    {
        //start of the next branch, or out of the block below its end
        *target = next + 1 - size;
        *indent_delta = kinds.at(next) == END ? -1 : 0;
        return true;
    }
    return false;
}
