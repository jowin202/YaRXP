#include "searcheventdialog.h"
#include "ui_searcheventdialog.h"
#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgmapinfocontroller.h"
#include "RXIO2/searchthread.h"

//all RPG Maker XP event commands (without continuation codes like 401, 402, 412, ...)
static const QList<QPair<int,QString>> &command_list()
{
    static const QList<QPair<int,QString>> list = {
        {101, "Show Text"}, {102, "Show Choices"}, {103, "Input Number"}, {104, "Change Text Options"},
        {105, "Button Input Processing"}, {106, "Wait"}, {108, "Comment"}, {111, "Conditional Branch"},
        {112, "Loop"}, {113, "Break Loop"}, {115, "Exit Event Processing"}, {116, "Erase Event"},
        {117, "Call Common Event"}, {118, "Label"}, {119, "Jump to Label"}, {121, "Control Switches"},
        {122, "Control Variables"}, {123, "Control Self Switch"}, {124, "Control Timer"}, {125, "Change Gold"},
        {126, "Change Items"}, {127, "Change Weapons"}, {128, "Change Armor"}, {129, "Change Party Member"},
        {131, "Change Windowskin"}, {132, "Change Battle BGM"}, {133, "Change Battle End ME"},
        {134, "Change Save Access"}, {135, "Change Menu Access"}, {136, "Change Encounter"},
        {201, "Transfer Player"}, {202, "Set Event Location"}, {203, "Scroll Map"}, {204, "Change Map Settings"},
        {205, "Change Fog Color Tone"}, {206, "Change Fog Opacity"}, {207, "Show Animation"},
        {208, "Change Transparent Flag"}, {209, "Set Move Route"}, {210, "Wait for Move's Completion"},
        {221, "Prepare for Transition"}, {222, "Execute Transition"}, {223, "Change Screen Color Tone"},
        {224, "Screen Flash"}, {225, "Screen Shake"}, {231, "Show Picture"}, {232, "Move Picture"},
        {233, "Rotate Picture"}, {234, "Change Picture Color Tone"}, {235, "Erase Picture"},
        {236, "Set Weather Effects"}, {241, "Play BGM"}, {242, "Fade Out BGM"}, {245, "Play BGS"},
        {246, "Fade Out BGS"}, {247, "Memorize BGM/BGS"}, {248, "Restore BGM/BGS"}, {249, "Play ME"},
        {250, "Play SE"}, {251, "Stop SE"}, {301, "Battle Processing"}, {302, "Shop Processing"},
        {303, "Name Input Processing"}, {311, "Change HP"}, {312, "Change SP"}, {313, "Change State"},
        {314, "Recover All"}, {315, "Change EXP"}, {316, "Change Level"}, {317, "Change Parameters"},
        {318, "Change Skills"}, {319, "Change Equipment"}, {320, "Change Actor Name"}, {321, "Change Actor Class"},
        {322, "Change Actor Graphic"}, {331, "Change Enemy HP"}, {332, "Change Enemy SP"},
        {333, "Change Enemy State"}, {334, "Enemy Recover All"}, {335, "Enemy Appearance"},
        {336, "Enemy Transform"}, {337, "Show Battle Animation"}, {338, "Deal Damage"}, {339, "Force Action"},
        {340, "Abort Battle"}, {351, "Call Menu Screen"}, {352, "Call Save Screen"}, {353, "Game Over"},
        {354, "Return to Title Screen"}, {355, "Script"},
    };
    return list;
}

static QString command_name(int code)
{
    for (const auto &c : command_list())
        if (c.first == code)
            return c.second;
    return QString("Command %1").arg(code);
}

SearchEventDialog::SearchEventDialog(RPGDB *db) :
    QWidget(),
    ui(new Ui::SearchEventDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose); //shown with show(), nothing else deletes it
    this->ui->table_result->hideColumn(0);
    this->ui->table_result->hideColumn(1);
    this->ui->table_result->hideColumn(2);
    this->ui->table_result->hideColumn(3);

    this->db = db;
    this->mic = new RPGMapInfoController(db);

    this->ui->switch_widget->setSwitchWidget(db);
    this->ui->variable_widget->setVariableWidget(db);

    for (const auto &c : command_list())
        this->ui->combo_command->addItem(QString("%1: %2").arg(c.first).arg(c.second), c.first);

    this->ui->line_text->setFocus();
}

