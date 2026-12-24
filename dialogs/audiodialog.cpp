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
    this->setAttribute(Qt::WA_DeleteOnClose); //shown with show(), nothing else deletes it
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
    //the stored name (without extension) is the item's data
    QListWidgetItem *none = new QListWidgetItem("(None)");
    none->setData(Qt::UserRole, QString());
    this->ui->list->addItem(none);
    if (this->name.isEmpty())
        this->ui->list->setCurrentItem(none);

    QDir music_dir(this->directory);
    QStringList entries = music_dir.entryList(QDir::Filter::Files | QDir::Filter::NoDotAndDotDot, QDir::SortFlag::Name);
    for (const QString &entry : entries)
    {
        QListWidgetItem *item = new QListWidgetItem(entry);
        item->setData(Qt::UserRole, QFileInfo(entry).completeBaseName());
        this->ui->list->addItem(item);
        if (this->name == QFileInfo(entry).completeBaseName())
            this->ui->list->setCurrentItem(item);
    }

    //a file that is not in the folder (from the RTP, or missing): it stays
    //selected, so that OK keeps the name instead of doing nothing
    if (!this->name.isEmpty() && this->ui->list->currentItem() == nullptr)
    {
        QListWidgetItem *item = new QListWidgetItem(this->name + "  (not in the folder)");
        item->setData(Qt::UserRole, this->name);
        item->setData(Qt::UserRole + 1, true);
        item->setForeground(Qt::gray);
        item->setToolTip("The file is not in " + QDir::toNativeSeparators(this->directory) + ", maybe it comes from the RTP.");
        this->ui->list->insertItem(1, item);
        this->ui->list->setCurrentItem(item);
    }
}

void AudioDialog::on_button_ok_clicked()
{
    if (this->ui->list->currentItem() == 0)
        return; // do nothing

    //RMXP stores the file name without extension, "(None)" is ""
    QString file_name = this->ui->list->currentItem()->data(Qt::UserRole).toString();
    this->close();
    emit ok_clicked(file_name, this->ui->slider_volume->value(), this->ui->slider_pitch->value());
}

void AudioDialog::on_button_cancel_clicked()
{
    this->close();
}

void AudioDialog::on_button_play_clicked()
{
    if (this->ui->list->currentItem() == nullptr || this->ui->list->currentRow() == 0
            || this->ui->list->currentItem()->data(Qt::UserRole + 1).toBool())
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
    if (this->ui->list->currentItem() == nullptr || this->ui->list->currentRow() == 0
            || this->ui->list->currentItem()->data(Qt::UserRole + 1).toBool())
        return; //"(None)" and a missing file have no path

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
