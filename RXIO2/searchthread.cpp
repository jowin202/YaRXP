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
                            {
                                //Control Switches (range) or Conditional Branch on the switch
                                found = (code == 121 && param.count() >= 2 && param.at(0).toInt() <= sw_var && param.at(1).toInt() >= sw_var)
                                     || (code == 111 && param.count() >= 2 && param.at(0).toInt() == 0 && param.at(1).toInt() == sw_var);
                            }
                            else if (mode == VARIABLE)
                            {
                                //Control Variables (range or operand) or Conditional Branch on the variable (or compared with it)
                                found = (code == 122 && param.count() >= 2 && param.at(0).toInt() <= sw_var && param.at(1).toInt() >= sw_var)
                                     || (code == 122 && param.count() >= 5 && param.at(3).toInt() == 1 && param.at(4).toInt() == sw_var)
                                     || (code == 111 && param.count() >= 4 && param.at(0).toInt() == 1
                                         && (param.at(1).toInt() == sw_var || (param.at(2).toInt() == 1 && param.at(3).toInt() == sw_var)));
                            }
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
