#ifndef PBSIMAGES_H
#define PBSIMAGES_H

#include <QString>
#include <QPixmap>
#include <QIcon>
#include <QHash>
#include <QList>
#include <QPair>

struct PBSSection;

/*
 * PBSImages – finds the graphics of Essentials v21.1 belonging to PBS entries:
 * Graphics/Pokemon/{Front,Back,Front shiny,Back shiny,Icons}/SPECIES[_form][_female].png,
 * Graphics/Items/ITEM.png, Graphics/Trainers/TYPE.png, Graphics/Characters/trainer_TYPE.png,
 * Graphics/UI/types.png (IconPosition), Graphics/Characters/berrytree_BERRY.png.
 */
class PBSImages
{
public:
    PBSImages(QString graphics_dir);

    //images shown above the form of an entry: (caption, image)
    QList<QPair<QString, QPixmap>> for_section(QString base, const PBSSection &s);
    //small icon for the entry list (null if none)
    QIcon list_icon(QString base, const PBSSection &s);

    QPixmap pokemon(QString species, QString form, QString folder, bool female = false);
    QPixmap pokemon_icon(QString species, QString form = QString());
    QPixmap item(QString id);
    QPixmap trainer(QString type);
    QPixmap charset_frame(QString name);
    QPixmap type_icon(int position);

private:
    QPixmap load(QString relative_without_extension);
    static QString first_csv(QString text);

    QString dir;
    QHash<QString, QPixmap> cache;
};

#endif // PBSIMAGES_H
