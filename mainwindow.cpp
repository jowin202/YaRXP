#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/rpgeditorcontroller.h"
#include "RXIO2/iorgssad.h"
#include "RXIO2/rpgmapcontroller.h"

#include "export/aiexporter.h"

#include "PBS/pbseditor.h" //## POKEMON ESSENTIALS ONLY
#include "dialogs/searcheventdialog.h"
#include "dialogs/jsondialog.h"
#include "dialogs/mapsizedialog.h"
#include "RXIO2/rpgmapinfocontroller.h"
#include "RXIO2/rxexception.h"


#include <QDebug>
#include <QToolButton>
#include <QActionGroup>
#include <QtMath>
#include <QApplication>
#include <QRegularExpression>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    this->ui->map_tree_widget->setDB(&this->db);
    this->ui->mapView->setDB(&this->db);
    this->db.mc = this->ui->mapView->get_mc(); //for editor controller

    connect(this->ui->mapView, SIGNAL(zoom_in()), this, SLOT(zoom_in()));
    connect(this->ui->mapView, SIGNAL(zoom_out()), this, SLOT(zoom_out()));
    connect(this->ui->mapView, SIGNAL(one_tile_selected(int)), this->ui->tilesetView, SLOT(select_tile(int)));
    connect(this->ui->mapView, SIGNAL(mouse_over_coordinates(int,int)), this, SLOT(show_current_coordinates(int,int)));
    connect(this->ui->mapView, SIGNAL(jump_to_map(int)), this->ui->map_tree_widget, SLOT(jump_to_item(int)));

    this->ui->tilesetView->setDB(&this->db);
    connect(this->ui->tilesetView, SIGNAL(selection_changed(QList<int>)), this->ui->mapView, SLOT(set_brush(QList<int>)));

    //the tileset image editor writes the maps itself, nothing may be pending or import old tile ids later
    connect(&this->db, &RPGDB::tileset_edit_started, this, [=]() { if (this->json_dialog) this->json_dialog->close(); });
    connect(&this->db, &RPGDB::tileset_image_changed, this, [=](const QList<int> &tilesets) {
        if (!tilesets.contains(this->ui->tilesetView->current_id)) return;
        this->ui->tilesetView->set_tileset(this->ui->tilesetView->current_id);
        const QList<int> brush = this->ui->mapView->get_brush(); //has the new tile ids already
        if (brush.length() > 2) this->ui->tilesetView->select_tile(brush.at(2));
    });

    this->ui->splitter->setSizes(QList<int>({3, 3}));

    connect(this->ui->map_tree_widget, SIGNAL(on_map_selected(int)), this, SLOT(change_map(int)));
    connect(this->ui->map_tree_widget, &MapTreeWidget::map_about_to_be_deleted, this->ui->mapView, &MapView::forget_map);

    //dialog does not support two keyboard shortcuts
    this->ui->actionDelete->setShortcuts({
        QKeySequence(Qt::Key_Delete),
        QKeySequence(Qt::Key_Backspace)
    });

    this->layergroup = new QActionGroup(this);
    this->layergroup->addAction(this->ui->actionLayer1);
    this->layergroup->addAction(this->ui->actionLayer2);
    this->layergroup->addAction(this->ui->actionLayer3);

    this->modegroup = new QActionGroup(this);
    this->modegroup->addAction(this->ui->actionPen);
    this->modegroup->addAction(this->ui->actionSelect);
    this->modegroup->addAction(this->ui->actionFlood_Fill);
    this->modegroup->addAction(this->ui->actionEvents);

    this->viewgroup = new QActionGroup(this);
    this->viewgroup->addAction(this->ui->actionCurrent_Layers_and_below);
    this->viewgroup->addAction(this->ui->actionAll_Layers);

    //the toolbar follows the mode of the map view
    connect(this->ui->mapView, &MapView::mode_changed, this, [=](int mode) {
        QAction *action = mode == MapView::SELECT ? this->ui->actionSelect
                        : mode == MapView::EVENT ? this->ui->actionEvents
                        : mode == MapView::FLOOD ? this->ui->actionFlood_Fill
                        : this->ui->actionPen;
        action->setChecked(true);
    });

    this->ui->actionLayer1->setChecked(true);
    this->ui->actionPen->setChecked(true);
    this->ui->actionAll_Layers->setChecked(true);


    //project files can be dropped on the window: the filter sees the drag on every child widget
    //(map tree, map view, ...) before that widget handles it
    this->setAcceptDrops(true);
    qApp->installEventFilter(this);

    //quitting on macOS (Cmd+Q, Dock) does not always close the window first
    connect(qApp, &QCoreApplication::aboutToQuit, this, [=](){ if (this->isVisible()) this->save_window_state(); });

    //Must be here as columns are set in QtCreator->MainWindow file.
    this->ui->map_tree_widget->hideColumn(1);
    this->ui->map_tree_widget->hideColumn(2);

    this->update_essentials_actions(); //## POKEMON ESSENTIALS ONLY
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::open_project(QString project_path)
{
    QFileInfo fi(project_path);

    if (project_path.isEmpty() || !fi.exists() || !fi.isFile())
        return;

    //editors and dialogs of the old project would write their data into the new one
    this->close_project_windows();

    //the map view holds pointers into the old project
    this->ui->mapView->close_map(true);

    try
    {
        //RXIO2
        this->db.load_project(fi.absoluteDir().path());
    }
    catch (const RXException &e)
    {
        QMessageBox::critical(this, "Error", "Could not open project:\n" + e.message());
    }

    this->update_window_title();
    this->update_essentials_actions(); //## POKEMON ESSENTIALS ONLY
    this->ui->map_tree_widget->list_maps();
}