SearchEventDialog::~SearchEventDialog()
{
    delete ui;
}

void SearchEventDialog::on_button_ok_clicked()
{
    int mode = -1;
    int sw_var = -1;
    if (this->ui->radio_text->isChecked()) mode = SearchThread::TEXT;
    else if (this->ui->radio_switch->isChecked())
    {
        mode = SearchThread::SWITCH;
        sw_var = this->ui->switch_widget->getValue();
    }
    else if (this->ui->radio_variable->isChecked())
    {
        mode = SearchThread::VARIABLE;
        sw_var = this->ui->variable_widget->getValue();
    }
    else if (this->ui->radio_command->isChecked())
    {
        mode = SearchThread::COMMAND;
        sw_var = this->ui->combo_command->currentData().toInt();
    }


    Qt::CaseSensitivity cs = Qt::CaseSensitive;
    if (this->ui->check_ignore_case->isChecked())
        cs = Qt::CaseInsensitive;


    QMap<int,QJsonObject> maps;
    const QStringList map_ids = db->get_mapinfos()->object().keys();
    for (const QString &key : map_ids)
    {
        QJsonDocument *map = db->get_mapfile_by_id(key.toInt());
        if (map != nullptr)
            maps.insert(key.toInt(), map->object());
    }

    this->last_mode = mode;
    this->last_sw_var = sw_var;
    SearchThread *thread = new SearchThread(maps,mode,this->ui->line_text->text(),sw_var,cs);


    connect(thread, &SearchThread::search_finished, this, &SearchEventDialog::update_gui);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}


void SearchEventDialog::on_button_cancel_clicked()
{
    this->close();
}

//"[0005: Door open]"
static QString sw_var_name(RPGDB *db, bool is_switch, int id)
{
    QString name = is_switch ? db->get_switch_name(id) : db->get_variable_name(id);
    return QString("[%1: %2]").arg(id, 4, 10, QChar('0')).arg(name);
}

//readable description of a found command
static QString describe_command(RPGDB *db, const QJsonObject &command, int mode, int sw_var)
{
    int code = command.value("@code").toInt();
    QJsonArray p = command.value("@parameters").toArray();
    static const QStringList compare = {"==", ">=", "<=", ">", "<", "!="};
    static const QStringList operation = {"=", "+=", "-=", "*=", "/=", "%="};
    auto range = [&](bool is_switch) {
        return p.at(0).toInt() == p.at(1).toInt() ? sw_var_name(db, is_switch, p.at(0).toInt())
                                                  : QString("[%1..%2]").arg(p.at(0).toInt(), 4, 10, QChar('0')).arg(p.at(1).toInt(), 4, 10, QChar('0'));
    };

    if (code == 121)
        return QString("Control Switches: %1 = %2").arg(range(true)).arg(p.at(2).toInt() == 0 ? "ON" : "OFF");
    if (code == 122)
    {
        QString operand;
        switch (p.at(3).toInt())
        {
        case 0: operand = QString::number(p.at(4).toInt()); break;
        case 1: operand = "Variable " + sw_var_name(db, false, p.at(4).toInt()); break;
        case 2: operand = QString("Random %1..%2").arg(p.at(4).toInt()).arg(p.at(5).toInt()); break;
        default: operand = "..."; break;
        }
        return QString("Control Variables: %1 %2 %3").arg(range(false)).arg(operation.value(p.at(2).toInt(), "?")).arg(operand);
    }
    if (code == 111 && p.at(0).toInt() == 0)
        return QString("Conditional Branch: Switch %1 is %2").arg(sw_var_name(db, true, p.at(1).toInt())).arg(p.at(2).toInt() == 0 ? "ON" : "OFF");
    if (code == 111 && p.at(0).toInt() == 1)
    {
        QString operand = p.at(2).toInt() == 1 ? "Variable " + sw_var_name(db, false, p.at(3).toInt()) : QString::number(p.at(3).toInt());
        return QString("Conditional Branch: Variable %1 %2 %3").arg(sw_var_name(db, false, p.at(1).toInt())).arg(compare.value(p.at(4).toInt(), "?")).arg(operand);
    }
    if (mode == SearchThread::SWITCH)
        return command_name(code) + ": uses Switch " + sw_var_name(db, true, sw_var);
    if (mode == SearchThread::VARIABLE)
        return command_name(code) + ": uses Variable " + sw_var_name(db, false, sw_var);
    if (p.count() > 0 && p.at(0).isString())
        return command_name(code) + ": " + p.at(0).toString(); //text commands
    return command_name(code);
}

