#include "switchvariablewidget.h"
#include "ui_switchvariablewidget.h"

#include "RXIO2/rpgdb.h"

#include "listdialog.h"

#include <QJsonArray>
#include <QListView>

SwitchVariableWidget::SwitchVariableWidget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::SwitchVariableWidget)
{
    ui->setupUi(this);
    //thousands of entries: never measure every item for the size hint,
    //(text measuring of all entries made the event dialog open slowly)
    this->ui->comboBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    this->ui->comboBox->setMinimumContentsLength(24);
    if (QListView *view = qobject_cast<QListView*>(this->ui->comboBox->view()))
        view->setUniformItemSizes(true);
}

static QStringList numbered_names(const QJsonArray &names)
{
    QStringList list;
    list.reserve(names.count());
    for (int i = 1; i < names.count(); i++)
        list << QString("%1: %2").arg(i,4,10,QChar('0')).arg(names.at(i).toString());
    return list;
}

SwitchVariableWidget::~SwitchVariableWidget()
{
    delete ui;
}

void SwitchVariableWidget::setSwitchWidget(RPGDB *db)
{
    this->db = db;
    this->switch_widget = true;
    this->ui->comboBox->clear();
    this->ui->comboBox->addItems(numbered_names(db->get_switch_names()));
}

void SwitchVariableWidget::setVariableWidget(RPGDB *db)
{
    this->db = db;
    this->variable_widget = true;
    this->ui->comboBox->clear();
    this->ui->comboBox->addItems(numbered_names(db->get_variable_names()));
}

int SwitchVariableWidget::getValue()
{
    return this->ui->comboBox->currentIndex()+1;
}

QComboBox *SwitchVariableWidget::get_combo()
{
    return this->ui->comboBox;
}

void SwitchVariableWidget::on_toolButton_clicked()
{
    ListDialog *dialog = new ListDialog(db,0);
    if (switch_widget) dialog->switch_dialog();
    else if (variable_widget) dialog->variable_dialog();
    //else ... normal dialog without switch or variable

    dialog->setValue(this->ui->comboBox->currentIndex());
    connect(dialog, SIGNAL(ok_clicked(int)), this, SLOT(setValue_from_dialog(int)));
    dialog->show();
}

void SwitchVariableWidget::setValue_from_dialog(int value)
{
    if (this->switch_widget) this->setSwitchWidget(db); //update combo
    else if (this->variable_widget) this->setVariableWidget(db); //update combo
    //no else
    this->ui->comboBox->setCurrentIndex(value);
}

void SwitchVariableWidget::setValue(int value)
{
    //an id beyond the names (a project with fewer names than used ids) is kept:
    //it gets an entry without name instead of falling back to none
    QComboBox *combo = this->ui->comboBox;
    if (value > combo->count() && value <= 99999)
    {
        QStringList missing;
        for (int i = combo->count() + 1; i <= value; i++)
            missing << QString("%1: ").arg(i,4,10,QChar('0'));
        combo->addItems(missing);
    }
    combo->setCurrentIndex(value-1);
}