bool MainWindow::open_in_new_instance(QString project_path)
{
    if (this->db.project_dir.isEmpty())
        return false;

    //the same project twice would overwrite each other's changes
    if (QDir::cleanPath(QFileInfo(project_path).absolutePath()) == QDir::cleanPath(QDir(this->db.project_dir).absolutePath()))
    {
        this->ui->statusbar->showMessage("This project is already open", 3000);
        return true;
    }

    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {QFileInfo(project_path).absoluteFilePath()}))
        QMessageBox::critical(this, "Error", "Could not start a new instance for\n" + QDir::toNativeSeparators(project_path));
    return true;
}

bool MainWindow::save_project()
{
    this->ui->mapView->commit_selection(); //lifted tiles are not in the map data otherwise
    try
    {
        this->db.save_project();
        this->ui->statusbar->showMessage("Project saved", 3000);
        return true;
    }
    catch (const RXException &e)
    {
        QMessageBox::critical(this, "Error", "Could not save project:\n" + e.message());
        return false;
    }
}

bool MainWindow::maybe_save()
{
    this->ui->mapView->commit_selection();
    if (!this->db.is_modified())
        return true;

    auto reply = QMessageBox::question(
        this,
        tr("Save Changes?"),
        tr("Do you want to save your changes to the current project?"),
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
        QMessageBox::Yes);

    if (reply == QMessageBox::Yes)
        return this->save_project();
    return reply == QMessageBox::No;
}

void MainWindow::update_window_title()
{
    if (this->db.project_dir.isEmpty())
        this->setWindowTitle("YaRXP");
    else
        this->setWindowTitle("YaRXP - " + QDir::toNativeSeparators(QDir::cleanPath(this->db.project_dir)));
}

void MainWindow::change_map(int id)
{
    this->ui->mapView->set_map(id);

    QJsonDocument *doc;
    if ( (doc = this->db.get_mapfile_by_id(id)) != 0)
    this->ui->tilesetView->set_tileset(doc->object().value("@tileset_id").toInt());
}

void MainWindow::on_actionLayer1_triggered()
{
    this->ui->mapView->set_layer(0);
}

void MainWindow::on_actionLayer2_triggered()
{
    this->ui->mapView->set_layer(1);
}

void MainWindow::on_actionLayer3_triggered()
{
    this->ui->mapView->set_layer(2);
}

