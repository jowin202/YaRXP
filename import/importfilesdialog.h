#ifndef IMPORTFILESDIALOG_H
#define IMPORTFILESDIALOG_H

#include <QDialog>
#include <QHash>
#include <QList>

#include "eventreferencecheck.h"

namespace Ui {
class ImportFilesDialog;
}

/*
 * ImportFilesDialog – before maps are imported: which of the missing graphic/audio
 * files (and tileset graphics) are copied, prefixes for the copied graphics and sounds, and
 * whether the events are imported. Shows what the events refer to that differs here.
 */
class ImportFilesDialog : public QDialog
{
    Q_OBJECT

public:
    ImportFilesDialog(QString summary, QString details, QList<ImportFile> files, QWidget *parent = nullptr);
    ~ImportFilesDialog();

    bool import_events() const;

    //copies the checked files; returns the renames (target_dir + "\n" + old name -> new name)
    //for every copied or reused file whose name changed. Errors are appended to *errors.
    QHash<QString,QString> copy_files(QStringList *errors) const;

    //file name in this project for a file (prefix, free name if taken by another file)
    static QString target_name(const ImportFile &file, QString prefix, bool *reuse);

private:
    void update_names();
    QString prefix_for(const ImportFile &file) const; //graphics or sound prefix

    Ui::ImportFilesDialog *ui;
    QString details;
    QList<ImportFile> files;
};

#endif // IMPORTFILESDIALOG_H
