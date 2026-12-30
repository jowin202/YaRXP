#include "fileopener.h"

//The name as a filter for QDir, which finds the file whatever its case is. [ * ? are wildcards
//there: "Town [old]" would not find itself, "Tree*" any file that starts with Tree
static QString literal(const QString &name)
{
    QString filter;
    for (QChar c : name)
        filter += (c == '[' || c == '*' || c == '?') ? QString("[%1]").arg(c) : QString(c);
    return filter;
}

FileOpener::FileOpener(QString path, QString name)
{
    this->path = path;
    this->name = name;
    this->filter = literal(name);
}

QString FileOpener::get_existing_directory()
{
    QDir dir(path);
    QFileInfoList files = dir.entryInfoList(QStringList(filter), QDir::NoDotAndDotDot | QDir::Dirs);
    if (files.length() == 0) return QString();

    QString fullpath = files.at(0).absoluteFilePath();
    if (!fullpath.endsWith(QDir::separator()))
        fullpath += QDir::separator();

    return fullpath;
}

QString FileOpener::get_existing_directory_or_create_it()
{
    QDir dir(path);
    QFileInfoList files = dir.entryInfoList(QStringList(filter), QDir::NoDotAndDotDot | QDir::Dirs);
    QString fullpath;

    if (files.length() == 0)
    {
        if (path.endsWith(QDir::separator()))
            fullpath = path + name;
        else
            fullpath = path + QDir::separator() + name;
        QDir().mkdir(fullpath);
    }
    else
    {
        fullpath = files.at(0).absoluteFilePath();
        if (!fullpath.endsWith(QDir::separator()))
            fullpath += QDir::separator();
    }

    return fullpath;
}

QImage FileOpener::get_image()
{
    QDir dir(path);
    QStringList filters = { filter, filter + ".jpg", filter + ".png" };
    QFileInfoList files = dir.entryInfoList(filters, QDir::NoDotAndDotDot | QDir::Files);


    if (files.length() == 0) return QImage();

    QString fullpath = files.at(0).absoluteFilePath();

    return QImage(fullpath);
}

QString FileOpener::get_image_path()
{
    QDir dir(path);
    QStringList filters = { filter, filter + ".jpg", filter + ".png" };
    QFileInfoList files = dir.entryInfoList(filters, QDir::NoDotAndDotDot | QDir::Files);


    if (files.length() == 0) return "";

    QString fullpath = files.at(0).absoluteFilePath();

    return fullpath;
}

QString FileOpener::get_audio()
{
    QDir dir(path);
    QStringList filters = { filter, filter + ".wav", filter + ".mp3", filter + ".ogg", filter + ".mid" };
    QFileInfoList files = dir.entryInfoList(filters, QDir::NoDotAndDotDot | QDir::Files);


    if (files.length() == 0) return "";

    QString fullpath = files.at(0).absoluteFilePath();

    return fullpath;
}

QString FileOpener::get_existing_file()
{
    QDir dir(path);
    QFileInfoList files = dir.entryInfoList(QStringList(filter), QDir::NoDotAndDotDot | QDir::Files);


    if (files.length() == 0) return QString();

    QString fullpath = files.at(0).absoluteFilePath();

    return fullpath;
}
