#include "pbseditor.h"
#include "ui_pbseditor.h"

#include "PBS/mapconnection/mapconnectiondialog.h"
#include "PBS/mapencounter/mapencounterdialog.h"
#include "PBS/trainers/trainereditor.h"
#include "PBS/godot/godotexportdialog.h"

PBSEditor::PBSEditor(RPGDB *db, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::PBSEditor)
{
    ui->setupUi(this);
    this->db = db;
}

PBSEditor::~PBSEditor()
{
    delete ui;
}

void PBSEditor::on_button_mapConnection_clicked()
{
    MapConnectionDialog *d = new MapConnectionDialog(db);
    this->close();
    d->show();
}


void PBSEditor::on_button_mapencounter_clicked()
{
    MapEncounterDialog *d = new MapEncounterDialog(db);
    this->close();
    d->show();
}



void PBSEditor::on_button_trainer_editor_clicked()
{
    TrainerEditor *d = new TrainerEditor(db);
    this->close();
    d->show();
}


void PBSEditor::on_button_godot_export_clicked()
{
    GodotExportDialog *d = new GodotExportDialog(db);
    this->close();
    d->show();
}