void MainWindow::on_actionEvents_triggered()
{
    this->ui->actionPen->setChecked(false);
    this->ui->actionSelect->setChecked(false);
    this->ui->mapView->set_mode(MapView::EVENT);
}

void MainWindow::close_project_windows()
{
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *window : windows)
        if (window != this && window->isVisible())
            window->close();
}

void MainWindow::on_actionClose_Project_triggered()
{
    if (this->db.project_dir.isEmpty())
        return;

    //pending AI changes first, the PBS editor asks about its own changes
    if (this->json_dialog)
        this->json_dialog->close();
    if (this->pbs_editor && !this->pbs_editor->close())
        return;
    if (!this->maybe_save())
        return;

    this->close_project_windows();
    this->ui->mapView->close_map(true);
    this->ui->map_tree_widget->clear_maps();
    this->ui->tilesetView->clear_tileset();
    this->db.close_project(); //drops all data of the project
    this->ui->statusbar->clearMessage();
    this->update_window_title();
    this->update_essentials_actions(); //## POKEMON ESSENTIALS ONLY
}

void MainWindow::on_actionOpen_triggered()
{
    QSettings settings;
    QString dir = settings.value("lastopened").toString();
    if (dir.isEmpty())
        dir = QDir::homePath();

    QString name = QFileDialog::getOpenFileName(this, "Choose Project", dir, "RPG Maker Project Files (*.rxproj *.rgssad *.rxdata);;");
    if (name.isEmpty())
        return;
    this->open_project_file(name);
}

void MainWindow::open_project_file(QString name)
{
    QSettings settings;
    QFileInfo fi(name);
    if (!fi.exists() || !fi.isFile())
        return;
    QString export_dir = fi.dir().absolutePath() + QDir::separator();
    settings.setValue("lastopened", export_dir);

    if (name.toLower().endsWith("rgssad") && !QFile(export_dir + "Game.rxproj").exists())
    {
        if (!this->extract_rgssad(name, export_dir))
            return;
        name = export_dir + "Game.rxproj";
    }

    //a project is open already: the new one gets its own instance, this one stays as it is
    if (this->open_in_new_instance(name))
        return;

    this->open_project(name);
}

