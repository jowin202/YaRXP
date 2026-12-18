#include "tilejumpbar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QKeyEvent>
#include <QRegularExpression>

TileJumpBar::TileJumpBar(QWidget *parent) : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    this->label = new QLabel(this);
    this->label->setWordWrap(true);
    this->label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(this->label, 1);

    this->edit = new QLineEdit(this);
    this->edit->setPlaceholderText("id or x,y");
    this->edit->setToolTip("Jump to a tile: its id (e.g. 1044) or its position in the tileset (e.g. 4,82), then Enter");
    this->edit->setFixedWidth(90);
    this->edit->installEventFilter(this); //Enter jumps, it must not trigger the OK button of the dialog
    connect(this->edit, &QLineEdit::textChanged, this, [=](){
        if (this->error.isEmpty()) return;
        this->error.clear();
        this->update_text();
    });
    layout->addWidget(this->edit);

    QPushButton *button = new QPushButton("Go", this);
    button->setAutoDefault(false);
    button->setToolTip(this->edit->toolTip());
    connect(button, &QPushButton::clicked, this, &TileJumpBar::go);
    layout->addWidget(button);

    this->update_text();
}

QString TileJumpBar::describe(int id)
{
    if (id < 0) return "–";
    if (id < 48) return "empty";
    if (id < 0x180) return QString("autotile %1").arg(id / 48);
    int index = id - 0x180;
    return QString("%1 (x %2, y %3)").arg(id).arg(index % 8).arg(index / 8);
}

void TileJumpBar::set_selected(int id)
{
    this->selected = id;
    this->error.clear();
    this->update_text();
}

void TileJumpBar::update_text()
{
    //id in the first line, position in the tileset below
    QString text;
    if (this->selected >= 0x180)
        text = QString("Selected: %1<br>x: %2, y: %3").arg(this->selected)
                .arg((this->selected - 0x180) % 8).arg((this->selected - 0x180) / 8);
    else
        text = "Selected: " + describe(this->selected);
    if (!this->error.isEmpty()) text += "<br><span style='color:#c00'>" + this->error.toHtmlEscaped() + "</span>";
    this->label->setText(text);
}

bool TileJumpBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == this->edit && event->type() == QEvent::KeyPress)
    {
        int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter)
        {
            this->go();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TileJumpBar::go()
{
    QString text = this->edit->text().trimmed();
    if (text.isEmpty()) return;

    int id = -1;
    QRegularExpressionMatch xy = QRegularExpression("^(\\d+)\\s*[,;\\s]\\s*(\\d+)$").match(text);
    bool ok = false;
    if (xy.hasMatch())
    {
        int x = xy.captured(1).toInt(), y = xy.captured(2).toInt();
        if (x < 8) id = 0x180 + 8 * y + x;
    }
    else
    {
        int value = text.toInt(&ok);
        if (ok) id = value;
    }

    bool valid = (id >= 0x180 && id <= this->max_id)
            || (this->autotiles && id >= 48 && id < 0x180 && id % 48 == 0);
    if (!valid)
    {
        int rows = (this->max_id - 0x17f) / 8;
        this->error = QString("\"%1\" is no tile of this tileset (ids 384–%2, x 0–7, y 0–%3)")
                .arg(text).arg(this->max_id).arg(qMax(0, rows - 1));
        this->update_text();
        return;
    }
    this->error.clear();
    emit jump(id);
}
