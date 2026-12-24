#include "rpgdb.h"
#include "factory.h"
#include "rpgmapcontroller.h"
#include "rpgmapinfocontroller.h"
#include "rpgeventlistcontroller.h"

#include "events/eventcommanddialog.h"
#include "events/eventdslserializer.h"
#include "events/eventlistitem.h"
#include "events/eventstructure.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMimeData>
#include <QScopedValueRollback>
#include <QSettings>
#include <QTimer>
#include <QToolTip>

namespace {

const char *const MIME_COMMANDS = "application/x-yarxp-event-commands";
const int MAX_UNDO = 200;

//copied commands: whole commands, indent relative to the first one (0)
QJsonArray normalized_commands(QJsonArray commands)
{
    if (commands.isEmpty())
        return QJsonArray();
    int base = commands.first().toObject().value("@indent").toInt();
    for (int i = 0; i < commands.count(); i++)
    {
        QJsonObject obj = commands.at(i).toObject();
        int indent = obj.value("@indent").toInt() - base;
        if (indent < 0)
            return QJsonArray();
        obj.insert("@indent", indent);
        commands.replace(i, obj);
    }
    EventStructure s(commands);
    if (s.kind(s.count() - 1) == EventStructure::LIST_END) //copied with the end of a list (older versions)
    {
        commands.removeLast();
        s = EventStructure(commands);
    }
    if (commands.isEmpty() || !s.is_balanced())
        return QJsonArray();
    for (int r = 0; r < s.count(); r = s.command_end(r) + 1)
        if (s.command_of(r) != r || s.indent(r) != 0
                || (s.kind(r) != EventStructure::COMMAND && s.kind(r) != EventStructure::STRAY))
            return QJsonArray();
    return commands;
}

}

RPGEventListController::RPGEventListController(RPGMapController *mc, QListWidget *listwidget, QObject *parent)
    : QObject{parent}
{
    this->mc = mc;
    this->db = mc->getDB();
    this->mic = new RPGMapInfoController(db);
    this->listwidget = listwidget;


#ifdef Q_OS_MACOS
    QFont font(QFontDatabase::systemFont(QFontDatabase::FixedFont));
#else
    QFont font("Monospace");
    font.setStyleHint(QFont::TypeWriter);
#endif
    listwidget->setFont(font);
    listwidget->setSelectionMode(QListWidget::ContiguousSelection);
    listwidget->setUniformItemSizes(true);
    listwidget->setContextMenuPolicy(Qt::CustomContextMenu);

    //the list widget can go first: it deletes its items after this signal
    connect(listwidget, &QObject::destroyed, this, [this]() {
        this->listwidget = nullptr;
        this->quiet++;
    });

    connect(listwidget->selectionModel(), &QItemSelectionModel::selectionChanged, this, &RPGEventListController::snap_selection);
    connect(listwidget, &QListWidget::itemDoubleClicked, this, [this]() { this->edit_command(); });
    connect(listwidget, &QWidget::customContextMenuRequested, this, &RPGEventListController::show_context_menu);

    //edits by the command dialogs
    QAbstractItemModel *model = listwidget->model();
    connect(model, &QAbstractItemModel::rowsInserted, this, &RPGEventListController::model_changed);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &RPGEventListController::model_changed);
    connect(model, &QAbstractItemModel::rowsMoved, this, &RPGEventListController::model_changed);
    connect(model, &QAbstractItemModel::dataChanged, this, &RPGEventListController::model_changed);
    connect(model, &QAbstractItemModel::modelReset, this, &RPGEventListController::model_changed);

    setup_action(action_insert, tr("Insert Command..."), {QKeySequence(Qt::Key_Insert)}, [this]() { insert_command(); });
    setup_action(action_edit, tr("Edit..."), {QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter), QKeySequence(Qt::Key_Space)}, [this]() { edit_command(); });
    setup_action(action_cut, tr("Cut"), QKeySequence::keyBindings(QKeySequence::Cut), [this]() { cut_selection(); });
    setup_action(action_copy, tr("Copy"), QKeySequence::keyBindings(QKeySequence::Copy), [this]() { copy_selection(); });
    setup_action(action_paste, tr("Paste"), QKeySequence::keyBindings(QKeySequence::Paste), [this]() { paste(); });
    setup_action(action_delete, tr("Delete"), {QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace)}, [this]() { delete_selection(); });
    setup_action(action_move_up, tr("Move Up"), {QKeySequence(Qt::ALT | Qt::Key_Up)}, [this]() { move_selection(true); });
    setup_action(action_move_down, tr("Move Down"), {QKeySequence(Qt::ALT | Qt::Key_Down)}, [this]() { move_selection(false); });
    setup_action(action_select_all, tr("Select All"), QKeySequence::keyBindings(QKeySequence::SelectAll), [this]() { select_all(); });
    setup_action(action_undo, tr("Undo"), QKeySequence::keyBindings(QKeySequence::Undo), [this]() { undo(); });
    setup_action(action_redo, tr("Redo"), QKeySequence::keyBindings(QKeySequence::Redo), [this]() { redo(); });
}