QStringList MainWindow::dropped_project_files(const QMimeData *mime)
{
    QStringList files;
    if (mime == nullptr || !mime->hasUrls()) return files;
    for (const QUrl &url : mime->urls())
    {
        if (!url.isLocalFile()) continue;
        QFileInfo fi(url.toLocalFile());
        QString suffix = fi.suffix().toLower();
        if (fi.isFile() && (suffix == "rxproj" || suffix == "rgssad" || suffix == "rxdata"))
            files.append(fi.absoluteFilePath());
        else if (fi.isDir() && QFileInfo::exists(QDir(fi.absoluteFilePath()).filePath("Game.rxproj")))
            files.append(QDir(fi.absoluteFilePath()).filePath("Game.rxproj")); //the project folder
    }
    //one file per project folder (e.g. Game.rxproj and Game.rgssad dropped together)
    QStringList result;
    QSet<QString> dirs;
    for (const QString &file : files)
        if (!dirs.contains(QFileInfo(file).absolutePath()))
        {
            dirs.insert(QFileInfo(file).absolutePath());
            result.append(file);
        }
    return result;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop)
    {
        QWidget *widget = qobject_cast<QWidget*>(watched);
        QDropEvent *drop = static_cast<QDropEvent*>(event);
        if (widget != nullptr && widget->window() == this && !dropped_project_files(drop->mimeData()).isEmpty())
        {
            drop->acceptProposedAction();
            if (event->type() == QEvent::Drop)
            {
                //several projects: the first one here (if none is open), the others in new instances
                const QStringList files = dropped_project_files(drop->mimeData());
                QTimer::singleShot(0, this, [=](){ for (const QString &file : files) this->open_project_file(file); });
            }
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::on_actionPen_triggered()
{
    this->ui->mapView->set_mode(MapView::PEN);
    this->ui->actionPen->setChecked(true); // if activated per signal, pen should be selected in gui
}

void MainWindow::on_actionSelect_triggered()
{
    this->ui->mapView->set_mode(MapView::SELECT);
}

void MainWindow::on_actionCut_triggered()
{
    this->ui->mapView->do_cut();
}

void MainWindow::on_actionCopy_triggered()
{
    //if (this->ui->map_tree_widget->hasFocus())
    {
        //this->ui->map_tree_widget->copy_map();
    }
    //else if (this->ui->mapView->hasFocus())
    {
        this->ui->mapView->do_copy();
    }
}

void MainWindow::on_actionPaste_triggered()
{
    //if (this->ui->map_tree_widget->hasFocus())
    {
        //this->ui->map_tree_widget->paste_map();
    }
    //else if (this->ui->mapView->hasFocus())
    {
        this->ui->mapView->do_paste();
    }
}

void MainWindow::on_actionDelete_triggered()
{
    if (this->ui->map_tree_widget->hasFocus())
    {
        this->ui->map_tree_widget->delete_map();
    }
    else if (this->ui->mapView->hasFocus())
    {
        this->ui->mapView->do_delete();
    }
}

void MainWindow::on_actionSet_Starting_Position_triggered()
{
    this->ui->mapView->do_set_start();
}

void MainWindow::on_actionFlood_Fill_triggered()
{
    //click: fill the area of equal tiles with the brush (of the tileset), right click picks tiles like the pen
    this->ui->mapView->set_mode(MapView::FLOOD);
}



void MainWindow::on_actionAll_Layers_triggered()
{
    this->ui->mapView->set_current_and_below(false);
}

void MainWindow::on_actionCurrent_Layers_and_below_triggered()
{
    this->ui->mapView->set_current_and_below(true);
}

void MainWindow::on_actionImport_RGSSAD_triggered()
{
    QSettings settings;
    QString dir = settings.value("lastopened").toString();
    if (dir.isEmpty())
        dir = QDir::homePath();

    QString name = QFileDialog::getOpenFileName(this, "Choose Project", dir, "RGSSAD File (*.rgssad);;");
    QFileInfo fi(name);
    if (name.isEmpty() || !fi.exists() || !fi.isFile())
        return;

    QString export_dir = fi.dir().absolutePath() + QDir::separator();
    settings.setValue("lastopened", export_dir);

    if (!this->extract_rgssad(name, export_dir))
        return;

    if (this->open_in_new_instance(export_dir + "Game.rxproj"))
        return;

    this->open_project(export_dir + "Game.rxproj");
}

bool MainWindow::extract_rgssad(QString archive, QString output_dir)
{
    try
    {
        IORGSSAD rgssad_file(archive, output_dir);
        return true;
    }
    catch (const RXException &e)
    {
        QMessageBox::critical(this, "Error", "Could not extract archive:\n" + e.message());
        return false;
    }
}

void MainWindow::show_current_coordinates(int x, int y)
{
    this->ui->statusbar->showMessage(QString("x: %1, y: %2").arg(x,3,10,QChar('0')).arg(y,3,10,QChar('0')));
}

void MainWindow::on_actionActors_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::ACTORS);
    da->show();
}

void MainWindow::on_actionClasses_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::CLASSES);
    da->show();
}

void MainWindow::on_actionSkills_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::SKILLS);
    da->show();
}

void MainWindow::on_actionItem_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::ITEMS);
    da->show();
}

void MainWindow::on_actionWeapons_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::WEAPONS);
    da->show();
}

void MainWindow::on_actionArmors_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::ARMORS);
    da->show();
}

void MainWindow::on_actionEnemies_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::ENEMIES);
    da->show();
}

void MainWindow::on_actionTroops_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::TROOPS);
    da->show();
}

void MainWindow::on_actionStates_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::STATES);
    da->show();
}

void MainWindow::on_actionAnimations_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::ANIMATIONS);
    da->show();
}

void MainWindow::on_actionTileset_Editor_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::TILESETS);
    da->show();
}

void MainWindow::on_actionCommon_Scripts_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::COMMONEVENTS);
    da->show();
}

void MainWindow::on_actionSystem_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::SYSTEM);
    da->show();
}

