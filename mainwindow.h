#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QActionGroup>
#include <QToolButton>
#include <QFileDialog>
#include <QInputDialog>
#include <QSettings>
#include <QCloseEvent>
#include <QMessageBox>

#include <QDesktopServices>
#include <QPointer>

#include "editors/dataeditor.h"


#include "RXIO2/rpgdb.h"

class JsonDialog;
class PBSEditor;



QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    void open_project(QString project_path);
    //size, position, toolbar, splitter and zoom as at the last end; the first time maximized
    void show_with_last_state();
    void save_window_state();
    //a project is open already: opens the other one in a new, independent instance (own process)
    bool open_in_new_instance(QString project_path);
    //a project file (.rxproj, .rgssad, .rxdata) like File -> Open: extracts an archive, new instance if needed
    void open_project_file(QString name);
    static QStringList dropped_project_files(const QMimeData *mime); //empty: nothing to open


signals:
    void test_signal();

public slots:
    void change_map(int id);
    void on_actionLayer1_triggered();
    void on_actionLayer2_triggered();
    void on_actionLayer3_triggered();
    void on_actionEvents_triggered();
    void on_actionOpen_triggered();
    void on_actionClose_Project_triggered();
    void on_actionPen_triggered();
    void on_actionSelect_triggered();
    void on_actionCut_triggered();
    void on_actionCopy_triggered();
    void on_actionPaste_triggered();
    void on_actionDelete_triggered();
    void on_actionSet_Starting_Position_triggered();
    void on_actionFlood_Fill_triggered();
    void on_actionAll_Layers_triggered();
    void on_actionCurrent_Layers_and_below_triggered();

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override; //project files dropped anywhere on the window

private slots:
    void show_current_coordinates(int x,int y);

    void on_actionImport_RGSSAD_triggered();
    void on_actionActors_triggered();
    void on_actionClasses_triggered();
    void on_actionSkills_triggered();
    void on_actionItem_triggered();
    void on_actionWeapons_triggered();
    void on_actionArmors_triggered();
    void on_actionEnemies_triggered();
    void on_actionTroops_triggered();
    void on_actionStates_triggered();
    void on_actionAnimations_triggered();
    void on_actionTileset_Editor_triggered();
    void on_actionCommon_Scripts_triggered();
    void on_actionSystem_triggered();
    void on_actionScripting_Editor_triggered();
    void on_actionSave_triggered();
    void on_actionshift_up_triggered();
    void on_actionShift_Down_triggered();
    void on_actionShift_right_triggered();
    void on_actionShift_left_triggered();
    void on_actionExtend_Left_triggered();
    void on_actionExtend_Right_triggered();
    void on_actionExtend_Up_triggered();
    void on_actionExtend_Down_triggered();
    void on_actionCrop_Left_triggered();
    void on_actionCrop_Right_triggered();
    void on_actionCrop_Up_triggered();
    void on_actionCrop_Down_triggered();
    void on_actionOpen_Project_Folder_triggered();
    void on_actionChange_Title_triggered();


    void on_slider_scale_valueChanged(int value);
    void zoom_in();
    void zoom_out();


    void on_actionUndo_triggered();

    void on_actionPBS_Editor_triggered();

    void on_actionSave_Map_Pic_triggered();


    void on_actionSearch_triggered();

    void on_actionMap_JSON_triggered();

private:
    bool save_project(); //shows an error message on failure
    bool maybe_save(); //asks to save, returns false if the user cancelled (or saving failed)
    void close_project_windows(); //editors and dialogs of the open project
    bool extract_rgssad(QString archive, QString output_dir);
    void update_window_title();

    Ui::MainWindow *ui;
    QActionGroup *layergroup;
    QActionGroup *modegroup;
    QActionGroup *viewgroup;

    RPGDB db;

    //only one instance, it keeps watching AI folders while the main window is used
    QPointer<JsonDialog> json_dialog;
    QPointer<PBSEditor> pbs_editor;


};
#endif // MAINWINDOW_H