RPGEventListController::~RPGEventListController()
{
    //the items of the list keep using mic
    if (listwidget == nullptr)
        delete mic;
}

void RPGEventListController::setup_action(QAction &action, const QString &text, const QList<QKeySequence> &keys, std::function<void()> slot)
{
    action.setText(text);
    action.setShortcuts(keys);
    action.setShortcutContext(Qt::WidgetShortcut);
    listwidget->addAction(&action);
    connect(&action, &QAction::triggered, this, slot);
}

void RPGEventListController::fill_list(QJsonArray list)
{
    if (listwidget == nullptr) return;
    quiet++;
    fill_items(list);
    quiet--;
    undo_stack.clear();
    redo_stack.clear();
    pending = false;
    last_list = get_list();
}

void RPGEventListController::set_list(QJsonArray list)
{
    if (listwidget == nullptr) return;
    int row = listwidget->currentRow();
    begin_edit();
    fill_items(list);
    end_edit();
    if (listwidget->count() > 0)
        select_range(row, row, row);
}

QJsonArray RPGEventListController::get_list()
{
    QJsonArray result;
    if (listwidget == nullptr) return result;
    for (int i = 0; i < this->listwidget->count(); i++)
    {
        if (dynamic_cast<EventListItem*>(this->listwidget->item(i)) != nullptr)
            result.append( ((EventListItem*)this->listwidget->item(i))->get_obj() );
    }

    return result;
}

void RPGEventListController::fill_items(const QJsonArray &list)
{
    listwidget->setUpdatesEnabled(false);
    listwidget->clear();
    for (const QJsonValue &value : list)
        listwidget->addItem(new EventListItem(listwidget, this->mc, this->mic, value.toObject()));
    if (listwidget->count() == 0) //a list ends with an empty command, it is the place to add commands
        listwidget->addItem(new EventListItem(listwidget, this->mc, this->mic, Factory().create_empty_event_command()));
    listwidget->setUpdatesEnabled(true);
}

void RPGEventListController::insert_rows(int pos, const QJsonArray &rows)
{
    for (int i = 0; i < rows.count(); i++)
        listwidget->insertItem(pos + i, new EventListItem(listwidget, this->mc, this->mic, rows.at(i).toObject()));
}

void RPGEventListController::remove_rows(int first, int last)
{
    for (int i = last; i >= first; i--)
        delete listwidget->takeItem(i);
}

// ------------------------------------------------------------------ selection

//the selection always consists of whole commands
void RPGEventListController::snap_selection()
{
    if (snapping || listwidget == nullptr)
        return;
    const QModelIndexList rows = listwidget->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;
    int first = INT_MAX;
    int last = -1;
    for (const QModelIndex &index : rows)
    {
        first = qMin(first, index.row());
        last = qMax(last, index.row());
    }
    int a = first;
    int b = last;
    EventStructure(listwidget).snap(a, b);
    if (a > b) //only empty lines: the place where a command goes
        return;
    if (a == first && b == last && rows.count() == last - first + 1)
        return;

    QScopedValueRollback<bool> guard(snapping, true);
    QAbstractItemModel *model = listwidget->model();
    listwidget->selectionModel()->select(QItemSelection(model->index(a, 0), model->index(b, 0)), QItemSelectionModel::ClearAndSelect);
}

//selected whole commands, the current command if nothing is selected
bool RPGEventListController::selected_range(const EventStructure &s, int *first, int *last)
{
    int a = INT_MAX;
    int b = -1;
    for (const QModelIndex &index : listwidget->selectionModel()->selectedRows())
    {
        a = qMin(a, index.row());
        b = qMax(b, index.row());
    }
    if (b < 0)
    {
        a = b = listwidget->currentRow();
        if (a < 0)
            return false;
    }
    s.snap(a, b);
    if (a > b)
        return false;
    *first = a;
    *last = b;
    return true;
}