void MainWindow::on_actionScripting_Editor_triggered()
{
    DataEditor *da = new DataEditor;
    da->setDB(&this->db);
    da->set_widget(DataEditor::SCRIPTS);
    da->show();
}

void MainWindow::on_actionSave_triggered()
{
    this->save_project();
}

void MainWindow::show_with_last_state()
{
    QSettings settings;
    QByteArray geometry = settings.value("window/geometry").toByteArray();
    if (geometry.isEmpty() || !this->restoreGeometry(geometry))
    {
        this->showMaximized();
        return;
    }
    this->restoreState(settings.value("window/state").toByteArray());
    QByteArray splitter = settings.value("window/splitter").toByteArray();
    if (!splitter.isEmpty()) this->ui->splitter->restoreState(splitter);
    if (settings.contains("window/zoom")) this->ui->slider_scale->setValue(settings.value("window/zoom").toInt());
    this->show(); //restoreGeometry keeps maximized / full screen
}

void MainWindow::save_window_state()
{
    QSettings settings;
    settings.setValue("window/geometry", this->saveGeometry());
    settings.setValue("window/state", this->saveState());
    settings.setValue("window/splitter", this->ui->splitter->saveState());
    settings.setValue("window/zoom", this->ui->slider_scale->value());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    //before anything else: the window still has its size and position here
    this->save_window_state();

    //import pending AI changes first, so they are part of the save
    if (this->json_dialog)
        this->json_dialog->close();
    //the PBS editor asks about its own unsaved changes
    if (this->pbs_editor && !this->pbs_editor->close())
    {
        event->ignore();
        return;
    }

    if (this->maybe_save())
    {
        event->accept();
        //other top level windows (editors, dialogs) would keep the application running without a way to save
        QApplication::quit();
    }
    else
        event->ignore();
}

void MainWindow::on_actionshift_up_triggered()
{
    this->ui->mapView->shift(MapView::UP, 1);
}

void MainWindow::on_actionShift_Down_triggered()
{
    this->ui->mapView->shift(MapView::DOWN, 1);
}

void MainWindow::on_actionShift_right_triggered()
{
    this->ui->mapView->shift(MapView::RIGHT, 1);
}

void MainWindow::on_actionShift_left_triggered()
{
    this->ui->mapView->shift(MapView::LEFT, 1);
}

void MainWindow::on_actionChange_Map_Size_triggered()
{
    RPGMapController *mc = this->ui->mapView->get_mc();
    if (!mc->current_map_is_valid()) return;

    //windows that work on a copy would write the old positions back when they are confirmed
    QStringList open;
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *window : windows)
    {
        bool has_copy = window->inherits("EventDialog") || window->inherits("DataEditor");
        //## POKEMON ESSENTIALS ONLY: its windows hold the positions of the PBS files
        has_copy = has_copy || window->inherits("PBSEditor") || window->inherits("MapConnectionDialog");
        if (window->isVisible() && has_copy)
            open.append(window->windowTitle());
    }
    if (!open.isEmpty())
    {
        QMessageBox::information(this, "Change Map Size", "A new map size can give events, teleports and other positions new coordinates. "
                                 "Close these windows first, they would write back the old ones:\n\n" + open.join("\n"));
        return;
    }

    this->ui->mapView->commit_selection(); //lifted tiles are not in the map data otherwise
    const int id = mc->get_current_map_id();
    MapSizeDialog dialog(id, RPGMapInfoController(&this->db).get_name(id), mc->current_map()->object(),
                         this->db.get_map_references(id), this->ui->mapView->map_image(1024), this);
    if (dialog.exec() != QDialog::Accepted) return;

    if (this->json_dialog) this->json_dialog->close(); //its text is the map with the old size
    this->ui->mapView->resize_map(dialog.move(), dialog.kinds());
}

void MainWindow::on_actionOpen_Project_Folder_triggered()
{
    QDesktopServices::openUrl( QUrl::fromLocalFile( db.project_dir ) );
}

