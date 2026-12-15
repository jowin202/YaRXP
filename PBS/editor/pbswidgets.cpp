#include "pbswidgets.h"
#include "pbsimages.h"
#include "pbsdocument.h"

#include "RXIO2/rpgdb.h"
#include "RXIO2/fileopener.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QStringListModel>
#include <QTableWidget>
#include <QVBoxLayout>

// ---------------------------------------------------------------------------
// project

PBSProject::PBSProject(RPGDB *db, QObject *parent) : QObject(parent), db(db)
{
    this->dir = FileOpener(db->project_dir, "PBS").get_existing_directory();
    if (this->dir.isEmpty() && !db->project_dir.isEmpty())
        this->dir = QDir(db->project_dir).filePath("PBS");
    this->image_cache = new PBSImages(db->graphics_dir);
}

PBSProject::~PBSProject()
{
    qDeleteAll(this->documents);
    delete this->image_cache;
}

PBSDocument *PBSProject::document(const PBSFileSchema &schema, QString *error)
{
    if (this->documents.contains(schema.base)) return this->documents.value(schema.base);
    PBSDocument *doc = new PBSDocument(this->dir, schema);
    QString message;
    if (!doc->load(&message))
    {
        if (error) *error = message;
        delete doc;
        return nullptr;
    }
    this->documents.insert(schema.base, doc);
    return doc;
}

static const QHash<QString, QString> SOURCE_FILES = {
    {"@Type", "types"}, {"@Species", "pokemon"}, {"@Item", "items"}, {"@Move", "moves"},
    {"@Ability", "abilities"}, {"@TrainerType", "trainer_types"}
};

QStringList PBSProject::source_values(QString source)
{
    if (SOURCE_FILES.contains(source))
    {
        const PBSFileSchema *schema = PBSSchema::find(SOURCE_FILES.value(source));
        PBSDocument *doc = schema ? this->document(*schema) : nullptr;
        QStringList ids = doc ? doc->ids() : QStringList();
        ids.sort();
        return ids;
    }
    if (source == "@Map")
    {
        QList<int> ids;
        QJsonObject infos = this->db->get_mapinfos()->object();
        for (auto it = infos.begin(); it != infos.end(); ++it)
            if (it.key() != "RXClass") ids.append(it.key().toInt());
        std::sort(ids.begin(), ids.end());
        QStringList out;
        for (int id : ids) out.append(QString::number(id));
        return out;
    }
    if (source == "@BGM" || source == "@ME" || source == "@Characters")
    {
        QString folder = source == "@BGM" ? this->db->bgm_dir : source == "@ME" ? this->db->me_dir : this->db->character_dir;
        QStringList out;
        for (const QFileInfo &fi : QDir(folder).entryInfoList(QDir::Files, QDir::Name))
            if (!out.contains(fi.completeBaseName())) out.append(fi.completeBaseName());
        return out;
    }
    return PBSSchema::enum_values(source);
}

QStringListModel *PBSProject::model(QString source)
{
    if (source.isEmpty()) return nullptr;
    if (!this->models.contains(source))
        this->models.insert(source, new QStringListModel(this->source_values(source), this));
    return this->models.value(source);
}

void PBSProject::ids_changed(QString base)
{
    for (auto it = SOURCE_FILES.begin(); it != SOURCE_FILES.end(); ++it)
        if (it.value() == base && this->models.contains(it.key()))
            this->models.value(it.key())->setStringList(this->source_values(it.key()));
}

QString PBSProject::map_name(int map_id) const
{
    return this->db->get_mapinfos()->object().value(QString::number(map_id)).toObject().value("@name").toString();
}


// ---------------------------------------------------------------------------
// single values

PBSWheelGuard *PBSWheelGuard::instance()
{
    static PBSWheelGuard *guard = new PBSWheelGuard(qApp);
    return guard;
}

