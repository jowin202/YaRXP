#ifndef EVENTDIALOG_H
#define EVENTDIALOG_H

#include <QKeyEvent>
#include <QWidget>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonValue>
#include <QJsonArray>
#include <QSettings>
//#include <QCryptographicHash>
#include "eventpage.h"

class RPGMapController;


namespace Ui {
class EventDialog;
}

class EventDialog : public QWidget
{
    Q_OBJECT

public:
    explicit EventDialog(RPGMapController *mc, QJsonObject event, QWidget *parent = nullptr);
    ~EventDialog();
    void keyPressEvent(QKeyEvent *event)
    {
        //if(event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        //    this->on_button_ok_clicked();
        if (event->key() == Qt::Key_Escape)
            this->on_button_cancel_clicked();
    }

signals:
    void ok_clicked();

public slots:
    void do_numbers_of_tabs_right();
    void set_page(int page);

private slots:
    void on_button_new_clicked();
    void on_button_delete_clicked();
    void on_button_ok_clicked();
    void on_button_cancel_clicked();
    void on_button_apply_clicked();

    void on_button_copy_clicked();

    void on_button_paste_clicked();

    void on_button_json_clicked();

private:
    QJsonObject current_event(); //event with the (not yet applied) state of the dialog
    void set_pages(QJsonArray pages);

    Ui::EventDialog *ui;
    QJsonObject event;
    RPGMapController *mc;
    int map_id; //the map this event belongs to, the map view might show another map when applying
};

#endif // EVENTDIALOG_H
