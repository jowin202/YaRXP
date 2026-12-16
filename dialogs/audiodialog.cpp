#include "audiodialog.h"
#include <QFileInfo>
#include <QClipboard>
#include <QGuiApplication>
#include <QDesktopServices>
#include <QUrl>
#include "ui_audiodialog.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/fileopener.h"

AudioDialog::AudioDialog(RPGDB *db, QString name, int volume, int pitch, int mode, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::AudioDialog)
{
    ui->setupUi(this);
    player.setAudioOutput(&this->audio_out);
    connect(&player, &QMediaPlayer::errorOccurred, this, [=](QMediaPlayer::Error error, const QString &errorString){ qDebug() << error << errorString; });


    this->db = db;
    this->mode = mode;

    this->name = name;

    this->ui->slider_volume->setValue(volume);
    this->ui->slider_pitch->setValue(pitch);


    switch(mode)
    {
    case BGM:
        this->setWindowTitle("BGM");
        this->directory = db->bgm_dir;
        break;
    case BGS:
        this->setWindowTitle("BGS");
        this->directory = db->bgs_dir;
        break;
    case ME:
        this->setWindowTitle("ME");
        this->directory = db->me_dir;
        break;
    case SE:
        this->setWindowTitle("SE");
        this->directory = db->se_dir;
        break;
    }


    this->update_audio_list();
}

AudioDialog::~AudioDialog()
{
    delete ui;
}

void AudioDialog::update_audio_list()
{
    this->ui->list->clear();
    this->ui->list->addItem("(None)");
    QDir music_dir(this->directory);


    QStringList entries = music_dir.entryList(QDir::Filter::Files | QDir::Filter::NoDotAndDotDot, QDir::SortFlag::Name);
    for (QString entry : entries)
    {
        this->ui->list->addItem(entry);
        if (this->name == QFileInfo(entry).completeBaseName())
        {
            this->ui->list->setCurrentItem(this->ui->list->item(this->ui->list->count()-1));
        }
    }
}

void AudioDialog::on_button_ok_clicked()
{
    if (this->ui->list->currentItem() == 0)
        return; // do nothing

    //row 0 is "(None)", RMXP stores the file name without extension
    QString file_name = (this->ui->list->currentRow() == 0) ? QString("") : QFileInfo(this->ui->list->currentItem()->text()).completeBaseName();
    this->close();
    emit ok_clicked(file_name, this->ui->slider_volume->value(), this->ui->slider_pitch->value());
}

void AudioDialog::on_button_cancel_clicked()
{
    this->close();
}

void AudioDialog::on_button_play_clicked()
{
    if (this->ui->list->currentItem() == nullptr || this->ui->list->currentRow() == 0)
        return; //nothing to play

    player.setSource(QUrl::fromLocalFile(FileOpener(this->directory,this->ui->list->currentItem()->text()).get_audio()));
    player.play();
}

void AudioDialog::on_button_stop_clicked()
{
    player.stop();
}

void AudioDialog::on_button_copy_path_clicked()
{
    if (this->ui->list->currentItem() == nullptr || this->ui->list->currentRow() == 0)
        return; //"(None)" has no file

    QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(QDir(this->directory).absoluteFilePath(this->ui->list->currentItem()->text())));
}

void AudioDialog::on_list_doubleClicked(const QModelIndex &index)
{
    if (index.row() >= 0)
        this->on_button_ok_clicked();
}

void AudioDialog::on_button_open_folder_clicked()
{
    QString dir = this->directory;
    if (dir.isEmpty() || !QDir(dir).exists())
        return;
    //the system file manager (Finder, Explorer, the desktop's file manager on Linux)
    QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(dir).absolutePath()));
}
