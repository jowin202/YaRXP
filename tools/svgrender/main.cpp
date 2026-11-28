// Renders an SVG file into PNG files of the given sizes, using Qt's SVG plugin
// (same renderer as the application itself).
//
// usage: svgrender <input.svg> <output dir> <size> [<size> ...]
//        writes <output dir>/<size>.png

#include <QGuiApplication>
#include <QImageReader>
#include <QImage>
#include <QDir>
#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (argc < 4)
    {
        fprintf(stderr, "usage: svgrender <input.svg> <output dir> <size> [<size> ...]\n");
        return 2;
    }

    QDir out(QString::fromLocal8Bit(argv[2]));
    for (int i = 3; i < argc; i++)
    {
        int size = QString(argv[i]).toInt();
        if (size <= 0)
        {
            fprintf(stderr, "invalid size: %s\n", argv[i]);
            return 2;
        }

        QImageReader reader(QString::fromLocal8Bit(argv[1]));
        reader.setScaledSize(QSize(size, size));
        QImage img = reader.read();
        if (img.isNull())
        {
            fprintf(stderr, "could not render %s: %s\n", argv[1], qPrintable(reader.errorString()));
            return 1;
        }

        QString path = out.filePath(QString("%1.png").arg(size));
        if (!img.save(path))
        {
            fprintf(stderr, "could not write %s\n", qPrintable(path));
            return 1;
        }
    }
    return 0;
}
