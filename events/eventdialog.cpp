#include "eventdialog.h"
#include "ui_eventdialog.h"

#include "eventpage.h"
#include "RXIO2/rpgmapcontroller.h"
#include "RXIO2/rpgdb.h"
#include "dialogs/jsondialog.h"

#include <QMessageBox>


EventDialog::EventDialog(RPGMapController *mc, QJsonObject event, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::EventDialog)
{
    ui->setupUi(this);

    this->event = event;
    this->mc = mc;
    this->map_id = mc->get_current_map_id();

    /*
    //for Debugging
    QJsonObject event_copy = QJsonObject(event);
    event_copy.remove("@name");
    event_copy.remove("@x");
    event_copy.remove("@y");
    event_copy.remove("@id");
    QCryptographicHash hash(QCryptographicHash::Sha3_256);
    hash.addData(QJsonDocument(event_copy).toJson(QJsonDocument::Compact));
    qDebug() << hash.result().toHex();
    */


    this->setWindowTitle(QString("YaRXP - Event %1").arg(event.value("@id").toInt(),3,10,QChar('0')));
    QJsonArray pages = event.value("@pages").toArray();

    for (int i = 0; i < pages.count(); i++)
    {
        this->ui->tab_widget->addTab(new EventPage(pages.at(i).toObject(), mc), QString());
    }

    this->ui->line_name->setText(event.value("@name").toString());

    this->do_numbers_of_tabs_right();
}

EventDialog::~EventDialog()
{
    delete ui;
}

void EventDialog::do_numbers_of_tabs_right()
{
    for (int i = 0; i < this->ui->tab_widget->count(); i++)
    {
        this->ui->tab_widget->setTabText(i,QString::number(i+1));
    }

    if (this->ui->tab_widget->count() <= 1) this->ui->button_delete->setEnabled(false);
    else this->ui->button_delete->setEnabled(true);

}

void EventDialog::set_page(int page)
{
    if (page < this->ui->tab_widget->count())
        this->ui->tab_widget->setCurrentIndex(page);
}

void EventDialog::on_button_new_clicked()
{
    int pos = this->ui->tab_widget->addTab(new EventPage(mc), QString()); //empty
    this->do_numbers_of_tabs_right();
    this->ui->tab_widget->setCurrentIndex(pos);
}

void EventDialog::on_button_delete_clicked()
{
    if (this->ui->tab_widget->count() > 1)
    {
        this->ui->tab_widget->removeTab(this->ui->tab_widget->currentIndex());
        this->do_numbers_of_tabs_right();
    }
}

void EventDialog::on_button_ok_clicked()
{
    this->on_button_apply_clicked();
    this->close();
}

void EventDialog::on_button_cancel_clicked()
{
    this->close();
}

void EventDialog::on_button_apply_clicked()
{
    bool is_current_map = (mc->current_map_is_valid() && mc->get_current_map_id() == this->map_id);
    QJsonDocument *map = mc->getDB()->get_mapfile_by_id(this->map_id);
    if (map == nullptr)
    {
        QMessageBox::warning(this, "Event", "The map of this event does not exist anymore.");
        return;
    }

    if (is_current_map)
        emit ok_clicked(); //first do this for undo-redo

    QJsonArray pages;
    for (int i = 0; i < this->ui->tab_widget->count(); i++)
    {
        pages.append(((EventPage*)this->ui->tab_widget->widget(i))->getPage());
    }
    this->event.insert("@pages", pages);
    this->event.insert("@name", this->ui->line_name->text());
    int id = this->event.value("@id").toInt();

    QJsonObject map_object = map->object();
    QJsonObject events = map_object.value("@events").toObject();
    events.insert(QString::number(id), this->event);
    map_object.insert("@events", events);
    map->setObject(map_object);

    this->do_numbers_of_tabs_right();
}

void EventDialog::on_button_copy_clicked()
{
    QJsonDocument doc(((EventPage*)this->ui->tab_widget->currentWidget())->getPage());
    QSettings settings;
    settings.setValue("copied_event_page", doc.toJson(QJsonDocument::Compact));
}


void EventDialog::on_button_paste_clicked()
{
    QSettings settings;
    QByteArray json = settings.value("copied_event_page").toByteArray();

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError) return;

    this->ui->tab_widget->insertTab(this->ui->tab_widget->currentIndex(), new EventPage(doc.object(), mc), QString());
    this->do_numbers_of_tabs_right();
}



QJsonObject EventDialog::current_event()
{
    QJsonObject event = this->event;
    QJsonArray pages;
    for (int i = 0; i < this->ui->tab_widget->count(); i++)
        pages.append(((EventPage*)this->ui->tab_widget->widget(i))->getPage());
    event.insert("@pages", pages);
    event.insert("@name", this->ui->line_name->text());
    return event;
}

void EventDialog::set_pages(QJsonArray pages)
{
    while (this->ui->tab_widget->count() > 0)
    {
        QWidget *page = this->ui->tab_widget->widget(0);
        this->ui->tab_widget->removeTab(0);
        page->deleteLater();
    }
    for (int i = 0; i < pages.count(); i++)
        this->ui->tab_widget->addTab(new EventPage(pages.at(i).toObject(), mc), QString());
    this->do_numbers_of_tabs_right();
    this->ui->tab_widget->setCurrentIndex(0);
}

void EventDialog::on_button_json_clicked()
{
    JsonDialog dialog(JsonDialog::EVENT, this->current_event(), [=](QJsonObject obj) -> QString {
        QJsonArray pages;
        if (obj.contains("@pages"))
        {
            if (!obj.value("@pages").isArray() || obj.value("@pages").toArray().isEmpty())
                return "@pages has to be a non-empty array.";
            pages = JsonDialog::normalize_event(obj).value("@pages").toArray();
        }
        else if (obj.contains("@list"))
        {
            //a single page: replaces the current page
            QJsonArray current = this->current_event().value("@pages").toArray();
            int index = qMax(0, this->ui->tab_widget->currentIndex());
            current.replace(index, JsonDialog::normalize_page(obj));
            pages = current;
        }
        else
            return "The JSON has to be an event (with @pages) or a single event page (with @list).";

        this->set_pages(pages);
        if (obj.contains("@name"))
            this->ui->line_name->setText(obj.value("@name").toString());
        return QString();
    }, this);
    dialog.exec();
}
