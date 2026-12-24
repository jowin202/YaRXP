#include "imagedialog.h"
#include <QFileInfo>
#include <QClipboard>
#include <QGuiApplication>
#include <QDesktopServices>
#include <QUrl>
#include "ui_imagedialog.h"

#include "RXIO2/rpgdb.h"

ImageDialog::ImageDialog(RPGDB *db, int mode, QString current_image_file, QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ImageDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose); //shown with show(), nothing else deletes it

    this->db = db;
    this->mode = mode;
    this->current = current_image_file;

    QPalette palette = this->ui->label_display->palette();
    palette.setColor(QPalette::Window, db->transparent);
    this->ui->label_display->setPalette(palette);



    QString title;
    switch (mode) {
    case EVENTPAGE:
        title = "Graphic";
        folder_name = db->character_dir;
        visible_hue = true;
        visible_options = true;
        break;
    case ANIMATIONS:
        title = "Animation Graphic";
        folder_name = db->animations_dir;
        visible_hue = true;
        break;
    case AUTOTILES:
        title = "Autotile Graphic";
        folder_name = db->autotiles_dir;
        break;
    case BATTLEBACKS:
        title = "Battleback Graphic";
        folder_name = db->battleback_dir;
        break;
    case BATTLERS:
        title = "Battlers Graphic";
        folder_name = db->battler_dir;
        visible_hue = true;
        break;
    case CHARACTERS:
        title = "Character Graphic";
        folder_name = db->character_dir;
        visible_hue = true;
        break;
    case FOGS:
        title = "Fog Graphic";
        folder_name = db->fogs_dir;
        visible_hue = true;
        visible_fog_options = true;
        visible_options = true;
        break;
    case ICONS:
        title = "Icon Graphic";
        folder_name = db->icons_dir;
        break;
    case PANOMRAMAS:
        title = "Panorama Graphic";
        folder_name = db->panoramas_dir;
        visible_hue = true;
        break;
    case PICTURES:
        title = "Picture Graphic";
        folder_name = db->pictures_dir;
        break;
    case TILESETS:
        title = "Tileset Graphic";
        folder_name = db->tileset_dir;
        break;
    case TITLES:
        title = "Title Graphic";
        folder_name = db->titles_dir;
        break;
    case TRANSITIONS:
        title = "Transition Graphic";
        folder_name = db->transitions_dir;
        break;
    case WINDOWSKINS:
        title = "Windowskin Graphic";
        folder_name = db->windowskins_dir;
        break;
    case GAMEOVERS:
        title = "Gameover Graphic";
        folder_name = db->gameovers_dir;
        break;
    }

    this->setWindowTitle(title);

    if (visible_hue == false)
        this->ui->group_hue->setVisible(false);

    if (visible_options == false)
        this->ui->group_options->setVisible(false);

    if (visible_fog_options == false)
    {
        this->ui->label_zoom->setVisible(false);
        this->ui->spin_zoom->setVisible(false);
        this->ui->label_sx->setVisible(false);
        this->ui->label_sy->setVisible(false);
        this->ui->spin_sx->setVisible(false);
        this->ui->spin_sy->setVisible(false);
    }

    this->update_image_list();
}

ImageDialog::~ImageDialog()
{
    delete ui;
}

void ImageDialog::set_hue(int hue)
{
    this->ui->slider_hue->setValue(hue);
    this->update_image();
}

void ImageDialog::set_fog_options(int fog_sx, int fog_sy, int fog_opacity, int fog_zoom, int fog_blend_type)
{
    this->ui->spin_sx->setValue(fog_sx);
    this->ui->spin_sy->setValue(fog_sy);
    this->ui->spin_opacity->setValue(fog_opacity);
    this->ui->spin_zoom->setValue(fog_zoom);
    this->ui->combo_blending->setCurrentIndex(fog_blend_type);
}

