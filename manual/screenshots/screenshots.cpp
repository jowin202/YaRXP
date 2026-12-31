/*
 * Generates the screenshots of the manual (manual/images).
 * Built against all sources of YaRXP, see make_screenshots.sh.
 * Runs with QT_QPA_PLATFORM=offscreen, no window is shown.
 *
 * usage: screenshots <Greenvale dir> <OtherGame dir> <output dir>
 * The projects are created by demo/build_demo.sh. Nothing is saved.
 */
#include <QtWidgets>
#include <sstream>
#include <iostream>
#include <functional>
#define private public
#define protected public
#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "maptreewidget.h"
#include "viewer/mapview.h"
#include "editors/dataeditor.h"
#include "ui_dataeditor.h"
#include "events/eventdialog.h"
#include "ui_eventdialog.h"
#include "events/eventpage.h"
#include "ui_eventpage.h"
#include "events/eventcommanddialog.h"
#include "events/eventdslserializer.h"
#include "dialogs/mappropertiesdialog.h"
#include "dialogs/mapsizedialog.h"
#include "ui_mapsizedialog.h"
#include "dialogs/searcheventdialog.h"
#include "ui_searcheventdialog.h"
#include "dialogs/jsondialog.h"
#include "import/importdialog.h"
#include "ui_importdialog.h"
#include "import/importscreenshotdialog.h"
#include "ui_importscreenshotdialog.h"
#include "import/tilepickerdialog.h"
#include "import/screenshotmatcher.h"
#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgmapinfocontroller.h"
#include "RXIO2/rpgmapcontroller.h"

static QString out;