//the title is stored in Game.ini ([Game] Title=...), used by the player as window title
void MainWindow::on_actionChange_Title_triggered()
{
    if (this->db.project_dir.isEmpty())
    {
        QMessageBox::information(this, "Change Game Title", "Please open a project first.");
        return;
    }

    //find Game.ini case-insensitively (projects copied from Windows)
    QDir dir(this->db.project_dir);
    QString path = dir.filePath("Game.ini");
    for (const QString &name : dir.entryList(QDir::Files))
        if (name.compare("Game.ini", Qt::CaseInsensitive) == 0)
            path = dir.filePath(name);

    QByteArray content;
    QFile file(path);
    if (file.exists())
    {
        if (!file.open(QIODevice::ReadOnly))
        {
            QMessageBox::critical(this, "Change Game Title", "Could not read " + QDir::toNativeSeparators(path));
            return;
        }
        content = file.readAll();
        file.close();
    }

    //keep the line endings and all other lines as they are
    QString newline = content.contains("\r\n") || content.isEmpty() ? "\r\n" : "\n";
    bool is_utf8 = QString::fromUtf8(content).toUtf8() == content;
    QString text = is_utf8 ? QString::fromUtf8(content) : QString::fromLatin1(content); //RPG Maker writes the ANSI code page
    QStringList lines = text.split(QRegularExpression("\\r?\\n"));

    //Title= in the [Game] section
    int game_section = -1, title_line = -1;
    bool in_game = false;
    QString current;
    for (int i = 0; i < lines.count(); i++)
    {
        QString line = lines.at(i).trimmed();
        if (line.startsWith('['))
        {
            in_game = line.compare("[Game]", Qt::CaseInsensitive) == 0;
            if (in_game && game_section < 0) game_section = i;
        }
        else if (in_game && title_line < 0 && line.contains('=')
                 && line.section('=', 0, 0).trimmed().compare("Title", Qt::CaseInsensitive) == 0)
        {
            title_line = i;
            current = lines.at(i).section('=', 1);
        }
    }

    bool ok;
    QString title = QInputDialog::getText(this, "Change Game Title", "Game title:", QLineEdit::Normal, current, &ok);
    if (!ok || title == current) return;
    title.remove('\r').remove('\n');

    if (title_line >= 0)
        lines[title_line] = "Title=" + title;
    else
    {
        if (game_section < 0)
        {
            if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
            game_section = lines.count();
            lines << "[Game]" << "Library=RGSS104E.dll" << "Scripts=Data\\Scripts.rxdata" << "RTP1=Standard" << "RTP2=" << "RTP3=" << "";
        }
        lines.insert(game_section + 1, "Title=" + title);
    }

    QString joined = lines.join(newline);
    //keep the encoding of the file, unless the title does not fit into it
    bool latin1 = !is_utf8 && QString::fromLatin1(joined.toLatin1()) == joined;
    QByteArray out = latin1 ? joined.toLatin1() : joined.toUtf8();

    if (!file.open(QIODevice::WriteOnly) || file.write(out) != out.size())
    {
        QMessageBox::critical(this, "Change Game Title", "Could not write " + QDir::toNativeSeparators(path));
        return;
    }
    file.close();
    this->ui->statusbar->showMessage("Game title changed to \"" + title + "\"", 3000);
}

void MainWindow::on_slider_scale_valueChanged(int value)
{
    qreal scale = qPow(qreal(2), (value - 250) / qreal(50));

    QTransform matrix;
    matrix.scale(scale,scale);
    this->ui->mapView->setTransform(matrix);
}

void MainWindow::zoom_in()
{
    this->ui->slider_scale->setValue(this->ui->slider_scale->value()+10);
}

void MainWindow::zoom_out()
{
    this->ui->slider_scale->setValue(this->ui->slider_scale->value()-10);
}

void MainWindow::on_actionUndo_triggered()
{
    this->ui->mapView->do_undo();
}


//######################## POKEMON ESSENTIALS ONLY: begin ########################
//Pokemon Essentials is not a part of RPG Maker XP: the PBS editor is in the menu only if the
//open project is one of Pokemon Essentials
void MainWindow::update_essentials_actions()
{
    this->ui->actionPBS_Editor->setVisible(this->db.is_essentials_project());
}

