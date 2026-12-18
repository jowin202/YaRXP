#include "tilepickerdialog.h"
#include "ui_tilepickerdialog.h"

#include <QMouseEvent>
#include <QScrollBar>
#include "viewer/tilejumpbar.h"

TilePickerDialog::TilePickerDialog(RPGDB *db, int tileset_id, QImage source_tile, QString info, int current_id, QWidget *parent)
    : QDialog(parent), ui(new Ui::TilePickerDialog)
{
    ui->setupUi(this);

    this->ui->label_source_image->setPixmap(QPixmap::fromImage(source_tile.scaled(64, 64)));
    this->ui->label_info->setText(info);

    this->ui->tilesetView->setDB(db);
    this->ui->tilesetView->set_tileset(tileset_id);
    this->ui->tilesetView->setFixedWidth(256 + 2 * this->ui->tilesetView->frameWidth()
                                         + this->ui->tilesetView->verticalScrollBar()->sizeHint().width());
    if (current_id >= 48)
        this->ui->tilesetView->select_tile(current_id);

    //footer: selected tile, jump to an id or position
    TileJumpBar *bar = new TileJumpBar(this);
    bar->set_max_id(0x180 + 8 * ((this->ui->tilesetView->max_height - 32) / 32) - 1);
    bar->set_autotiles(true);
    bar->set_selected(current_id);
    this->ui->verticalLayout->insertWidget(this->ui->verticalLayout->indexOf(this->ui->tilesetView) + 1, bar);
    connect(bar, &TileJumpBar::jump, this, [=](int id) {
        this->ui->tilesetView->select_tile(id);
        this->id = id;
        this->ui->button_ok->setEnabled(true);
        bar->set_selected(id);
    });

    connect(this->ui->tilesetView, &TilesetView::selection_changed, this, [=](QList<int> data) {
        //data: width, height, ids; only the first tile counts
        if (data.count() < 3) return;
        this->id = data.at(2);
        this->ui->button_ok->setEnabled(true);
        bar->set_selected(this->id);
    });

    //a double click would open the tileset editor -> choose the tile instead
    this->ui->tilesetView->viewport()->installEventFilter(this);
}

TilePickerDialog::~TilePickerDialog()
{
    delete ui;
}

bool TilePickerDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this->ui->tilesetView->viewport() && event->type() == QEvent::MouseButtonDblClick)
    {
        if (this->id >= 0) this->accept();
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void TilePickerDialog::on_button_empty_clicked()
{
    this->id = 0;
    this->accept();
}

void TilePickerDialog::on_button_ok_clicked()
{
    if (this->id >= 0) this->accept();
}

void TilePickerDialog::on_button_cancel_clicked()
{
    this->id = -1;
    this->reject();
}