void ImageDialog::update_image_list()
{
    this->ui->list->clear();
    //the stored name (without extension) is the item's data
    QListWidgetItem *none = new QListWidgetItem("(None)");
    none->setData(Qt::UserRole, QString());
    this->ui->list->addItem(none);

    if (mode == EVENTPAGE)
    {
        QListWidgetItem *tileset = new QListWidgetItem("(Tileset)");
        tileset->setData(Qt::UserRole, QString("(Tileset)"));
        this->ui->list->addItem(tileset);
    }

    QDir pics_dir(folder_name);

    QStringList entries = pics_dir.entryList(QDir::Filter::NoFilter, QDir::SortFlag::Name);
    for (const QString &entry : entries)
    {
        if (entry == "." || entry == "..") continue;
        QListWidgetItem *item = new QListWidgetItem(entry);
        item->setData(Qt::UserRole, QFileInfo(entry).completeBaseName());
        this->ui->list->addItem(item);
        if (this->current == QFileInfo(entry).completeBaseName())
            this->ui->list->setCurrentItem(item);
    }

    if (this->ui->list->currentItem() != nullptr)
        return;
    if (this->current.isEmpty())
    {
        this->ui->list->setCurrentItem(none);
        return;
    }
    //a file that is not in the folder (from the RTP, or missing): it stays
    //selected, so that OK keeps the name instead of turning it into (None)
    QListWidgetItem *item = new QListWidgetItem(this->current + "  (not in the folder)");
    item->setData(Qt::UserRole, this->current);
    item->setData(Qt::UserRole + 1, true);
    item->setForeground(Qt::gray);
    item->setToolTip("The file is not in " + QDir::toNativeSeparators(folder_name) + ", maybe it comes from the RTP.");
    this->ui->list->insertItem(mode == EVENTPAGE ? 2 : 1, item);
    this->ui->list->setCurrentItem(item);
}

void ImageDialog::update_image()
{
    QImage new_img = current_img.copy();
    //format cannot be indexed or monochrome
    for (int y = 0; y < new_img.height(); y++)
    {
        for (int x = 0; x < new_img.width(); x++)
        {
            QColor col = new_img.pixelColor(x,y);
            if (col.alpha() == 0) continue;
            col.setHsv(col.hsvHue() + hue,col.saturation(), col.value());
            new_img.setPixelColor(x,y,col);
        }
    }

    this->ui->label_display->setPixmap(QPixmap::fromImage(new_img));
}

void ImageDialog::on_button_ok_clicked()
{

    this->close();
    if (this->mode == FOGS)
        emit ok_clicked_with_fog_options(this->ui->spin_sx->value(),
                                         this->ui->spin_sy->value(),
                                         this->ui->spin_opacity->value(),
                                         this->ui->spin_zoom->value(),
                                         this->ui->combo_blending->currentIndex());

    if (this->ui->list->currentItem() != 0)
    {
        emit ok_clicked(this->ui->list->currentItem()->data(Qt::UserRole).toString());

    if (this->visible_hue)
        emit ok_clicked_with_hue(this->ui->slider_hue->value());
    }

}

void ImageDialog::on_button_cancel_clicked()
{
    this->close();
}

void ImageDialog::on_button_copy_path_clicked()
{
    if (this->ui->list->currentItem() == nullptr || this->ui->list->currentRow() == 0)
        return; //"(None)" has no file
    if (this->mode == EVENTPAGE && this->ui->list->currentRow() == 1)
        return; //"(Tileset)" is not a file of this folder
    if (this->ui->list->currentItem()->data(Qt::UserRole + 1).toBool())
        return; //not in the folder

    QGuiApplication::clipboard()->setText(QDir::toNativeSeparators(QDir(this->folder_name).absoluteFilePath(this->ui->list->currentItem()->text())));
}

void ImageDialog::on_list_currentRowChanged(int currentRow)
{
    QListWidgetItem *item = this->ui->list->item(currentRow);
    if (item == nullptr || item->data(Qt::UserRole + 1).toBool())
        this->current_img = QImage(); //nothing, or not in the folder
    else
        this->current_img = QImage(this->folder_name + QDir::separator() + item->text()).convertToFormat(QImage::Format_ARGB32);
    this->update_image();
}

void ImageDialog::on_slider_hue_valueChanged(int value)
{
    this->hue = value;
    this->update_image();
}

void ImageDialog::on_list_itemDoubleClicked(QListWidgetItem *item)
{
    Q_UNUSED(item);
    this->on_button_ok_clicked();
}

void ImageDialog::on_button_open_folder_clicked()
{
    QString dir = this->folder_name;
    if (dir.isEmpty() || !QDir(dir).exists())
        return;
    //the system file manager (Finder, Explorer, the desktop's file manager on Linux)
    QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(dir).absolutePath()));
}