static void wait_ms(int ms)
{
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

static void wait_until(std::function<bool()> done, int timeout = 60000)
{
    QElapsedTimer t; t.start();
    while (!done() && t.elapsed() < timeout) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    wait_ms(100);
}

static void shot(QWidget *w, QString name, QSize size = QSize())
{
    if (size.isValid()) w->resize(size);
    w->show();
    wait_ms(300);
    w->grab().save(out + "/" + name + ".png");
    printf("%s\n", qPrintable(name));
}

static void menu_shot(QMenu *menu, QString name)
{
    menu->ensurePolished();
    menu->adjustSize();
    menu->grab().save(out + "/" + name + ".png");
    printf("%s\n", qPrintable(name));
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setStyle("Fusion");
    QCoreApplication::setOrganizationName("YaRXP-manual-screenshots"); //own settings
    QString project = argv[1], second = argv[2];
    out = argv[3];
    const int MAP = 1;

    // ---- main window -------------------------------------------------------
    MainWindow w;
    w.resize(1500, 900);
    w.open_project(project + "/Game.rxproj");
    w.show();
    wait_ms(300);
    w.ui->map_tree_widget->jump_to_item(MAP);
    wait_ms(500);
    w.ui->splitter->setSizes({260, 1240});
    //not part of the manual
    w.ui->actionPBS_Editor->setVisible(false);
    //layer 3: all layers fully visible
    w.ui->actionLayer3->trigger();
    wait_ms(300);
    shot(&w, "main_window");

    menu_shot(w.ui->menuFile, "menu_file");
    menu_shot(w.ui->menuEdit, "menu_edit");
    menu_shot(w.ui->menuView, "menu_view");
    menu_shot(w.ui->menuDraw, "menu_draw");
    menu_shot(w.ui->menuMap, "menu_map");
    menu_shot(w.ui->menuTools, "menu_editors");
    menu_shot(&w.ui->map_tree_widget->menu, "menu_maptree");

    // layer 1: the layers above are dimmed
    w.ui->actionLayer1->trigger();
    wait_ms(300);
    w.ui->mapView->grab().save(out + "/map_layer1.png");

    // event mode
    w.ui->actionEvents->trigger();
    MapView *view = w.ui->mapView;
    RPGMapController *mc = view->get_mc();
    QJsonObject events = mc->current_map()->object().value("@events").toObject();
    QJsonObject best_event = events.value("2").toObject(); //Elder Rowan
    QPoint ev_pos(best_event.value("@x").toInt(), best_event.value("@y").toInt());
    view->opt.marked_tile = ev_pos;
    view->scene()->update();
    view->centerOn(32 * ev_pos);
    wait_ms(300);
    shot(&w, "main_window_events");

    // ---- map properties ----------------------------------------------------
    RPGMapInfoController mic(&w.db);
    MapPropertiesDialog *props = new MapPropertiesDialog(&w.db, &mic, MAP);
    shot(props, "map_properties");
    props->close();

    // ---- map size ----------------------------------------------------------
    {
        MapSizeDialog size_dialog(MAP, mic.get_name(MAP), mc->current_map()->object(), w.db.get_map_references(MAP), view->map_image(1024));
        size_dialog.ui->spin_left->setValue(3);
        size_dialog.ui->spin_top->setValue(2);
        shot(&size_dialog, "map_size");
        size_dialog.close();
    }

    // ---- event dialog ------------------------------------------------------
    EventDialog *evd = new EventDialog(mc, best_event);
    shot(evd, "event_dialog", QSize(1000, 720));
    {
        QFile f(out + "/event_script.txt");
        f.open(QIODevice::WriteOnly);
        f.write(EventDslSerializer::toScript(best_event.value("@pages").toArray().at(0).toObject().value("@list").toArray()).toUtf8());
    }
    EventPage *page = evd->findChild<EventPage*>();
    page->ui->eventList->setCurrentRow(0);
    EventCommandDialog *cmd = new EventCommandDialog(page->ui->eventList, &w.db, mc, 0);
    shot(cmd, "event_command_dialog");
    cmd->close();
    evd->close();

    // ---- data editors ------------------------------------------------------
    const char *names[] = {"actors", "classes", "skills", "items", "weapons", "armors", "enemies", "troops",
                           "states", "animations", "tilesets", "commonevents", "system", "scripts"};
    for (int i = 0; i <= DataEditor::SCRIPTS; i++)
    {
        DataEditor *de = new DataEditor;
        de->setDB(&w.db);
        de->set_widget(i);
        shot(de, QString("editor_") + names[i], QSize(1300, 820));
        de->close();
    }

    // ---- search ------------------------------------------------------------
    SearchEventDialog *search = new SearchEventDialog(&w.db);
    search->ui->radio_text->setChecked(true);
    search->ui->line_text->setText("elder");
    search->ui->check_ignore_case->setChecked(true);
    search->show();
    search->on_button_ok_clicked();
    wait_ms(3000);
    shot(search, "search_dialog", QSize(900, 600));
    search->close();

    // ---- AI / JSON dialog --------------------------------------------------
    w.on_actionMap_JSON_triggered();
    wait_ms(300);
    if (w.json_dialog) { shot(w.json_dialog, "json_dialog", QSize(760, 600)); w.json_dialog->hide(); }

    // ---- import map ---------------------------------------------------------
    ImportDialog *imp = new ImportDialog(&w.db);
    imp->secondary_db = new RPGDB;
    imp->secondary_db->load_project(second);
    imp->ui->line_location->setText("/home/user/OtherGame/Game.rxproj");
    imp->list_maps();
    imp->ui->combo_tileset->setCurrentIndex(imp->ui->combo_tileset->findData(1));
    imp->resize(1500, 900);
    imp->show();
    wait_ms(300);
    if (imp->id_map.contains(1)) imp->ui->treeWidget->setCurrentItem(imp->id_map.value(1));
    wait_ms(500);
    imp->on_button_adjust_clicked();
    wait_until([&]{ return imp->ui->button_adjust->isEnabled(); }, 120000);
    shot(imp, "import_map");

    QJsonArray src_values = imp->map.value("@data").toObject().value("values").toArray();
    int src_w = imp->map.value("@width").toInt(), src_h = imp->map.value("@height").toInt();
    int src_id = src_values.at(12 + 8 * src_w + 1 * src_w * src_h).toInt(); //layer 2: a tree
    if (src_id < 48) src_id = src_values.at(12 + 8 * src_w).toInt();
    TilePickerDialog *picker = new TilePickerDialog(&w.db, 1, imp->source_tile_image(src_id),
        "Tile " + QString::number(src_id) + " (very similar) - choose the replacement.", imp->effective_id(src_id));
    shot(picker, "tile_picker", QSize(700, 700));
    picker->close();
    imp->close();

    // ---- import screenshot -------------------------------------------------
    // "screenshot": the North Road rendered with 16 px per tile and saved as JPEG
    w.ui->map_tree_widget->jump_to_item(3);
    wait_ms(500);
    QString screenshot = QDir(project + "/..").absoluteFilePath("north_road_screenshot.jpg");
    {
        QRectF rect = view->scene()->sceneRect();
        QImage img(rect.width(), rect.height(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::black);
        QPainter painter(&img);
        int layer = view->opt.layer;
        int mode = view->opt.mode;
        view->opt.layer = 2;
        view->opt.mode = MapView::PEN;
        view->scene()->render(&painter);
        view->opt.layer = layer;
        view->opt.mode = mode;
        painter.end();
        img.scaled(img.width() / 2, img.height() / 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
           .convertToFormat(QImage::Format_RGB32).save(screenshot, "JPG", 85);
    }
    ImportScreenshotDialog *sd = new ImportScreenshotDialog(&w.db);
    sd->ui->combo_tileset->setCurrentIndex(sd->ui->combo_tileset->findData(1));
    sd->screenshot = QImage(screenshot);
    sd->ui->line_path->setText(QFileInfo(screenshot).fileName());
    sd->ui->line_name->setText("North Road (imported)");
    sd->resize(1500, 900);
    sd->show();
    sd->on_button_detect_clicked();
    wait_until([&]{ return !sd->matcher; });
    sd->on_button_convert_clicked();
    wait_until([&]{ return !sd->matcher; });
    shot(sd, "import_screenshot");
    sd->close();

    w.hide();
    return 0;
}