bool PBSWheelGuard::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Wheel)
    {
        QWidget *w = qobject_cast<QWidget*>(watched);
        if (w && !w->hasFocus())
        {
            event->ignore();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

static bool is_int(QChar t) { return QString("uviUVI").contains(t); }

QWidget *PBSComponent::create_editor(QChar type, QStringListModel *model, QWidget *parent)
{
    QChar t = type.toLower();
    if (is_int(type))
    {
        //the lowest value means "empty"
        QSpinBox *spin = new QSpinBox(parent);
        int min = t == 'u' ? -1 : t == 'v' ? 0 : -1000000;
        spin->setRange(min, 9999999);
        spin->setSpecialValueText(" ");
        spin->setValue(min);
        spin->setFocusPolicy(Qt::StrongFocus);
        spin->installEventFilter(PBSWheelGuard::instance());
        return spin;
    }
    if (t == 'b')
    {
        QComboBox *combo = new QComboBox(parent);
        combo->addItems({"", "true", "false"});
        combo->setFocusPolicy(Qt::StrongFocus);
        combo->installEventFilter(PBSWheelGuard::instance());
        return combo;
    }
    if (model != nullptr)
    {
        QComboBox *combo = new QComboBox(parent);
        combo->setEditable(true);
        combo->setInsertPolicy(QComboBox::NoInsert);
        combo->setModel(model);
        combo->setMaxVisibleItems(20);
        combo->setFocusPolicy(Qt::StrongFocus);
        combo->installEventFilter(PBSWheelGuard::instance());
        QCompleter *completer = new QCompleter(model, combo);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setFilterMode(Qt::MatchContains);
        combo->setCompleter(completer);
        combo->setEditText("");
        return combo;
    }
    QLineEdit *line = new QLineEdit(parent);
    if (t == 'f')
        line->setValidator(new QRegularExpressionValidator(QRegularExpression("^-?\\d*(\\.\\d*)?$"), line));
    return line;
}

QString PBSComponent::editor_text(QWidget *editor)
{
    if (QSpinBox *spin = qobject_cast<QSpinBox*>(editor))
        return spin->value() == spin->minimum() ? QString() : QString::number(spin->value());
    if (QComboBox *combo = qobject_cast<QComboBox*>(editor))
        return combo->isEditable() ? combo->currentText().trimmed() : combo->currentText();
    if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
        return line->text().trimmed();
    return QString();
}

void PBSComponent::set_editor_text(QWidget *editor, QString text)
{
    text = text.trimmed();
    if (QSpinBox *spin = qobject_cast<QSpinBox*>(editor))
    {
        bool ok;
        int v = QString(text).remove('_').toInt(&ok);
        spin->setValue(ok ? v : spin->minimum());
    }
    else if (QComboBox *combo = qobject_cast<QComboBox*>(editor))
    {
        if (combo->isEditable())
            combo->setEditText(text);
        else
        {
            int i = combo->findText(text, Qt::MatchFixedString);
            if (i < 0 && !text.isEmpty()) //unknown value: keep it
            {
                combo->addItem(text);
                i = combo->count() - 1;
            }
            combo->setCurrentIndex(qMax(0, i));
        }
    }
    else if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
        line->setText(text);
}

PBSComponent::PBSComponent(QChar type, QStringListModel *model, QWidget *parent) : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    this->editor = create_editor(type, model, this);
    layout->addWidget(this->editor);

    if (QSpinBox *spin = qobject_cast<QSpinBox*>(this->editor))
        connect(spin, &QSpinBox::valueChanged, this, &PBSComponent::changed);
    else if (QComboBox *combo = qobject_cast<QComboBox*>(this->editor))
    {
        if (combo->isEditable()) connect(combo, &QComboBox::editTextChanged, this, &PBSComponent::changed);
        else connect(combo, &QComboBox::currentIndexChanged, this, &PBSComponent::changed);
    }
    else if (QLineEdit *line = qobject_cast<QLineEdit*>(this->editor))
        connect(line, &QLineEdit::textChanged, this, &PBSComponent::changed);
}

QString PBSComponent::text() const
{
    return editor_text(this->editor);
}

void PBSComponent::set_text(QString text)
{
    set_editor_text(this->editor, text);
}


// ---------------------------------------------------------------------------
// table delegate

PBSTableDelegate::PBSTableDelegate(QString types, QList<QStringListModel*> models, QObject *parent)
    : QStyledItemDelegate(parent), types(types), models(models)
{
}

QWidget *PBSTableDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &index) const
{
    int c = index.column();
    if (c >= this->types.length()) return new QLineEdit(parent);
    QWidget *editor = PBSComponent::create_editor(this->types.at(c), this->models.value(c), parent);
    editor->removeEventFilter(PBSWheelGuard::instance());
    return editor;
}

void PBSTableDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    PBSComponent::set_editor_text(editor, index.data(Qt::EditRole).toString());
}

void PBSTableDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    model->setData(index, PBSComponent::editor_text(editor), Qt::EditRole);
}


