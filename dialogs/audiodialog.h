#ifndef AUDIODIALOG_H
#define AUDIODIALOG_H


#include <QFileDialog>
#include <QWidget>
#include <QKeyEvent>
#include <QCloseEvent>
#include <QDir>
#include <QDirIterator>
#include <QSoundEffect>

#include <QMediaPlayer>
#include <QAudioOutput>


namespace Ui {
class AudioDialog;
}

class RPGDB;

class AudioDialog : public QWidget
{
    Q_OBJECT

public:
    explicit AudioDialog(RPGDB *db, QString name, int volume, int pitch, int mode, QWidget *parent = nullptr);
    ~AudioDialog();
    enum {BGM, BGS, ME, SE};

    void closeEvent(QCloseEvent *e) override {
        this->player.stop(); //the dialog is not deleted when closed, do not keep playing
        QWidget::closeEvent(e);
    }

    void keyPressEvent(QKeyEvent *e) override {
        if(e->key() == Qt::Key_Escape)
            this->close();
        else if(e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            this->on_button_ok_clicked();
    }


    void update_audio_list();

signals:
    void ok_clicked(QString name, int volume, int pitch);

private slots:
    void on_button_ok_clicked();
    void on_button_cancel_clicked();
    void on_button_play_clicked();
    void on_button_stop_clicked();
    void on_button_copy_path_clicked();
    void on_button_open_folder_clicked();

    void on_list_doubleClicked(const QModelIndex &index);


private:
    Ui::AudioDialog *ui;
    RPGDB *db;
    QString name;
    int mode = -1;
    QString directory;
    QMediaPlayer player;
    QAudioOutput audio_out;
};

#endif // AUDIODIALOG_H
