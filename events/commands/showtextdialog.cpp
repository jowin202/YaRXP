#include "showtextdialog.h"
#include "ui_showtextdialog.h"

#include <QFontDatabase>

ShowTextDialog::ShowTextDialog(QWidget *parent, int code) :
    QWidget(parent),
    ui(new Ui::ShowTextDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose); //shown with show(), nothing else deletes it
    if (code == 108 || code == 408)
    {
        this->setWindowTitle("Comment");
    }
    else if (code == 355 || code == 655)
    {
#ifdef Q_OS_MACOS
        QFont font(QFontDatabase::systemFont(QFontDatabase::FixedFont));
#else
        QFont font;
        font.setFamily("Monospace");
#endif
        this->ui->plainTextEdit->setFont(font);
        this->setWindowTitle("Script");
    }
    this->ui->plainTextEdit->setFocus();
}

ShowTextDialog::~ShowTextDialog()
{
    delete ui;
}

void ShowTextDialog::setString(QString text)
{
    this->ui->plainTextEdit->setPlainText(text);
}


void ShowTextDialog::on_button_ok_clicked()
{
    this->close();
    emit ok_clicked(this->ui->plainTextEdit->toPlainText());
}

void ShowTextDialog::on_button_cancel_clicked()
{
    this->close();
}
