#include "weatherdialog.h"
#include "ui_weatherdialog.h"

#include <QRadioButton>

WeatherDialog::WeatherDialog(QJsonArray parameters, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::WeatherDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose); //shown with show(), nothing else deletes it


    if (parameters.at(0).toInt() == 0)
        this->ui->radio_none->setChecked(true);
    else if (parameters.at(0).toInt() == 1)
        this->ui->radio_rain->setChecked(true);
    else if (parameters.at(0).toInt() == 2)
        this->ui->radio_storm->setChecked(true);
    else if (parameters.at(0).toInt() == 3)
        this->ui->radio_snow->setChecked(true);
    else
    {
        //## POKEMON ESSENTIALS ONLY: the names of its types 4-8, shown only if the command has one
        static const QStringList essentials = { "Blizzard", "Sandstorm", "Heavy Rain", "Sun", "Fog" };
        this->other_type = parameters.at(0).toInt();
        int i = this->other_type - 4;
        QString name = (i >= 0 && i < essentials.count()) ? essentials.at(i) + " (Essentials)" : QString("Type %1").arg(this->other_type);
        this->radio_other = new QRadioButton(name, this->ui->groupBox);
        this->ui->gridLayout->addWidget(this->radio_other, 2, 0, 1, 2);
        this->radio_other->setChecked(true);
    }

    if(parameters.at(0).toInt() > 0)
    {
        this->ui->slider_power->setEnabled(true);
        this->ui->spin_power->setEnabled(true);
    }
    this->ui->spin_power->setValue(parameters.at(1).toInt());
    this->ui->spin_time->setValue(parameters.at(2).toInt());


}

WeatherDialog::~WeatherDialog()
{
    delete ui;
}

void WeatherDialog::on_button_cancel_clicked()
{
    this->close();
}


void WeatherDialog::on_button_ok_clicked()
{
    QJsonArray p;
    if (this->ui->radio_none->isChecked())
        p.append(0);
    else if (this->ui->radio_rain->isChecked())
        p.append(1);
    else if (this->ui->radio_storm->isChecked())
        p.append(2);
    else if (this->ui->radio_snow->isChecked())
        p.append(3);
    else if (this->radio_other != nullptr && this->radio_other->isChecked())
        p.append(this->other_type);
    else
        p.append(0);

    p.append(this->ui->spin_power->value());
    p.append(this->ui->spin_time->value());


    this->close();
    emit ok_clicked(p);
}

