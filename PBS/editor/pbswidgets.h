#ifndef PBSWIDGETS_H
#define PBSWIDGETS_H

#include <QWidget>
#include <QHash>
#include <QStyledItemDelegate>
#include <QPointer>

#include "pbsschema.h"

class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QStringListModel;
class QTableWidget;
class RPGDB;
class PBSDocument;
class PBSImages;

/*
 * PBSProject – the PBS folder of the open project: loads the documents on demand and
 * provides the ID lists for the selection boxes (types, species, items, moves, ...).
 */
class PBSProject : public QObject
{
    Q_OBJECT
public:
    PBSProject(RPGDB *db, QObject *parent = nullptr);
    ~PBSProject();

    QString pbs_dir() const { return this->dir; }
    RPGDB *get_db() const { return this->db; }

    //document of a schema, loaded on first use (nullptr on read error, message in error)
    PBSDocument *document(const PBSFileSchema &schema, QString *error = nullptr);
    QList<PBSDocument*> loaded_documents() const { return this->documents.values(); }

    //list for an enum source ("@Type", "GenderRatio", ...), shared by all widgets
    QStringListModel *model(QString source);
    //the IDs of a document changed (new/deleted/renamed entries)
    void ids_changed(QString base);

    QString map_name(int map_id) const;
    //graphics of the entries (sprites, icons)
    PBSImages *images() const { return this->image_cache; }

signals:
    void document_modified(QString base);

private:
    QStringList source_values(QString source);

    RPGDB *db;
    QString dir;
    QHash<QString, PBSDocument*> documents;
    QHash<QString, QStringListModel*> models;
    PBSImages *image_cache;
};

//one value: spin box, check list, selection box or text, depending on the type letter
class PBSComponent : public QWidget
{
    Q_OBJECT
public:
    PBSComponent(QChar type, QStringListModel *model, QWidget *parent = nullptr);
    QString text() const;
    void set_text(QString text);

    //creates the editor widget for a type letter (also used by the table delegate)
    static QWidget *create_editor(QChar type, QStringListModel *model, QWidget *parent);
    static QString editor_text(QWidget *editor);
    static void set_editor_text(QWidget *editor, QString text);

signals:
    void changed();

private:
    QWidget *editor;
};

//editor in table cells, depending on the column
class PBSTableDelegate : public QStyledItemDelegate
{
public:
    PBSTableDelegate(QString types, QList<QStringListModel*> models, QObject *parent);
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
private:
    QString types;
    QList<QStringListModel*> models;
};

/*
 * PBSFieldWidget – editor for one field of the schema. Gets and returns the raw values
 * of the field (one per line in the file; several only for "^" fields).
 */
class PBSFieldWidget : public QWidget
{
    Q_OBJECT
public:
    PBSFieldWidget(const PBSField &field, PBSProject *project, QWidget *parent = nullptr);

    void set_values(QStringList values);
    QStringList values() const;
    //values for the file: the loaded raw text as long as the value was not changed
    QStringList file_values() const;
    const PBSField &field() const { return this->f; }

signals:
    void changed();

private slots:
    void add_row();
    void remove_row();
    void move_row(int delta);

private:
    QStringList cells(QString value) const;
    QString join(QStringList components) const;
    void fit_table();
    void notify();

    PBSField f;
    QStringList original, baseline, last;
    QString components; //type letters without "*" / "^"
    bool repeat_all = false; //"*"
    bool repeat_key = false; //"^"
    QList<PBSComponent*> fixed;
    QPlainTextEdit *long_text = nullptr;
    QTableWidget *table = nullptr;
    bool updating = false;
};

//ignores the mouse wheel unless the widget has the focus (scrolling the form must not change values)
class PBSWheelGuard : public QObject
{
public:
    using QObject::QObject;
    static PBSWheelGuard *instance();
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

#endif // PBSWIDGETS_H
