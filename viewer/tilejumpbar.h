#ifndef TILEJUMPBAR_H
#define TILEJUMPBAR_H

#include <QWidget>

class QLabel;
class QLineEdit;

/*
 * TileJumpBar – footer for dialogs that choose a tile of a tileset:
 * shows the selected tile (id and x/y in the tileset),
 * and jumps to a tile entered as id ("1044") or as position ("4,82" or "4 82").
 */
class TileJumpBar : public QWidget
{
    Q_OBJECT
public:
    explicit TileJumpBar(QWidget *parent = nullptr);

    void set_max_id(int max_id) { this->max_id = max_id; } //highest regular tile id (0x180 + 8*rows - 1)
    void set_autotiles(bool allowed) { this->autotiles = allowed; } //ids 48, 96, ... 336 can be entered

    static QString describe(int id); //"1044 (x 4, y 82)", "autotile 3", "empty"

public slots:
    void set_selected(int id); //-1: nothing

signals:
    void jump(int id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void go();
    void update_text();

    QLabel *label;
    QLineEdit *edit;
    int selected = -1;
    int max_id = 0x17f;
    bool autotiles = false;
    QString error;
};

#endif // TILEJUMPBAR_H
