#include "editscripts.h"
#include "ui_editscripts.h"
#include "highlighter.h"

#include <QFontDatabase>
#include <QMessageBox>
#include <QRegularExpression>
#include <QScopedValueRollback>

#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgeditorcontroller.h"

EditScripts::EditScripts(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::EditScripts)
{
    ui->setupUi(this);

#ifdef Q_OS_MACOS
    this->ui->textEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
#else
    this->ui->textEdit->setFontFamily("Monospace");
#endif
    highlighter = new Highlighter(this->ui->textEdit->document());

    connect(this->ui->textEdit, SIGNAL(textChanged()), this, SLOT(save()));
}

EditScripts::~EditScripts()
{
    delete ui;
    delete highlighter;
}

void EditScripts::setEC(RPGEditorController *ec)
{
    this->ec = ec;
    connect(ec, &RPGEditorController::current_script_changed, this, [=](){
        QJsonArray array = ec->get_script_by_id(ec->current_script);
        if (array.count() == 3)
        {
            int uncompressed_size = array.at(0).toInt();

            QByteArray buffer;
            buffer = buffer.prepend(uncompressed_size&0xFF);
            uncompressed_size >>= 8;
            buffer = buffer.prepend(uncompressed_size&0xFF);
            uncompressed_size >>= 8;
            buffer = buffer.prepend(uncompressed_size&0xFF);
            uncompressed_size >>= 8;
            buffer = buffer.prepend(uncompressed_size&0xFF);

            //showing it must not write it back (recompressed) into the database,
            //and plain text: setText guesses and could take a script for HTML
            QScopedValueRollback<bool> guard(this->loading, true);
            this->ui->textEdit->setPlainText(QString::fromUtf8(qUncompress(buffer + QByteArray::fromBase64(array.at(2).toVariant().toByteArray()))));
        }
    });
}

void EditScripts::export_all_scripts()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Choose Script Export Location", ec->get_db()->project_dir);
    if (dir.isEmpty())
        return;

    if (!dir.endsWith(QDir::separator()))
        dir += QDir::separator();

    int script_num = 0;
    QStringList failed;
    while (true)
    {
        QJsonArray array = ec->get_script_by_id(script_num);
        if (array.count() < 3)
            break; //probably not the best solution but it works


        int uncompressed_size = array.at(0).toInt();

        QByteArray buffer;
        buffer = buffer.prepend(uncompressed_size&0xFF);
        uncompressed_size >>= 8;
        buffer = buffer.prepend(uncompressed_size&0xFF);
        uncompressed_size >>= 8;
        buffer = buffer.prepend(uncompressed_size&0xFF);
        uncompressed_size >>= 8;
        buffer = buffer.prepend(uncompressed_size&0xFF);

        QString script_name = QString(QByteArray::fromBase64(array.at(1).toVariant().toByteArray()));
        QString script_content = qUncompress(buffer + QByteArray::fromBase64(array.at(2).toVariant().toByteArray()));

        //a script name can contain characters that a file name cannot ("Part 1/2")
        script_name.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"), "_");
        QFile f(dir+QString("%1_%2.rb").arg(++script_num,3,10, QChar('0')).arg(script_name));
        if (!f.open(QIODevice::WriteOnly) || f.write(script_content.toUtf8()) < 0)
            failed << QDir::toNativeSeparators(f.fileName());
        f.close();
    }
    if (!failed.isEmpty())
        QMessageBox::warning(this, "Export Scripts", QString("%1 of %2 scripts could not be written:\n\n%3")
                             .arg(failed.count()).arg(script_num).arg(failed.mid(0, 10).join('\n')));
}

void EditScripts::save()
{
    if (this->loading)
        return;
    QJsonArray array = ec->get_script_by_id(ec->current_script);
    if (array.count() < 3)
        return; //no script shown
    QByteArray data = qCompress(this->ui->textEdit->toPlainText().toUtf8());
    int size = 0;
    size |= (data.at(0)&0xFF);
    size <<= 8;
    size |= (data.at(1)&0xFF);
    size <<= 8;
    size |= (data.at(2)&0xFF);
    size <<= 8;
    size |= (data.at(3)&0xFF);
    data = data.remove(0,4);

    array.removeAt(0);
    array.insert(0,size);

    array.removeAt(2);
    array.insert(2,QString(data.toBase64()));
    ec->set_object_by_id(RPGDB::SCRIPTS,ec->current_script,array);
}