void MainWindow::on_actionPBS_Editor_triggered()
{
    //the PBS editor reads the files: they have to be up to date
    if (this->db.has_unsaved_pbs_moves())
    {
        if (QMessageBox::question(this, "PBS Editor", "The size of a map was changed. The positions in the PBS files follow when the project is saved.\n\n"
                                  "Save the project now?", QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Save) != QMessageBox::Save)
            return;
        if (!this->save_project())
            return;
    }
    if (this->pbs_editor)
    {
        this->pbs_editor->show();
        this->pbs_editor->raise();
        this->pbs_editor->activateWindow();
        return;
    }
    this->pbs_editor = new PBSEditor(&this->db);
    this->pbs_editor->show();
}
//######################## POKEMON ESSENTIALS ONLY: end ##########################


void MainWindow::on_actionSave_Map_Pic_triggered()
{
    QString path = QFileDialog::getSaveFileName(this, "Save Image to", QDir::homePath(), "PNG-Image (*.png);;");
    if (path == "") return;
    QImage img(this->ui->mapView->scene()->sceneRect().width(),this->ui->mapView->scene()->sceneRect().height(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter;
    painter.begin(&img);
    int layer = this->ui->mapView->opt.layer;
    this->ui->mapView->opt.layer = 2;
    this->ui->mapView->scene()->render(&painter);
    this->ui->mapView->opt.layer = layer;
    painter.end();
    if (!img.save(path))
        QMessageBox::critical(this, "Error", "Could not save image to " + path);
}




void MainWindow::on_actionSearch_triggered()
{
    SearchEventDialog *dialog = new SearchEventDialog(&this->db);
    connect(dialog, &SearchEventDialog::select_event, [=](int map_id,int event_id,int page,int){
        this->ui->map_tree_widget->jump_to_item(map_id);
        if (this->ui->mapView->get_mc()->get_current_map_id() != map_id)
            return; //map does not exist anymore
        this->on_actionEvents_triggered();
        this->ui->mapView->goto_event(event_id,true,page);
    });
    dialog->show();
}



void MainWindow::on_actionMap_JSON_triggered()
{
    MapView *view = this->ui->mapView;
    int current_map = view->get_mc()->current_map_is_valid() ? view->get_mc()->get_current_map_id() : -1;

    //only one instance: bring the open one to the front
    if (this->json_dialog)
    {
        this->json_dialog->refresh_maps();
        this->json_dialog->show_map(current_map);
        this->json_dialog->show();
        this->json_dialog->raise();
        this->json_dialog->activateWindow();
        return;
    }

    //not modal, so the maps can be looked at while the dialog watches the AI folders
    JsonDialog *dialog = new JsonDialog(&this->db,
        [=](int map_id) -> QJsonObject {
            return view->export_map_json(map_id);
        },
        [=](int map_id, QJsonObject obj) -> QString {
            QString error = view->import_map_json(map_id, obj);
            //tileset might have changed
            if (error.isEmpty() && view->get_mc()->current_map_is_valid() && view->get_mc()->get_current_map_id() == map_id)
                this->ui->tilesetView->set_tileset(view->get_mc()->get_jsonvalue("@tileset_id").toInt());
            return error;
        },
        [=](int map_id, QString dir) -> QString {
            if (this->db.get_mapfile_by_id(map_id) == nullptr)
                return QString("Map %1 does not exist.").arg(map_id);
            //own controller, the map does not have to be open in the map view
            RPGMapController mc;
            mc.setDB(&this->db);
            mc.setMap(map_id);
            return AIExporter(&mc).export_package(dir);
        }, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &JsonDialog::map_activated, this->ui->map_tree_widget, &MapTreeWidget::jump_to_item);
    connect(this->ui->map_tree_widget, &MapTreeWidget::map_about_to_be_deleted, dialog, &JsonDialog::forget_map);
    this->json_dialog = dialog;
    dialog->show_map(current_map);
    dialog->show();
}
