#include "mainwindow.h"
#include <QDebug>
#include <QApplication>
#include <QIcon>


#include <QList>


int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName("jowin202");
    QCoreApplication::setOrganizationDomain("github.com/jowin202");
    QCoreApplication::setApplicationName("YaRXP");
    //window icon for all windows (Linux needs it, Windows/macOS get the icon from .ico/.icns too)
    a.setWindowIcon(QIcon(":/icons/icons/yarxp.svg"));

    MainWindow w;
    if (argc > 1)
    {
        w.open_project(QString(argv[1]));
    }
    w.show_with_last_state();


    return a.exec();

}
