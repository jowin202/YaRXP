#include "searchthread.h"

#include <QJsonArray>

SearchThread::SearchThread(QMap<int,QJsonObject> maps, int mode, QString text, int sw_var, Qt::CaseSensitivity cs)
    : QThread{}
{
    this->maps = maps;
    this->mode = mode;
    this->text = text;
    this->sw_var = sw_var;
    this->case_sensitive_options = cs;
}

//true if the command reads or writes the switch
bool SearchThread::uses_switch(int code, const QJsonArray &p, int id)
{
    auto at = [&](int i) { return p.at(i).toInt(); };
    switch (code)
    {
    case 121: //Control Switches (range)
        return p.count() >= 2 && at(0) <= id && at(1) >= id;
    case 111: //Conditional Branch: Switch
        return p.count() >= 2 && at(0) == 0 && at(1) == id;
    case 209: //Set Move Route: Switch ON / Switch OFF
    {
        const QJsonArray list = p.at(1).toObject().value("@list").toArray();
        for (const QJsonValue &v : list)
        {
            QJsonObject mc = v.toObject();
            int mcode = mc.value("@code").toInt();
            if ((mcode == 27 || mcode == 28) && mc.value("@parameters").toArray().at(0).toInt() == id)
                return true;
        }
        return false;
    }
    }
    return false;
}

//true if the command reads or writes the variable
bool SearchThread::uses_variable(int code, const QJsonArray &p, int id)
{
    auto at = [&](int i) { return p.at(i).toInt(); };
    if (p.isEmpty())
        return false;
    switch (code)
    {
    case 103: //Input Number
    case 105: //Button Input Processing
        return at(0) == id;
    case 111: //Conditional Branch: Variable (or compared with variable)
        return p.count() >= 4 && at(0) == 1 && (at(1) == id || (at(2) == 1 && at(3) == id));
    case 122: //Control Variables: target range or variable operand
        return (p.count() >= 2 && at(0) <= id && at(1) >= id)
            || (p.count() >= 5 && at(3) == 1 && at(4) == id);
    case 125: //Change Gold: [op, operand type, operand]
        return p.count() >= 3 && at(1) == 1 && at(2) == id;
    case 126: case 127: case 128: //Change Items/Weapons/Armor: [id, op, operand type, operand]
    case 311: case 312: case 315: case 316: //Change HP/SP/EXP/Level: [actor, op, operand type, operand]
    case 331: case 332: //Change Enemy HP/SP
        return p.count() >= 4 && at(2) == 1 && at(3) == id;
    case 338: //Deal Damage: [kind, index, operand type, operand]
        return p.count() >= 4 && at(2) == 1 && at(3) == id;
    case 317: //Change Parameters: [actor, param, op, operand type, operand]
        return p.count() >= 5 && at(3) == 1 && at(4) == id;
    case 201: //Transfer Player by variables: [type, map, x, y, ...]
        return p.count() >= 4 && at(0) == 1 && (at(1) == id || at(2) == id || at(3) == id);
    case 202: //Set Event Location by variables: [event, type, x, y, ...]
        return p.count() >= 4 && at(1) == 1 && (at(2) == id || at(3) == id);
    case 231: case 232: //Show/Move Picture by variables: [num, ., origin, type, x, y, ...]
        return p.count() >= 6 && at(3) == 1 && (at(4) == id || at(5) == id);
    }
    return false;
}

void SearchThread::run()
{
    QJsonObject map;
    QJsonObject events;
    QJsonObject event;
    QJsonArray pages;
    QJsonObject page;
    QJsonArray list;
    QJsonObject cmd;
    QJsonArray param;
    int code = 0;
    bool ok = true;
    for (auto it = maps.constBegin(); it != maps.constEnd(); ++it)
    {
        int id = it.key();
        {
            map = it.value();
            events = map.value("@events").toObject();

            //iterate over map events
            foreach (const QString& key, events.keys())
            {
                if (key == "RXClass") continue; //find all events but skip text argument
                key.toInt(&ok,10);
                if (ok)
                {
                    event = events.value(key).toObject();
                    pages = event.value("@pages").toArray();
                    for (int i = 0; i < pages.count(); i++)
                    {
                        page = pages.at(i).toObject();

                        //the switch or variable as condition of the page (line -1)
                        if (mode == SWITCH || mode == VARIABLE)
                        {
                            QJsonObject condition = page.value("@condition").toObject();
                            bool used = (mode == SWITCH)
                                    ? ((condition.value("@switch1_valid").toBool() && condition.value("@switch1_id").toInt() == sw_var)
                                       || (condition.value("@switch2_valid").toBool() && condition.value("@switch2_id").toInt() == sw_var))
                                    : (condition.value("@variable_valid").toBool() && condition.value("@variable_id").toInt() == sw_var);
                            if (used)
                                result << id << event.value("@id").toInt() << i << -1;
                        }

                        list = page.value("@list").toArray();

                        for (int j = 0; j < list.count(); j++)
                        {
                            cmd = list.at(j).toObject();
                            param = cmd.value("@parameters").toArray();
                            code = cmd.value("@code").toInt();
                            bool found = false;
                            if (mode == TEXT)
                            {
                                for (int k = 0; k < param.count(); k++)
                                    if (param.at(k).isString() && param.at(k).toString().contains(text, case_sensitive_options))
                                        found = true; //list every command only once
                            }
                            else if (mode == SWITCH)
                                found = uses_switch(code, param, sw_var);
                            else if (mode == VARIABLE)
                                found = uses_variable(code, param, sw_var);
                            else if (mode == COMMAND)
                                found = (code == sw_var);
                            if (found)
                                result << id << event.value("@id").toInt() << i << j;
                        }

                    }

                }
            }
        }
    }
    emit search_finished(result);
}
