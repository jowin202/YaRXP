#include "encounterslot.h"
#include "ui_encounterslot.h"

#include <QCompleter>
#include <QLineEdit>
#include <QRegularExpression>

EncounterSlot::EncounterSlot(QJsonArray data, QAbstractItemModel *species, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::EncounterSlot)
{
    ui->setupUi(this);

    //species list with search: typing any part of the name or ID filters the list
    this->ui->combo_species->setModel(species);
    this->ui->combo_species->completer()->setCompletionMode(QCompleter::PopupCompletion);
    this->ui->combo_species->completer()->setFilterMode(Qt::MatchContains);
    this->ui->combo_species->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    this->ui->combo_species->lineEdit()->setPlaceholderText("Choose a Pokémon");
    this->setFocusProxy(this->ui->combo_species);

    QString id = data.at(1).toObject().value("symbol_value").toString();
    int index = this->ui->combo_species->findData(id);
    if (index >= 0)
        this->ui->combo_species->setCurrentIndex(index);
    else
        this->ui->combo_species->setEditText(id); //not in the list (or no list): keep the ID

    this->ui->spin_prob->setValue(data.at(0).toInt());
    this->ui->spin_lv_from->setValue(data.at(2).toInt());
    this->ui->spin_lv_to->setValue(data.at(3).toInt());

    connect(this->ui->spin_prob, &QSpinBox::valueChanged, this, [=](){ emit content_changed(); });
    connect(this->ui->spin_lv_from, &QSpinBox::valueChanged, this, [=](int value){
        if (this->ui->spin_lv_to->value() < value)
            this->ui->spin_lv_to->setValue(value); //the range must not be empty
        emit content_changed();
    });
    connect(this->ui->spin_lv_to, &QSpinBox::valueChanged, this, [=](int value){
        if (this->ui->spin_lv_from->value() > value)
            this->ui->spin_lv_from->setValue(value);
        emit content_changed();
    });
    connect(this->ui->combo_species, &QComboBox::currentTextChanged, this, [=](){ emit content_changed(); });
}

EncounterSlot::~EncounterSlot()
{
    delete ui;
}

//the species ID (e.g. PIDGEY)
QString EncounterSlot::get_name()
{
    QString text = this->ui->combo_species->currentText().trimmed();
    int index = this->ui->combo_species->findText(text);
    if (index >= 0)
        return this->ui->combo_species->itemData(index).toString();

    //typed by hand: "Name (ID)" or just the ID
    QRegularExpressionMatch m = QRegularExpression("\\(([A-Za-z0-9_]+)\\)$").match(text);
    if (m.hasMatch())
        return m.captured(1).toUpper();
    return text.toUpper().remove(' ');
}

int EncounterSlot::get_prob()
{
    return this->ui->spin_prob->value();
}

int EncounterSlot::get_lv_from()
{
    return this->ui->spin_lv_from->value();
}

int EncounterSlot::get_lv_to()
{
    return this->ui->spin_lv_to->value();
}

void EncounterSlot::set_share(double percent)
{
    this->ui->label_share->setText(QString::number(percent, 'f', percent < 10 ? 1 : 0) + " %");
}

void EncounterSlot::on_button_delete_clicked()
{
    emit slot_deleted();
}
