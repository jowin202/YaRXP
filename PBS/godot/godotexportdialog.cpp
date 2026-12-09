#include "godotexportdialog.h"
#include "ui_godotexportdialog.h"

#include "godotexporter.h"
#include "RXIO2/rpgdb.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QMessageBox>
#include <QSettings>
#include <QUrl>

GodotExportDialog::GodotExportDialog(RPGDB *db, QWidget *parent)
    : QDialog(parent), ui(new Ui::GodotExportDialog), db(db)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose);

    QSettings settings;
    this->ui->edit_target->setText(settings.value(settings_key("target")).toString());
    this->ui->check_maps->setChecked(settings.value(settings_key("maps"), true).toBool());
    this->ui->check_pbs->setChecked(settings.value(settings_key("pbs"), true).toBool());
    this->ui->check_graphics->setChecked(settings.value(settings_key("graphics"), true).toBool());
    this->ui->check_audio->setChecked(settings.value(settings_key("audio"), true).toBool());
    this->ui->check_scripts->setChecked(settings.value(settings_key("scripts"), true).toBool());
    this->ui->spin_width->setValue(settings.value(settings_key("width"), 512).toInt());
    this->ui->spin_height->setValue(settings.value(settings_key("height"), 384).toInt());
    this->ui->progress->setValue(0);

    connect(this->ui->edit_target, &QLineEdit::textChanged, this, &GodotExportDialog::update_buttons);
    this->update_buttons();
}

GodotExportDialog::~GodotExportDialog()
{
    delete ui;
}

//per project, so every game remembers its own Godot folder
QString GodotExportDialog::settings_key(QString name)
{
    return "godot_export/" + QString(QDir(this->db->project_dir).absolutePath().toUtf8().toBase64()) + "/" + name;
}

void GodotExportDialog::update_buttons()
{
    bool has_target = !this->ui->edit_target->text().trimmed().isEmpty();
    this->ui->button_export->setEnabled(has_target && !this->running && !this->db->project_dir.isEmpty());
    this->ui->button_open->setEnabled(has_target && QDir(this->ui->edit_target->text().trimmed()).exists());
    this->ui->button_close->setEnabled(!this->running);
}

void GodotExportDialog::on_button_browse_clicked()
{
    QString start = this->ui->edit_target->text().trimmed();
    if (start.isEmpty()) start = QDir::homePath();
    QString dir = QFileDialog::getExistingDirectory(this, "Godot project folder (created or updated)", start);
    if (!dir.isEmpty())
        this->ui->edit_target->setText(dir);
}

void GodotExportDialog::on_button_open_clicked()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(this->ui->edit_target->text().trimmed()));
}

void GodotExportDialog::closeEvent(QCloseEvent *event)
{
    if (this->running) event->ignore(); //the exporter still uses this dialog
    else QDialog::closeEvent(event);
}

void GodotExportDialog::on_button_close_clicked()
{
    if (!this->running)
        this->close();
}

void GodotExportDialog::on_button_export_clicked()
{
    if (this->db->project_dir.isEmpty())
    {
        QMessageBox::information(this, "Godot Export", "Please open a project first.");
        return;
    }

    GodotExporter::Options opt;
    opt.target = this->ui->edit_target->text().trimmed();
    opt.maps = this->ui->check_maps->isChecked();
    opt.pbs = this->ui->check_pbs->isChecked();
    opt.graphics = this->ui->check_graphics->isChecked();
    opt.audio = this->ui->check_audio->isChecked();
    opt.scripts = this->ui->check_scripts->isChecked();
    opt.overwrite_project = this->ui->check_overwrite_project->isChecked();
    opt.screen_width = this->ui->spin_width->value();
    opt.screen_height = this->ui->spin_height->value();

    //a non-empty folder which is no Godot project: ask before writing into it
    QDir target(opt.target);
    if (target.exists() && !target.isEmpty() && !target.exists("project.godot"))
    {
        auto answer = QMessageBox::question(this, "Godot Export",
            QDir::toNativeSeparators(opt.target) + "\nis not empty and contains no Godot project. Export into it anyway?");
        if (answer != QMessageBox::Yes) return;
    }

    QSettings settings;
    settings.setValue(settings_key("target"), opt.target);
    settings.setValue(settings_key("maps"), opt.maps);
    settings.setValue(settings_key("pbs"), opt.pbs);
    settings.setValue(settings_key("graphics"), opt.graphics);
    settings.setValue(settings_key("audio"), opt.audio);
    settings.setValue(settings_key("scripts"), opt.scripts);
    settings.setValue(settings_key("width"), opt.screen_width);
    settings.setValue(settings_key("height"), opt.screen_height);

    this->ui->log->clear();
    this->ui->progress->setValue(0);
    this->running = true;
    this->update_buttons();
    this->ui->group_options->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);

    GodotExporter exporter(this->db, opt);
    exporter.log = [this](QString message) {
        this->ui->log->appendPlainText(message);
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    };
    exporter.progress = [this](int done, int total) {
        this->ui->progress->setMaximum(qMax(1, total));
        this->ui->progress->setValue(done);
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    };
    bool ok = exporter.run();

    QApplication::restoreOverrideCursor();
    this->running = false;
    this->ui->group_options->setEnabled(true);
    this->update_buttons();
    if (ok)
        this->ui->progress->setValue(this->ui->progress->maximum());
    else
        QMessageBox::critical(this, "Godot Export", "The export failed, see the log.");
}