// ---------------------------------------------------------------------------
// field

PBSFieldWidget::PBSFieldWidget(const PBSField &field, PBSProject *project, QWidget *parent)
    : QWidget(parent), f(field)
{
    this->components = field.type;
    if (this->components.startsWith('*')) { this->repeat_all = true; this->components.remove(0, 1); }
    if (this->components.startsWith('^')) { this->repeat_key = true; this->components.remove(0, 1); }

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    if (!this->repeat_all && !this->repeat_key)
    {
        if (this->components == "q")
        {
            //long texts (descriptions, Pokédex entries); one line in the file
            this->long_text = new QPlainTextEdit(this);
            this->long_text->setMaximumHeight(64);
            this->long_text->setTabChangesFocus(true);
            layout->addWidget(this->long_text);
            connect(this->long_text, &QPlainTextEdit::textChanged, this, [this]() { this->notify(); });
            return;
        }
        QHBoxLayout *row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        for (int i = 0; i < this->components.length(); i++)
        {
            if (i < field.labels.count() && this->components.length() > 1)
            {
                QLabel *label = new QLabel(field.labels.at(i) + ":", this);
                label->setStyleSheet("color: gray;");
                row->addWidget(label);
            }
            PBSComponent *c = new PBSComponent(this->components.at(i), project->model(field.enums.value(i)), this);
            connect(c, &PBSComponent::changed, this, [this]() { this->notify(); });
            this->fixed.append(c);
            row->addWidget(c, 1);
        }
        if (this->components.length() > 1) row->addStretch(0);
        layout->addLayout(row);
        return;
    }

    //repeated values: table, one row per record
    this->table = new QTableWidget(0, this->components.length(), this);
    QStringList headers;
    QList<QStringListModel*> models;
    for (int i = 0; i < this->components.length(); i++)
    {
        headers.append(field.labels.value(i, QString("Value %1").arg(i + 1)));
        models.append(project->model(field.enums.value(i)));
    }
    this->table->setHorizontalHeaderLabels(headers);
    this->table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    this->table->verticalHeader()->setDefaultSectionSize(24);
    this->table->setSelectionBehavior(QAbstractItemView::SelectRows);
    this->table->setEditTriggers(QAbstractItemView::AllEditTriggers);
    this->table->setItemDelegate(new PBSTableDelegate(this->components, models, this->table));
    connect(this->table, &QTableWidget::itemChanged, this, [this]() { this->notify(); });
    layout->addWidget(this->table);

    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *add = new QPushButton("Add", this);
    QPushButton *remove = new QPushButton("Remove", this);
    QPushButton *up = new QPushButton("Up", this);
    QPushButton *down = new QPushButton("Down", this);
    for (QPushButton *b : {add, remove, up, down})
    {
        b->setAutoDefault(false);
        buttons->addWidget(b);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);
    connect(add, &QPushButton::clicked, this, &PBSFieldWidget::add_row);
    connect(remove, &QPushButton::clicked, this, &PBSFieldWidget::remove_row);
    connect(up, &QPushButton::clicked, this, [this]() { this->move_row(-1); });
    connect(down, &QPushButton::clicked, this, [this]() { this->move_row(1); });
    this->fit_table();
}

void PBSFieldWidget::fit_table()
{
    int rows = qBound(2, this->table->rowCount() + 1, 10);
    this->table->setFixedHeight(this->table->horizontalHeader()->height() + rows * 24 + 4);
}

QStringList PBSFieldWidget::cells(QString value) const
{
    QStringList parts = PBSDocument::split_csv(value);
    //a trailing text component gets the rest (with its commas)
    if (this->components.length() > 0 && this->components.endsWith('q') && parts.count() > this->components.length())
    {
        int n = this->components.length() - 1;
        QStringList rest = parts.mid(n);
        parts = parts.mid(0, n);
        parts.append(rest.join(","));
    }
    return parts;
}

QString PBSFieldWidget::join(QStringList comps) const
{
    while (!comps.isEmpty() && comps.last().isEmpty()) comps.removeLast();
    for (int i = 0; i < comps.count(); i++)
    {
        QChar t = (i < this->components.length() ? this->components.at(i) : QChar('s')).toLower();
        if (t == 's' || t == 'n') comps[i] = PBSDocument::quote_csv(comps.at(i));
    }
    return comps.join(",");
}