//readable description of the page condition containing the switch / variable
static QString describe_condition(RPGDB *db, const QJsonObject &page, int mode, int sw_var)
{
    QJsonObject c = page.value("@condition").toObject();
    QStringList parts;
    if (mode == SearchThread::SWITCH)
    {
        if (c.value("@switch1_valid").toBool() && c.value("@switch1_id").toInt() == sw_var)
            parts << "Switch " + sw_var_name(db, true, sw_var) + " is ON";
        if (c.value("@switch2_valid").toBool() && c.value("@switch2_id").toInt() == sw_var && parts.isEmpty())
            parts << "Switch " + sw_var_name(db, true, sw_var) + " is ON";
    }
    else
        parts << QString("Variable %1 >= %2").arg(sw_var_name(db, false, sw_var)).arg(c.value("@variable_value").toInt());
    return "Page only active if " + parts.join(", ");
}

void SearchEventDialog::update_gui(QList<int> result)
{
    this->ui->table_result->clearContents();
    int num = (result.count()) >> 2; //4 nums by res
    this->ui->table_result->setRowCount(num);

    int r = 0, conditions = 0;
    for (int n = 0; n < num; n++)
    {
        int map_id = result.at(4*n);
        int event_id = result.at(4*n+1);
        int page_id = result.at(4*n+2);
        int line_id = result.at(4*n+3); //-1: page condition
        QJsonDocument *map = db->get_mapfile_by_id(map_id);
        if (map == nullptr)
            continue; //map deleted while searching
        QJsonObject event_obj = map->object().value("@events").toObject().value(QString::number(event_id)).toObject();
        QJsonObject page = event_obj.value("@pages").toArray().at(page_id).toObject();
        QString map_cell = QString("%1 (%2)").arg(mic->get_name(map_id)).arg(map_id);
        QString event_cell = QString("Event %1 (%2), Page: %3").arg(event_obj.value("@name").toString()).arg(event_id).arg(page_id+1);
        QString where_cell, content_cell;
        if (line_id < 0)
        {
            where_cell = "Page condition";
            content_cell = describe_condition(db, page, this->last_mode, this->last_sw_var);
            conditions++;
        }
        else
        {
            where_cell = QString("Command (line %1)").arg(line_id + 1);
            content_cell = describe_command(db, page.value("@list").toArray().at(line_id).toObject(), this->last_mode, this->last_sw_var);
        }

        QStringList cells = {QString::number(map_id), QString::number(event_id), QString::number(page_id), QString::number(line_id),
                             map_cell, event_cell, where_cell, content_cell};
        for (int c = 0; c < cells.count(); c++)
        {
            QTableWidgetItem *item = new QTableWidgetItem(cells.at(c));
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            if (line_id < 0)
            {
                //page conditions stand out
                item->setBackground(QColor(255, 236, 179));
                item->setForeground(QColor(0, 0, 0));
                if (c == 6)
                {
                    QFont font = item->font();
                    font.setBold(true);
                    item->setFont(font);
                }
            }
            this->ui->table_result->setItem(r, c, item);
        }
        r++;
    }
    this->ui->table_result->setRowCount(r);
    this->ui->table_result->resizeColumnsToContents();
    this->setWindowTitle(QString("Search Event - %1 found").arg(r) + (conditions > 0 ? QString(", %1 as page condition").arg(conditions) : QString()));
}


void SearchEventDialog::on_table_result_cellDoubleClicked(int row, int column)
{
    Q_UNUSED(column);
    QTableWidgetItem *item1 = this->ui->table_result->item(row,0);
    QTableWidgetItem *item2 = this->ui->table_result->item(row,1);
    QTableWidgetItem *item3 = this->ui->table_result->item(row,2);
    QTableWidgetItem *item4 = this->ui->table_result->item(row,3);
    if (item1 != 0 && item2 != 0 && item3 != 0 && item4 != 0)
        emit select_event(item1->text().toInt(),item2->text().toInt(),item3->text().toInt(),item4->text().toInt());
}

