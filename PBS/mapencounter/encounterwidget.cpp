#include "encounterwidget.h"
#include "ui_encounterwidget.h"


#include "../pbsfactory.h"
#include "encounterslot.h"

const QList<EncounterWidget::TypeInfo> &EncounterWidget::type_infos()
{
    //step chance 0: not triggered by walking (fishing, headbutt)
    static const QList<TypeInfo> infos = {
        {"Land", "walking in tall grass", 21},
        {"LandDay", "tall grass, only during the day", 21},
        {"LandNight", "tall grass, only at night", 21},
        {"LandMorning", "tall grass, only in the morning", 21},
        {"LandAfternoon", "tall grass, only in the afternoon", 21},
        {"LandEvening", "tall grass, only in the evening", 21},
        {"PokeRadar", "found with the Poké Radar", 20},
        {"Cave", "walking in a cave", 5},
        {"CaveDay", "cave, only during the day", 5},
        {"CaveNight", "cave, only at night", 5},
        {"CaveMorning", "cave, only in the morning", 5},
        {"CaveAfternoon", "cave, only in the afternoon", 5},
        {"CaveEvening", "cave, only in the evening", 5},
        {"Water", "surfing", 2},
        {"WaterDay", "surfing, only during the day", 2},
        {"WaterNight", "surfing, only at night", 2},
        {"WaterMorning", "surfing, only in the morning", 2},
        {"WaterAfternoon", "surfing, only in the afternoon", 2},
        {"WaterEvening", "surfing, only in the evening", 2},
        {"OldRod", "fishing with the Old Rod", 0},
        {"GoodRod", "fishing with the Good Rod", 0},
        {"SuperRod", "fishing with the Super Rod", 0},
        {"RockSmash", "smashing rocks", 50},
        {"HeadbuttLow", "headbutting trees (common trees)", 0},
        {"HeadbuttHigh", "headbutting trees (rare trees)", 0},
        {"BugContest", "Bug-Catching Contest", 21},
    };
    return infos;
}

EncounterWidget::TypeInfo EncounterWidget::type_info(const QString &name)
{
    for (const TypeInfo &info : type_infos())
        if (info.name == name)
            return info;
    return {name, "", -1}; //unknown, e.g. from a plugin
}

EncounterWidget::EncounterWidget(QJsonArray encounters_data, int index, QAbstractItemModel *species, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::EncounterWidget)
{
    ui->setupUi(this);
    this->encounters_data = encounters_data;
    this->index = index;
    this->species = species;

    //type of this widget, its step chance is looked up by name (both are separate hashes in Essentials)
    this->type_name = this->encounters_data.at(1).toObject().value("@types").toObject().value("dict_list").toArray().at(index).toArray().at(0).toObject().value("symbol_value").toString();
    int step_chance = 0;
    for (const QJsonValue &v : this->encounters_data.at(1).toObject().value("@step_chances").toObject().value("dict_list").toArray())
        if (v.toArray().at(0).toObject().value("symbol_value").toString() == type_name)
            step_chance = v.toArray().at(1).toInt();

    TypeInfo info = type_info(type_name);
    this->ui->group->setTitle(info.description.isEmpty() ? type_name : type_name + " – " + info.description);
    this->ui->spin_step_chance->setValue(step_chance);
    if (info.step_chance == 0 && step_chance == 0)
    {
        //fishing and headbutt do not happen while walking
        this->ui->label_step->setVisible(false);
        this->ui->spin_step_chance->setVisible(false);
    }

    connect(this->ui->spin_step_chance, &QSpinBox::valueChanged, this, [=]() { emit data_changed(); });
    this->update_slots();
}

EncounterWidget::~EncounterWidget()
{
    delete ui;
}

QString EncounterWidget::type()
{
    return this->type_name;
}

int EncounterWidget::step_chance()
{
    return this->ui->spin_step_chance->value();
}

QJsonArray EncounterWidget::add_slot_data(QJsonArray encounter)
{
    PBSFactory factory;
    EncounterSlot *w;
    for (int i = 0; i < this->ui->encounter_layout->count(); i++)
    {
        if (this->ui->encounter_layout->itemAt(i) == 0) continue;
        if ((w=dynamic_cast<EncounterSlot*>(this->ui->encounter_layout->itemAt(i)->widget())) != nullptr)
        {
            if (w->get_name().isEmpty()) continue; //no Pokemon chosen yet
            encounter = factory.encounter_add_mon(encounter, this->type(), w->get_name(), w->get_prob(), w->get_lv_from(), w->get_lv_to());
        }
    }
    return encounter;
}

EncounterSlot *EncounterWidget::add_slot(QJsonArray data)
{
    EncounterSlot *s = new EncounterSlot(data, this->species);
    this->ui->encounter_layout->addWidget(s);
    connect(s, &EncounterSlot::content_changed, this, [=](){ this->update_shares(); emit data_changed(); });
    connect(s, &EncounterSlot::slot_deleted, this, [=](){
        //the slot emitted this signal itself: delete it later
        this->ui->encounter_layout->removeWidget(s);
        s->hide();
        s->deleteLater();
        this->update_shares();
        emit data_changed();
    });
    return s;
}

void EncounterWidget::update_slots()
{
    QLayoutItem *item;
    while ( (item = this->ui->encounter_layout->takeAt(0)) != 0)
    {
        delete item->widget();
        delete item;
    }

    QJsonArray types = encounters_data.at(1).toObject().value("@types").toObject().value("dict_list").toArray().at(index).toArray().at(1).toArray();
    for (int i = 0; i < types.count(); i++)
        this->add_slot(types.at(i).toArray());
    this->update_shares();
}

//chance of every slot: its weight divided by the sum of the weights
void EncounterWidget::update_shares()
{
    QList<EncounterSlot*> slot_widgets;
    int total = 0;
    for (int i = 0; i < this->ui->encounter_layout->count(); i++)
        if (EncounterSlot *s = qobject_cast<EncounterSlot*>(this->ui->encounter_layout->itemAt(i)->widget()))
        {
            slot_widgets.append(s);
            total += s->get_prob();
        }
    for (EncounterSlot *s : slot_widgets)
        s->set_share(total > 0 ? 100.0 * s->get_prob() / total : 0);

    if (slot_widgets.isEmpty())
        this->ui->label_total->setText("No Pokémon yet: nothing will appear.");
    else
        this->ui->label_total->setText(QString("%1 Pokémon, total weight %2").arg(slot_widgets.count()).arg(total));
}


void EncounterWidget::on_button_add_slot_clicked()
{
    QJsonArray array;
    array.append(10); //weight
    array.append(PBSFactory().create_symbol(""));
    array.append(5); //from lv
    array.append(8); //to lvl
    EncounterSlot *s = this->add_slot(array);
    this->update_shares();
    s->setFocus();
    emit data_changed();
}


void EncounterWidget::on_button_remove_encounter_clicked()
{
    int answer = QMessageBox::question(this, "Remove encounter type", QString("Do you really want to remove \"%1\" with all its Pokémon?").arg(type_name));
    if (answer == QMessageBox::Yes)
        emit encounter_widget_deleted();
}
