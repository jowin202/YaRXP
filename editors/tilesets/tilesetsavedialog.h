#ifndef TILESETSAVEDIALOG_H
#define TILESETSAVEDIALOG_H

#include <QDialog>

#include "RXIO2/tilesetmapping.h"

namespace Ui {
class TilesetSaveDialog;
}

/*
 * TilesetSaveDialog – the question before a tileset image is overwritten: shows what
 * happens to the maps and events that use its tiles.
 */
class TilesetSaveDialog : public QDialog
{
    Q_OBJECT
public:
    struct Info
    {
        QString file_name;
        int old_rows, new_rows;
        QList<QPair<int, QString>> tilesets; //id and name of all tilesets with this image
        QString backup_dir;         //shown, relative to the project
        bool project_modified;      //there are other changes that get saved too
    };

    TilesetSaveDialog(const Info &info, const TilesetMapping &mapping, const QList<TilesetMapUse> &uses, QWidget *parent = nullptr);
    ~TilesetSaveDialog();

    bool wants_backup() const;

private:
    Ui::TilesetSaveDialog *ui;
};

#endif // TILESETSAVEDIALOG_H
