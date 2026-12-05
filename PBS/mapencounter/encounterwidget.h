#ifndef ENCOUNTERWIDGET_H
#define ENCOUNTERWIDGET_H

#include <QWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QJsonObject>
#include <QMessageBox>
#include <QAbstractItemModel>

namespace Ui {
class EncounterWidget;
}

class EncounterSlot;

//one encounter type (Land, Water, ...) of a map with its Pokemon
class EncounterWidget : public QWidget
{
    Q_OBJECT

public:
    explicit EncounterWidget(QJsonArray encounters_data, int index, QAbstractItemModel *species, QWidget *parent = nullptr);
    ~EncounterWidget();

    //the encounter types of Pokemon Essentials
    struct TypeInfo { QString name; QString description; int step_chance; };
    static const QList<TypeInfo> &type_infos();
    static TypeInfo type_info(const QString &name);

    QString type();
    int step_chance();
    QJsonArray add_slot_data(QJsonArray encounter);

private slots:
    void update_slots();
    void update_shares();

    void on_button_add_slot_clicked();

    void on_button_remove_encounter_clicked();

signals:
    void data_changed();
    void encounter_widget_deleted();

private:
    EncounterSlot *add_slot(QJsonArray data);

    Ui::EncounterWidget *ui;
    QJsonArray encounters_data;
    int index;
    QString type_name;
    QAbstractItemModel *species;
};

#endif // ENCOUNTERWIDGET_H