void PBSFieldWidget::set_values(QStringList values)
{
    this->updating = true;
    if (this->long_text)
        this->long_text->setPlainText(values.value(0));
    else if (this->table == nullptr)
    {
        QStringList parts = this->cells(values.value(0));
        for (int i = 0; i < this->fixed.count(); i++)
            this->fixed.at(i)->set_text(parts.value(i));
    }
    else
    {
        this->table->setRowCount(0);
        int n = qMax(1, int(this->components.length()));
        QList<QStringList> rows;
        if (this->repeat_key)
            for (const QString &v : values) rows.append(this->components == "q" ? QStringList{v} : this->cells(v));
        else
        {
            QStringList parts = PBSDocument::split_csv(values.value(0));
            if (values.value(0).trimmed().isEmpty()) parts.clear();
            for (int i = 0; i < parts.count(); i += n) rows.append(parts.mid(i, n));
        }
        this->table->setRowCount(rows.count());
        for (int r = 0; r < rows.count(); r++)
            for (int c = 0; c < this->table->columnCount(); c++)
                this->table->setItem(r, c, new QTableWidgetItem(rows.at(r).value(c)));
        this->fit_table();
    }
    this->updating = false;
    this->original = values;
    this->baseline = this->values();
    this->last = this->baseline;
}

void PBSFieldWidget::notify()
{
    if (this->updating) return;
    //focus changes, opened cell editors etc. may report a change without a different value
    QStringList now = this->values();
    if (now == this->last) return;
    this->last = now;
    emit changed();
}

QStringList PBSFieldWidget::file_values() const
{
    //unchanged compared to the loaded state: keep the text exactly as it was in the file
    QStringList now = this->values();
    return now == this->baseline ? this->original : now;
}

QStringList PBSFieldWidget::values() const
{
    if (this->long_text)
    {
        QString text = this->long_text->toPlainText().simplified();
        return text.isEmpty() ? QStringList() : QStringList{text};
    }
    if (this->table == nullptr)
    {
        QStringList comps;
        for (PBSComponent *c : this->fixed) comps.append(c->text());
        QString v = this->join(comps);
        return v.isEmpty() ? QStringList() : QStringList{v};
    }
    QStringList rows;
    for (int r = 0; r < this->table->rowCount(); r++)
    {
        QStringList comps;
        bool empty = true;
        for (int c = 0; c < this->table->columnCount(); c++)
        {
            QTableWidgetItem *item = this->table->item(r, c);
            QString text = item ? item->text().trimmed() : QString();
            if (!text.isEmpty()) empty = false;
            comps.append(text);
        }
        if (empty) continue;
        if (this->repeat_key && this->components == "q") rows.append(comps.first());
        else if (this->repeat_key) rows.append(this->join(comps));
        else
        {
            //repeated groups must stay complete: keep empty cells inside the list
            for (int c = 0; c < comps.count(); c++)
            {
                QChar t = (c < this->components.length() ? this->components.at(c) : QChar('s')).toLower();
                if (t == 's' || t == 'n') comps[c] = PBSDocument::quote_csv(comps.at(c));
            }
            rows.append(comps.join(","));
        }
    }
    if (this->repeat_key) return rows;
    QString v = rows.join(",");
    return v.isEmpty() ? QStringList() : QStringList{v};
}

void PBSFieldWidget::add_row()
{
    int row = this->table->rowCount();
    this->table->insertRow(row);
    for (int c = 0; c < this->table->columnCount(); c++)
        this->table->setItem(row, c, new QTableWidgetItem(""));
    this->fit_table();
    this->table->setCurrentCell(row, 0);
    this->table->editItem(this->table->item(row, 0));
}

void PBSFieldWidget::remove_row()
{
    int row = this->table->currentRow();
    if (row < 0) return;
    this->table->removeRow(row);
    this->fit_table();
    this->notify();
}

void PBSFieldWidget::move_row(int delta)
{
    int row = this->table->currentRow();
    int target = row + delta;
    if (row < 0 || target < 0 || target >= this->table->rowCount()) return;
    this->updating = true;
    for (int c = 0; c < this->table->columnCount(); c++)
    {
        QTableWidgetItem *a = this->table->takeItem(row, c);
        QTableWidgetItem *b = this->table->takeItem(target, c);
        this->table->setItem(row, c, b);
        this->table->setItem(target, c, a);
    }
    this->updating = false;
    this->table->setCurrentCell(target, this->table->currentColumn());
    this->notify();
}