void RPGEventListController::select_range(int first, int last, int current)
{
    int count = listwidget->count();
    if (count == 0)
        return;
    QAbstractItemModel *model = listwidget->model();
    current = qBound(0, current, count - 1);
    first = qBound(0, first, count - 1);
    last = qBound(first, last, count - 1);
    listwidget->setCurrentIndex(model->index(current, 0));
    listwidget->selectionModel()->select(QItemSelection(model->index(first, 0), model->index(last, 0)), QItemSelectionModel::ClearAndSelect);
    listwidget->scrollToItem(listwidget->item(last));
    listwidget->scrollToItem(listwidget->item(first));
}

void RPGEventListController::select_all()
{
    if (listwidget == nullptr || listwidget->count() == 0)
        return;
    int first = 0;
    int last = listwidget->count() - 1;
    EventStructure(listwidget).snap(first, last);
    if (first <= last)
        select_range(first, last, first);
}

// ------------------------------------------------------------------ undo

void RPGEventListController::model_changed()
{
    if (quiet > 0 || listwidget == nullptr)
        return;
    //a command dialog edits the list in several steps: one undo step for all of them
    if (!pending)
    {
        pending = true;
        pending_row = listwidget->currentRow();
        QTimer::singleShot(0, this, &RPGEventListController::flush);
    }
    emit changed();
}

void RPGEventListController::flush()
{
    if (!pending || listwidget == nullptr)
        return;
    pending = false;
    QJsonArray now = get_list();
    if (now != last_list)
    {
        push_undo(last_list, pending_row);
        last_list = now;
    }
}

void RPGEventListController::push_undo(const QJsonArray &before, int row)
{
    undo_stack.append({before, row});
    if (undo_stack.count() > MAX_UNDO)
        undo_stack.removeFirst();
    redo_stack.clear();
}

void RPGEventListController::begin_edit()
{
    flush();
    edit_row = listwidget->currentRow();
    quiet++;
}

void RPGEventListController::end_edit()
{
    quiet--;
    QJsonArray now = get_list();
    if (now == last_list)
        return;
    push_undo(last_list, edit_row);
    last_list = now;
    emit changed();
}

void RPGEventListController::restore(const State &state)
{
    quiet++;
    fill_items(state.list);
    quiet--;
    last_list = get_list();
    select_range(state.row, state.row, state.row);
    emit changed();
}

void RPGEventListController::undo()
{
    if (listwidget == nullptr) return;
    flush();
    if (undo_stack.isEmpty())
        return;
    State state = undo_stack.takeLast();
    redo_stack.append({last_list, listwidget->currentRow()});
    restore(state);
}

void RPGEventListController::redo()
{
    if (listwidget == nullptr) return;
    flush();
    if (redo_stack.isEmpty())
        return;
    State state = redo_stack.takeLast();
    undo_stack.append({last_list, listwidget->currentRow()});
    restore(state);
}

// ------------------------------------------------------------------ editing

void RPGEventListController::insert_command()
{
    if (listwidget == nullptr) return;
    EventCommandDialog *dialog = new EventCommandDialog(listwidget, db, mc, listwidget->currentRow());
    dialog->show(); //deletes itself when closed
}

void RPGEventListController::edit_command()
{
    if (listwidget == nullptr) return;
    int row = listwidget->currentRow();
    if (row < 0)
        return;
    EventStructure s(listwidget);
    switch (s.kind(row))
    {
    case EventStructure::TERMINATOR:
    case EventStructure::LIST_END:
        insert_command(); //an empty line: the place for a new command
        return;
    case EventStructure::CONTINUATION:
    case EventStructure::HEADER:
    case EventStructure::END:
        row = s.command_of(row); //the command the line belongs to
        break;
    default:
        if (s.code(row) == 0) //an empty line in between
        {
            insert_command();
            return;
        }
        break;
    }
    if (EventListItem *item = dynamic_cast<EventListItem*>(listwidget->item(row)))
        item->edit_cell();
}

void RPGEventListController::delete_selection()
{
    if (listwidget == nullptr) return;
    EventStructure s(listwidget);
    int first, last;
    if (!selected_range(s, &first, &last))
        return;
    begin_edit();
    remove_rows(first, last);
    end_edit();
    select_range(first, first, first); //the line that took the place
}

bool RPGEventListController::copy_selection()
{
    if (listwidget == nullptr) return false;
    EventStructure s(listwidget);
    int first, last;
    if (!selected_range(s, &first, &last))
        return false;
    QJsonArray commands;
    for (int i = first; i <= last; i++)
        if (EventListItem *item = dynamic_cast<EventListItem*>(listwidget->item(i)))
            commands.append(item->get_obj());
    commands = normalized_commands(commands);
    if (commands.isEmpty())
    {
        //lines of a broken block (made by another tool): they can only be deleted
        QRect rect = listwidget->visualItemRect(listwidget->item(first));
        QToolTip::showText(listwidget->viewport()->mapToGlobal(rect.bottomLeft()),
                           tr("These lines do not form complete commands and cannot be copied."), listwidget);
        return false;
    }

    QByteArray json = QJsonDocument(commands).toJson(QJsonDocument::Compact);
    QSettings settings;
    settings.setValue("copied_event_commands", json);
    //also as script text, to paste them somewhere else
    QMimeData *mime = new QMimeData;
    mime->setData(MIME_COMMANDS, json);
    mime->setText(EventDslSerializer::toScript(commands));
    QGuiApplication::clipboard()->setMimeData(mime);
    return true;
}

