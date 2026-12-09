#include "pbsimages.h"
#include "pbsdocument.h"

#include <QFileInfo>
#include <QDir>

PBSImages::PBSImages(QString graphics_dir) : dir(graphics_dir)
{
}

QString PBSImages::first_csv(QString text)
{
    return PBSDocument::split_csv(text).value(0).trimmed();
}

QPixmap PBSImages::load(QString relative)
{
    if (relative.isEmpty() || this->dir.isEmpty()) return QPixmap();
    if (this->cache.contains(relative)) return this->cache.value(relative);
    QPixmap pixmap;
    for (const QString &ext : {".png", ".PNG", ".gif", ".jpg", ".bmp"})
    {
        QString path = QDir(this->dir).filePath(relative + ext);
        if (QFileInfo::exists(path) && pixmap.load(path)) break;
    }
    this->cache.insert(relative, pixmap);
    return pixmap;
}

QPixmap PBSImages::pokemon(QString species, QString form, QString folder, bool female)
{
    QString base = "Pokemon/" + folder + "/" + species;
    QStringList tries;
    if (!form.isEmpty() && form != "0")
    {
        if (female) tries << base + "_" + form + "_female";
        tries << base + "_" + form;
    }
    if (female) tries << base + "_female";
    tries << base;
    for (const QString &t : tries)
    {
        QPixmap p = this->load(t);
        if (!p.isNull()) return p;
    }
    return QPixmap();
}

QPixmap PBSImages::pokemon_icon(QString species, QString form)
{
    QPixmap p = this->pokemon(species, form, "Icons");
    if (p.isNull()) return p;
    //icons have two frames side by side
    if (p.width() >= 2 * p.height()) return p.copy(0, 0, p.height(), p.height());
    return p;
}

QPixmap PBSImages::item(QString id)
{
    return this->load("Items/" + id);
}

QPixmap PBSImages::trainer(QString type)
{
    return this->load("Trainers/" + type);
}

QPixmap PBSImages::charset_frame(QString name)
{
    QPixmap p = this->load("Characters/" + name);
    if (p.isNull()) return p;
    return p.copy(0, 0, p.width() / 4, p.height() / 4);
}

QPixmap PBSImages::type_icon(int position)
{
    QPixmap p = this->load("UI/types");
    if (p.isNull() || position < 0) return QPixmap();
    int h = 28; //64x28 per type in Essentials v21.1
    if ((position + 1) * h > p.height()) return QPixmap();
    return p.copy(0, position * h, p.width(), h);
}

QList<QPair<QString, QPixmap>> PBSImages::for_section(QString base, const PBSSection &s)
{
    QList<QPair<QString, QPixmap>> out;
    auto add = [&out](QString caption, QPixmap p) { if (!p.isNull()) out.append(qMakePair(caption, p)); };

    if (base == "pokemon" || base == "pokemon_forms" || base == "pokemon_metrics" || base == "shadow_pokemon")
    {
        QStringList id = PBSDocument::split_csv(s.id);
        QString species = id.value(0).trimmed(), form = id.value(1).trimmed();
        bool female = id.value(2).trimmed() == "female";
        add("Front", this->pokemon(species, form, "Front", female));
        add("Back", this->pokemon(species, form, "Back", female));
        add("Front shiny", this->pokemon(species, form, "Front shiny", female));
        add("Back shiny", this->pokemon(species, form, "Back shiny", female));
        add("Icon", this->pokemon_icon(species, form));
        if (base == "pokemon" && !female)
        {
            QPixmap f = this->load("Pokemon/Front/" + species + "_female");
            add("Female", f);
        }
    }
    else if (base == "items")
        add("Icon", this->item(s.id.trimmed()));
    else if (base == "trainer_types")
    {
        add("Battle sprite", this->trainer(s.id.trimmed()));
        add("Charset", this->charset_frame("trainer_" + s.id.trimmed()));
    }
    else if (base == "trainers")
    {
        QString type = first_csv(s.id);
        add("Battle sprite", this->trainer(type));
        add("Charset", this->charset_frame("trainer_" + type));
    }
    else if (base == "types")
    {
        bool ok;
        int pos = s.value("IconPosition").trimmed().toInt(&ok);
        if (ok) add("Icon", this->type_icon(pos));
    }
    else if (base == "berry_plants")
        add("Berry tree", this->load("Characters/berrytree_" + s.id.trimmed()));
    else if (base == "metadata")
    {
        QString type = s.value("TrainerType").trimmed();
        if (!type.isEmpty()) add(type, this->trainer(type));
        for (const QString &key : {"WalkCharset", "RunCharset", "CycleCharset", "SurfCharset", "DiveCharset", "FishCharset", "SurfFishCharset"})
        {
            QString name = s.value(key).trimmed();
            if (!name.isEmpty()) add(QString(key).replace("Charset", ""), this->charset_frame(name));
        }
    }
    else if (!s.value("Type").isEmpty() && !s.value("PokemonNos").isEmpty()) //battle facility trainers
        add("Battle sprite", this->trainer(s.value("Type").trimmed()));
    return out;
}

QIcon PBSImages::list_icon(QString base, const PBSSection &s)
{
    QPixmap p;
    if (base == "pokemon" || base == "pokemon_forms" || base == "pokemon_metrics" || base == "shadow_pokemon")
    {
        QStringList id = PBSDocument::split_csv(s.id);
        p = this->pokemon_icon(id.value(0).trimmed(), id.value(1).trimmed());
    }
    else if (base == "items")
        p = this->item(s.id.trimmed());
    else if (base == "trainer_types")
        p = this->charset_frame("trainer_" + s.id.trimmed());
    else if (base == "trainers")
        p = this->charset_frame("trainer_" + first_csv(s.id));
    else if (base == "berry_plants")
        p = this->item(s.id.trimmed());
    return p.isNull() ? QIcon() : QIcon(p);
}
