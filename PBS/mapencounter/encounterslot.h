#ifndef ENCOUNTERSLOT_H
#define ENCOUNTERSLOT_H

#include <QWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QJsonObject>
#include <QAbstractItemModel>

namespace Ui {
class EncounterSlot;
}

//one Pokemon of an encounter type: species, weight and level range
class EncounterSlot : public QWidget
{
    Q_OBJECT

public:
    //species: list of all Pokemon (text "Name (ID)", Qt::UserRole the ID), shared by all slots
    explicit EncounterSlot(QJsonArray data, QAbstractItemModel *species, QWidget *parent = nullptr);
    ~EncounterSlot();

    QString get_name();
    int get_prob();
    int get_lv_from();
    int get_lv_to();
    void set_share(double percent);

signals:
    void content_changed();
    void slot_deleted();

private slots:
    void on_button_delete_clicked();

private:
    Ui::EncounterSlot *ui;
};

#endif // ENCOUNTERSLOT_H