void RPGEventListController::cut_selection()
{
    if (copy_selection()) //never delete what is not in the clipboard
        delete_selection();
}

QJsonArray RPGEventListController::clipboard_commands()
{
    QByteArray json;
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (mime != nullptr && mime->hasFormat(MIME_COMMANDS))
        json = mime->data(MIME_COMMANDS);
    else
        json = QSettings().value("copied_event_commands").toByteArray();
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray())
        return QJsonArray();
    return normalized_commands(doc.array());
}

void RPGEventListController::paste()
{
    if (listwidget == nullptr) return;
    QJsonArray commands = clipboard_commands();
    if (commands.isEmpty())
    {
        QRect rect = listwidget->visualItemRect(listwidget->currentItem());
        QToolTip::showText(listwidget->viewport()->mapToGlobal(rect.bottomLeft()), tr("Nothing to paste: copy some commands first."), listwidget);
        return;
    }
    EventStructure s(listwidget);
    int indent = 0;
    int pos = s.insert_position(listwidget->currentRow(), &indent);
    QJsonArray rows;
    for (const QJsonValue &value : commands)
    {
        QJsonObject obj = value.toObject();
        obj.insert("@indent", obj.value("@indent").toInt() + indent);
        rows.append(obj);
    }
    begin_edit();
    insert_rows(pos, rows);
    end_edit();
    listwidget->scrollToItem(listwidget->item(pos + rows.count() - 1));
    listwidget->scrollToItem(listwidget->item(pos));
}

void RPGEventListController::move_selection(bool up)
{
    if (listwidget == nullptr) return;
    EventStructure s(listwidget);
    int first, last;
    if (!selected_range(s, &first, &last))
        return;
    int target, delta;
    if (!s.move_target(first, last, up, &target, &delta))
        return;
    QJsonArray rows;
    for (int i = first; i <= last; i++)
    {
        QJsonObject obj = ((EventListItem*)listwidget->item(i))->get_obj();
        obj.insert("@indent", obj.value("@indent").toInt() + delta);
        rows.append(obj);
    }
    int current = qBound(0, listwidget->currentRow() - first, last - first);
    begin_edit();
    remove_rows(first, last);
    insert_rows(target, rows);
    end_edit();
    select_range(target, target + rows.count() - 1, target + current);
}

void RPGEventListController::show_context_menu(const QPoint &pos)
{
    if (listwidget == nullptr) return;
    EventStructure s(listwidget);
    int first = 0, last = -1;
    bool commands = selected_range(s, &first, &last);
    int target, delta;
    action_edit.setEnabled(listwidget->currentRow() >= 0);
    action_cut.setEnabled(commands);
    action_copy.setEnabled(commands);
    action_delete.setEnabled(commands);
    action_paste.setEnabled(!clipboard_commands().isEmpty());
    action_move_up.setEnabled(commands && s.move_target(first, last, true, &target, &delta));
    action_move_down.setEnabled(commands && s.move_target(first, last, false, &target, &delta));
    action_undo.setEnabled(pending || !undo_stack.isEmpty());
    action_redo.setEnabled(!redo_stack.isEmpty());

    QMenu menu;
    menu.addAction(&action_insert);
    menu.addAction(&action_edit);
    menu.addSeparator();
    menu.addAction(&action_cut);
    menu.addAction(&action_copy);
    menu.addAction(&action_paste);
    menu.addAction(&action_delete);
    menu.addSeparator();
    menu.addAction(&action_move_up);
    menu.addAction(&action_move_down);
    menu.addSeparator();
    menu.addAction(&action_select_all);
    menu.addSeparator();
    menu.addAction(&action_undo);
    menu.addAction(&action_redo);
    menu.exec(listwidget->viewport()->mapToGlobal(pos));

    //the shortcuts work always (they do nothing if not possible)
    for (QAction *action : {&action_edit, &action_cut, &action_copy, &action_delete, &action_paste,
                            &action_move_up, &action_move_down, &action_undo, &action_redo})
        action->setEnabled(true);
}
