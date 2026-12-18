#include "importfilesdialog.h"
#include "ui_importfilesdialog.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QMessageBox>
#include <QRegularExpression>

static QByteArray hash_of(QString path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QByteArray();
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

ImportFilesDialog::ImportFilesDialog(QString summary, QString details, QList<ImportFile> files, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::ImportFilesDialog),
    details(details),
    files(files)
{
    ui->setupUi(this);
    ui->label_summary->setText(summary);
    ui->button_details->setVisible(!details.isEmpty());

    for (int i = 0; i < files.count(); i++)
    {
        const ImportFile &f = files.at(i);
        QTreeWidgetItem *item = new QTreeWidgetItem(ui->tree_files);
        item->setText(0, QFileInfo(f.source_path).fileName());
        item->setText(1, (f.graphic ? QString() : QString("Audio/")) + QDir(f.target_dir).dirName());
        item->setText(3, f.places);
        item->setToolTip(0, f.source_path);
        item->setToolTip(3, f.places);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, Qt::Checked);
        item->setData(0, Qt::UserRole, i);
    }
    ui->tree_files->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->tree_files->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    ui->tree_files->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    ui->tree_files->setVisible(!files.isEmpty());
    ui->label_files->setVisible(!files.isEmpty());
    ui->button_all->setVisible(!files.isEmpty());
    ui->button_none->setVisible(!files.isEmpty());

    bool any_graphic = false, any_audio = false;
    for (const ImportFile &f : files) { any_graphic |= f.graphic; any_audio |= !f.graphic; }
    ui->label_prefix->setVisible(any_graphic);
    ui->line_prefix->setVisible(any_graphic);
    ui->label_prefix_audio->setVisible(any_audio);
    ui->line_prefix_audio->setVisible(any_audio);

    //file names must stay valid
    for (QLineEdit *line : {ui->line_prefix, ui->line_prefix_audio})
    {
        line->setValidator(new QRegularExpressionValidator(QRegularExpression("[^/\\\\:*?\"<>|]*"), this));
        connect(line, &QLineEdit::textChanged, this, &ImportFilesDialog::update_names);
    }
    connect(ui->button_all, &QPushButton::clicked, this, [this]() {
        for (int i = 0; i < ui->tree_files->topLevelItemCount(); i++) ui->tree_files->topLevelItem(i)->setCheckState(0, Qt::Checked);
    });
    connect(ui->button_none, &QPushButton::clicked, this, [this]() {
        for (int i = 0; i < ui->tree_files->topLevelItemCount(); i++) ui->tree_files->topLevelItem(i)->setCheckState(0, Qt::Unchecked);
    });
    connect(ui->button_details, &QPushButton::clicked, this, [this]() {
        QMessageBox box(QMessageBox::Information, "Import Maps", "What the events refer to that is different in this project:", QMessageBox::Ok, this);
        box.setDetailedText(this->details);
        box.exec();
    });
    this->update_names();
}

ImportFilesDialog::~ImportFilesDialog()
{
    delete ui;
}

bool ImportFilesDialog::import_events() const
{
    return ui->check_events->isChecked();
}

QString ImportFilesDialog::prefix_for(const ImportFile &file) const
{
    return file.graphic ? ui->line_prefix->text() : ui->line_prefix_audio->text();
}

QString ImportFilesDialog::target_name(const ImportFile &file, QString prefix, bool *reuse)
{
    QString suffix = "." + QFileInfo(file.source_path).suffix();
    QString base = prefix + file.name;
    QString name = base;
    QByteArray source_hash;
    for (int i = 2; ; i++)
    {
        QString path = QDir(file.target_dir).filePath(name + suffix);
        if (!QFile::exists(path))
        {
            *reuse = false;
            return name;
        }
        if (source_hash.isEmpty()) source_hash = hash_of(file.source_path);
        if (hash_of(path) == source_hash)
        {
            *reuse = true; //the same file is already here
            return name;
        }
        name = QString("%1_%2").arg(base).arg(i);
    }
}

void ImportFilesDialog::update_names()
{
    for (int i = 0; i < ui->tree_files->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *item = ui->tree_files->topLevelItem(i);
        const ImportFile &f = this->files.at(item->data(0, Qt::UserRole).toInt());
        bool reuse;
        QString prefix = this->prefix_for(f);
        QString name = target_name(f, prefix, &reuse);
        item->setText(2, name + (reuse ? "  (same file exists)" : name != prefix + f.name ? "  (name taken)" : ""));
    }
}

QHash<QString,QString> ImportFilesDialog::copy_files(QStringList *errors) const
{
    QHash<QString,QString> renames;
    for (int i = 0; i < ui->tree_files->topLevelItemCount(); i++)
    {
        QTreeWidgetItem *item = ui->tree_files->topLevelItem(i);
        if (item->checkState(0) != Qt::Checked) continue;
        const ImportFile &f = this->files.at(item->data(0, Qt::UserRole).toInt());
        bool reuse;
        QString name = target_name(f, this->prefix_for(f), &reuse);
        if (!reuse)
        {
            QString path = QDir(f.target_dir).filePath(name + "." + QFileInfo(f.source_path).suffix());
            if (!QFile::copy(f.source_path, path))
            {
                errors->append("Could not copy " + f.source_path);
                continue;
            }
        }
        if (name != f.name)
            renames.insert(f.target_dir + "\n" + f.name, name);
    }
    return renames;
}
