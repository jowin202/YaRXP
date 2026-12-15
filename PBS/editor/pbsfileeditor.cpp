#include "pbsfileeditor.h"
#include "pbsdocument.h"
#include "pbswidgets.h"
#include "pbsimages.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSet>
#include <QSplitter>
#include <QStringListModel>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

PBSFileEditor::PBSFileEditor(PBSProject *project, PBSFileSchema schema, QWidget *parent)
    : QWidget(parent), project(project), schema(schema)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    QLabel *title = new QLabel("<b>" + schema.title.toHtmlEscaped() + "</b>", this);
    title->setStyleSheet("font-size: 15px;");
    layout->addWidget(title);
    if (!schema.description.isEmpty())
    {
        QLabel *desc = new QLabel(schema.description, this);
        desc->setWordWrap(true);
        layout->addWidget(desc);
    }
    this->label_files = new QLabel(this);
    this->label_files->setStyleSheet("color: gray;");
    layout->addWidget(this->label_files);

    QString error;
    this->doc = project->document(schema, &error);
    if (this->doc == nullptr)
    {
        QLabel *label = new QLabel("Could not read the file: " + error, this);
        label->setStyleSheet("color: red;");
        layout->addWidget(label);
        layout->addStretch(1);
        return;
    }
    QStringList files = this->doc->files();
    this->label_files->setText(files.isEmpty() ? "PBS/" + schema.base + ".txt does not exist yet, it is created on saving."
                                               : "Files: PBS/" + files.join(", PBS/"));

    if (schema.kind == PBSFileSchema::LINES)
    {
        this->build_lines_table();
        layout->addWidget(this->lines_table, 1);
        QHBoxLayout *buttons = new QHBoxLayout();
        QPushButton *add = new QPushButton("Add", this);
        QPushButton *remove = new QPushButton("Remove", this);
        buttons->addWidget(add);
        buttons->addWidget(remove);
        buttons->addStretch(1);
        layout->addLayout(buttons);
        connect(add, &QPushButton::clicked, this, [this]() {
            int row = this->lines_table->rowCount();
            this->lines_table->insertRow(row);
            for (int c = 0; c < this->lines_table->columnCount(); c++)
                this->lines_table->setItem(row, c, new QTableWidgetItem(""));
            this->lines_table->setCurrentCell(row, 0);
            this->lines_table->editItem(this->lines_table->item(row, 0));
        });
        connect(remove, &QPushButton::clicked, this, [this]() {
            if (this->lines_table->currentRow() < 0) return;
            this->lines_table->removeRow(this->lines_table->currentRow());
            this->lines_changed();
        });
        return;
    }

    QSplitter *splitter = new QSplitter(this);
    QWidget *left = new QWidget(splitter);
    QVBoxLayout *left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 0, 0);
    this->edit_filter = new QLineEdit(left);
    this->edit_filter->setPlaceholderText("Filter");
    this->edit_filter->setClearButtonEnabled(true);
    left_layout->addWidget(this->edit_filter);
    this->list = new QListWidget(left);
    this->list->setIconSize(QSize(32, 32));
    left_layout->addWidget(this->list, 1);
    QHBoxLayout *buttons = new QHBoxLayout();
    this->button_new = new QPushButton("New", left);
    this->button_duplicate = new QPushButton("Duplicate", left);
    this->button_delete = new QPushButton("Delete", left);
    buttons->addWidget(this->button_new);
    buttons->addWidget(this->button_duplicate);
    buttons->addWidget(this->button_delete);
    left_layout->addLayout(buttons);

    this->scroll = new QScrollArea(splitter);
    this->scroll->setWidgetResizable(true);
    splitter->addWidget(left);
    splitter->addWidget(this->scroll);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({260, 700});
    layout->addWidget(splitter, 1);

    connect(this->edit_filter, &QLineEdit::textChanged, this, &PBSFileEditor::filter_changed);
    connect(this->list, &QListWidget::currentRowChanged, this, &PBSFileEditor::current_changed);
    connect(this->button_new, &QPushButton::clicked, this, &PBSFileEditor::new_entry);
    connect(this->button_duplicate, &QPushButton::clicked, this, &PBSFileEditor::duplicate_entry);
    connect(this->button_delete, &QPushButton::clicked, this, &PBSFileEditor::delete_entry);

    this->build_list();
    if (this->list->count() > 0) this->list->setCurrentRow(0);
}

bool PBSFileEditor::save()
{
    if (this->doc == nullptr) return true;
    QString error;
    if (!this->doc->save(&error))
    {
        QMessageBox::critical(this, "PBS Editor", error);
        return false;
    }
    QStringList files = this->doc->files();
    this->label_files->setText("Files: PBS/" + files.join(", PBS/"));
    emit modified_changed(false);
    return true;
}

void PBSFileEditor::reload()
{
    if (this->doc == nullptr) return;
    QString error;
    if (!this->doc->load(&error))
    {
        QMessageBox::critical(this, "PBS Editor", error);
        return;
    }
    this->project->ids_changed(this->schema.base);
    if (this->lines_table)
    {
        this->build_lines_table();
    }
    else
    {
        QString id = this->current_index() >= 0 ? this->doc->sections.at(this->current_index()).id : QString();
        this->build_list();
        this->select(id);
        if (this->current_index() < 0 && this->list->count() > 0) this->list->setCurrentRow(0);
    }
    emit modified_changed(false);
}

void PBSFileEditor::select(QString id)
{
    if (this->doc == nullptr || this->list == nullptr) return;
    int index = this->doc->find(id);
    for (int row = 0; row < this->list->count(); row++)
        if (this->list->item(row)->data(Qt::UserRole).toInt() == index)
            this->list->setCurrentRow(row);
}

void PBSFileEditor::mark_modified()
{
    this->doc->modified = true;
    emit modified_changed(true);
}

int PBSFileEditor::current_index() const
{
    if (this->list == nullptr || this->list->currentItem() == nullptr) return -1;
    return this->list->currentItem()->data(Qt::UserRole).toInt();
}


// ---------------------------------------------------------------------------
// entry list

QString PBSFileEditor::item_text(int index) const
{
    const PBSSection &s = this->doc->sections.at(index);
    QString name = s.value("Name");
    if (this->schema.base == "map_metadata")
    {
        QString map = this->project->map_name(s.id.toInt());
        if (name.isEmpty()) name = map;
        else if (!map.isEmpty() && map != name) name += " (" + map + ")";
    }
    if (this->schema.base == "metadata")
        name = s.id.trimmed() == "0" ? "Global metadata" : "Player " + s.id.trimmed() + " " + s.value("TrainerType");
    if (this->schema.base == "battle_tower_trainers" || s.value("Type").length() > 0)
        name = (s.value("Type") + " " + s.value("Name")).trimmed();
    if (name.isEmpty() && !s.comment.isEmpty()) name = s.comment;
    return name.isEmpty() ? s.id : s.id + "  –  " + name;
}

void PBSFileEditor::build_list()
{
    this->updating = true;
    this->list->clear();
    for (int i = 0; i < this->doc->sections.count(); i++)
    {
        QListWidgetItem *item = new QListWidgetItem(this->item_text(i), this->list);
        item->setData(Qt::UserRole, i);
        item->setIcon(this->project->images()->list_icon(this->schema.base, this->doc->sections.at(i)));
    }
    this->updating = false;
    this->filter_changed(this->edit_filter->text());
}

void PBSFileEditor::update_item(int index)
{
    for (int row = 0; row < this->list->count(); row++)
        if (this->list->item(row)->data(Qt::UserRole).toInt() == index)
        {
            this->list->item(row)->setText(this->item_text(index));
            this->list->item(row)->setIcon(this->project->images()->list_icon(this->schema.base, this->doc->sections.at(index)));
        }
}

void PBSFileEditor::filter_changed(QString text)
{
    for (int row = 0; row < this->list->count(); row++)
        this->list->item(row)->setHidden(!text.isEmpty() && !this->list->item(row)->text().contains(text, Qt::CaseInsensitive));
}

void PBSFileEditor::current_changed()
{
    if (this->updating) return;
    this->build_form(this->current_index());
}

bool PBSFileEditor::ask_id(QString title, QString *id)
{
    QString hint = this->schema.id_description;
    while (true)
    {
        bool ok;
        QString value = QInputDialog::getText(this, title, hint, QLineEdit::Normal, *id, &ok).trimmed();
        if (!ok) return false;
        if (this->schema.id_type == "m") value = value.toUpper().replace(' ', '_');
        if (value.isEmpty()) continue;
        if (this->doc->find(value) >= 0 && this->schema.base != "battle_facility_lists")
        {
            QMessageBox::warning(this, title, "The ID " + value + " exists already.");
            *id = value;
            continue;
        }
        *id = value;
        return true;
    }
}

void PBSFileEditor::new_entry()
{
    QString id;
    if (this->schema.id_type == "u" && !this->doc->sections.isEmpty()) //next free number
    {
        int max = -1;
        for (const PBSSection &s : this->doc->sections) max = qMax(max, s.id.toInt());
        id = QString::number(max + 1);
        if (this->schema.base == "map_metadata") id = QString("%1").arg(max + 1, 3, 10, QChar('0'));
    }
    if (!this->ask_id("New entry", &id)) return;

    PBSSection s;
    s.id = id;
    if (this->schema.comments)
        s.comment = this->project->map_name(id.toInt());
    if (this->schema.fields_for(id).count() > 0 && this->schema.fields_for(id).first().key == "Name" && this->schema.id_type == "m")
        s.fields.append(PBSKeyValue("Name", id.left(1) + id.mid(1).toLower()));
    this->doc->sections.append(s);
    this->mark_modified();
    this->project->ids_changed(this->schema.base);
    this->edit_filter->clear();
    this->build_list();
    this->list->setCurrentRow(this->list->count() - 1);
}

void PBSFileEditor::duplicate_entry()
{
    int index = this->current_index();
    if (index < 0) return;
    QString id = this->doc->sections.at(index).id;
    if (!this->ask_id("Duplicate " + id, &id)) return;
    PBSSection s = this->doc->sections.at(index);
    s.id = id;
    this->doc->sections.insert(index + 1, s);
    this->mark_modified();
    this->project->ids_changed(this->schema.base);
    this->build_list();
    this->select(id);
}

void PBSFileEditor::delete_entry()
{
    int index = this->current_index();
    if (index < 0) return;
    QString id = this->doc->sections.at(index).id;
    if (QMessageBox::question(this, "Delete", "Delete " + id + "?\nOther files might still refer to it.") != QMessageBox::Yes)
        return;
    this->doc->sections.removeAt(index);
    this->mark_modified();
    this->project->ids_changed(this->schema.base);
    int row = this->list->currentRow();
    this->build_list();
    if (this->list->count() > 0) this->list->setCurrentRow(qMin(row, this->list->count() - 1));
    else this->clear_form();
}


// ---------------------------------------------------------------------------
// form

void PBSFileEditor::clear_form()
{
    this->field_widgets.clear();
    this->pokemon_widgets.clear();
    this->id_widget = nullptr;
    this->team_list = nullptr;
    this->pokemon_form = nullptr;
    this->pokemon_layout = nullptr;
    this->section_lines = nullptr;
    this->preview = nullptr;
    this->preview_layout = nullptr;
    QWidget *old = this->scroll->takeWidget();
    if (old) old->deleteLater();
    this->form = nullptr;
}

static QWidget *with_description(QWidget *editor, QString description, QWidget *parent)
{
    if (description.isEmpty()) return editor;
    QWidget *box = new QWidget(parent);
    QVBoxLayout *l = new QVBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 4);
    l->setSpacing(1);
    l->addWidget(editor);
    QLabel *desc = new QLabel(description, box);
    desc->setWordWrap(true);
    desc->setStyleSheet("color: gray; font-size: 11px;");
    l->addWidget(desc);
    return box;
}

void PBSFileEditor::build_form(int index)
{
    this->clear_form();
    if (index < 0 || index >= this->doc->sections.count()) return;
    const PBSSection &s = this->doc->sections.at(index);
    this->form_id = s.id;

    this->form = new QWidget();
    QVBoxLayout *outer = new QVBoxLayout(this->form);
    this->preview = new QWidget(this->form);
    this->preview_layout = new QHBoxLayout(this->preview);
    this->preview_layout->setContentsMargins(0, 0, 0, 8);
    outer->addWidget(this->preview);
    QFormLayout *layout = new QFormLayout();
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    outer->addLayout(layout);

    //ID
    PBSField id_field{"ID", this->schema.id_type, this->schema.id_enums, this->schema.id_description, {}};
    if (id_field.type == "u" || id_field.type == "q" || id_field.type == "s") id_field.type = "s"; //keep "002" as written
    this->id_widget = new PBSFieldWidget(id_field, this->project, this->form);
    this->id_widget->set_values({s.id});
    connect(this->id_widget, &PBSFieldWidget::changed, this, [this]() {
        QString value = this->id_widget->file_values().value(0);
        this->id_changed(value == this->form_id ? value : PBSDocument::split_csv(value).join(","));
    });
    QLabel *id_label = new QLabel("<b>ID</b>", this->form);
    layout->addRow(id_label, with_description(this->id_widget, this->schema.id_description, this->form));

    if (this->schema.comments)
    {
        QLineEdit *comment = new QLineEdit(s.comment, this->form);
        connect(comment, &QLineEdit::textChanged, this, [this, index](QString text) {
            if (text.trimmed() == this->doc->sections.at(index).comment) return;
            this->doc->sections[index].comment = text.trimmed();
            this->mark_modified();
        });
        layout->addRow("Comment", with_description(comment, "Shown after the ID in the file, e.g. the map name.", this->form));
    }

    if (this->schema.kind == PBSFileSchema::SECTION_LINES)
    {
        this->section_lines = new QPlainTextEdit(s.lines.join("\n"), this->form);
        this->section_lines->setMinimumHeight(400);
        connect(this->section_lines, &QPlainTextEdit::textChanged, this, [this, index]() {
            QStringList lines;
            for (QString l : this->section_lines->toPlainText().split('\n'))
                if (!l.trimmed().isEmpty()) lines.append(l.trimmed());
            if (lines == this->doc->sections.at(index).lines) return;
            this->doc->sections[index].lines = lines;
            this->mark_modified();
        });
        layout->addRow("Content", with_description(this->section_lines, this->schema.description, this->form));
    }

    //fields of the schema, then fields the schema does not know
    QList<PBSField> fields = this->schema.fields_for(s.id);
    QSet<QString> known;
    for (const PBSField &f : fields) known.insert(f.key);
    for (const PBSKeyValue &kv : s.fields)
        if (!known.contains(kv.first))
        {
            known.insert(kv.first);
            fields.append(PBSField{kv.first, "^q", {}, "Not part of the Essentials v21.1 schema, kept as it is.", {"Value"}});
        }

    for (const PBSField &f : fields)
    {
        PBSFieldWidget *w = new PBSFieldWidget(f, this->project, this->form);
        w->set_values(s.values(f.key));
        connect(w, &PBSFieldWidget::changed, this, [this, w]() { this->field_changed(w); });
        QLabel *label = new QLabel(f.key, this->form);
        label->setToolTip(f.description);
        layout->addRow(label, with_description(w, f.description, this->form));
        this->field_widgets.append(w);
    }

    if (this->schema.kind == PBSFileSchema::TRAINERS)
        this->build_team(outer);

    outer->addStretch(1);
    this->scroll->setWidget(this->form);
    this->update_preview(index);
}

void PBSFileEditor::update_preview(int index)
{
    if (this->preview_layout == nullptr) return;
    QLayoutItem *old;
    while ((old = this->preview_layout->takeAt(0)) != nullptr)
    {
        if (old->widget()) old->widget()->deleteLater();
        delete old;
    }
    QList<QPair<QString, QPixmap>> images;
    if (index >= 0 && index < this->doc->sections.count())
        images = this->project->images()->for_section(this->schema.base, this->doc->sections.at(index));
    this->preview->setVisible(!images.isEmpty());
    for (const auto &image : images)
    {
        QPixmap p = image.second;
        //small pixel art (items, charsets, type icons) is shown twice as large, big sprites at most 112 px
        if (p.height() <= 64 && p.width() <= 128) p = p.scaled(p.size() * 2, Qt::KeepAspectRatio, Qt::FastTransformation);
        else if (p.height() > 112) p = p.scaledToHeight(112, Qt::FastTransformation);
        QWidget *box = new QWidget(this->preview);
        QVBoxLayout *l = new QVBoxLayout(box);
        l->setContentsMargins(0, 0, 8, 0);
        l->setSpacing(2);
        QLabel *picture = new QLabel(box);
        picture->setPixmap(p);
        picture->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);
        picture->setStyleSheet("background: rgba(128,128,128,40); border-radius: 4px; padding: 4px;");
        QLabel *caption = new QLabel(image.first, box);
        caption->setAlignment(Qt::AlignHCenter);
        caption->setStyleSheet("color: gray; font-size: 11px;");
        l->addWidget(picture, 1);
        l->addWidget(caption);
        this->preview_layout->addWidget(box, 0, Qt::AlignBottom);
    }
    this->preview_layout->addStretch(1);
}

void PBSFileEditor::field_changed(PBSFieldWidget *w)
{
    int index = this->current_index();
    if (index < 0) return;
    QStringList values = w->file_values();
    if (values == this->doc->sections.at(index).values(w->field().key)) return;
    this->doc->sections[index].set_values(w->field().key, values);
    this->mark_modified();
    QString key = w->field().key;
    if (key == "Name" || key == "Type" || key == "TrainerType")
        this->update_item(index);
    if (key == "Type" || key == "TrainerType" || key == "IconPosition" || key.endsWith("Charset"))
        this->update_preview(index);
}

void PBSFileEditor::id_changed(QString id)
{
    int index = this->current_index();
    if (index < 0) return;
    id = id.trimmed();
    if (id == this->doc->sections.at(index).id.trimmed())
    {
        this->id_widget->setStyleSheet(QString());
        this->id_widget->setToolTip(QString());
        return;
    }
    int other = this->doc->find(id);
    bool valid = !id.isEmpty() && (other < 0 || other == index || this->schema.base == "battle_facility_lists");
    this->id_widget->setStyleSheet(valid ? QString() : "background: #ffd0d0;");
    this->id_widget->setToolTip(valid ? QString() : "The ID is empty or exists already.");
    if (!valid) return;

    bool rebuild = !this->schema.alt_fields.isEmpty() && ((this->form_id.trimmed() == "0") != (id == "0"));
    this->doc->sections[index].id = id;
    this->mark_modified();
    this->project->ids_changed(this->schema.base);
    this->update_item(index);
    this->update_preview(index);
    if (rebuild) //metadata: global <-> player fields
        QTimer::singleShot(0, this, [this, index]() { this->build_form(index); });
}


// ---------------------------------------------------------------------------
// trainers: team

void PBSFileEditor::build_team(QVBoxLayout *layout)
{
    QGroupBox *group = new QGroupBox("Pokémon", this->form);
    QHBoxLayout *h = new QHBoxLayout(group);
    QVBoxLayout *left = new QVBoxLayout();
    this->team_list = new QListWidget(group);
    this->team_list->setIconSize(QSize(32, 32));
    this->team_list->setMaximumWidth(220);
    left->addWidget(this->team_list, 1);
    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *add = new QPushButton("Add", group);
    QPushButton *remove = new QPushButton("Remove", group);
    QPushButton *up = new QPushButton("Up", group);
    QPushButton *down = new QPushButton("Down", group);
    for (QPushButton *b : {add, remove, up, down}) buttons->addWidget(b);
    left->addLayout(buttons);
    h->addLayout(left);
    this->pokemon_form = new QWidget(group);
    this->pokemon_layout = new QVBoxLayout(this->pokemon_form);
    this->pokemon_layout->setContentsMargins(0, 0, 0, 0);
    h->addWidget(this->pokemon_form, 1);
    layout->addWidget(group);

    connect(this->team_list, &QListWidget::currentRowChanged, this, &PBSFileEditor::show_pokemon);
    connect(add, &QPushButton::clicked, this, [this]() {
        int index = this->current_index();
        QList<PBSPokemon> &team = this->doc->sections[index].pokemon;
        if (team.count() >= 6 && QMessageBox::question(this, "Pokémon", "The team has 6 Pokémon already. Add another one?") != QMessageBox::Yes)
            return;
        team.append(PBSPokemon{team.isEmpty() ? "PIKACHU,5" : team.last().value, {}});
        this->mark_modified();
        this->update_team_list();
        this->team_list->setCurrentRow(team.count() - 1);
    });
    connect(remove, &QPushButton::clicked, this, [this]() {
        int index = this->current_index(), row = this->team_list->currentRow();
        if (row < 0) return;
        this->doc->sections[index].pokemon.removeAt(row);
        this->mark_modified();
        this->update_team_list();
        this->team_list->setCurrentRow(qMin(row, this->team_list->count() - 1));
    });
    auto move = [this](int delta) {
        int index = this->current_index(), row = this->team_list->currentRow();
        QList<PBSPokemon> &team = this->doc->sections[index].pokemon;
        if (row < 0 || row + delta < 0 || row + delta >= team.count()) return;
        team.swapItemsAt(row, row + delta);
        this->mark_modified();
        this->update_team_list();
        this->team_list->setCurrentRow(row + delta);
    };
    connect(up, &QPushButton::clicked, this, [move]() { move(-1); });
    connect(down, &QPushButton::clicked, this, [move]() { move(1); });

    this->update_team_list();
    if (this->team_list->count() > 0) this->team_list->setCurrentRow(0);
}

void PBSFileEditor::update_team_list()
{
    int index = this->current_index();
    int row = this->team_list->currentRow();
    this->team_list->blockSignals(true);
    this->team_list->clear();
    for (const PBSPokemon &p : this->doc->sections.at(index).pokemon)
    {
        QStringList v = PBSDocument::split_csv(p.value);
        QString form;
        for (const PBSKeyValue &kv : p.fields) if (kv.first == "Form") form = kv.second.trimmed();
        QListWidgetItem *item = new QListWidgetItem(QString("%1  Lv. %2").arg(v.value(0), v.value(1)), this->team_list);
        item->setIcon(QIcon(this->project->images()->pokemon_icon(v.value(0).trimmed(), form)));
    }
    this->team_list->blockSignals(false);
    if (row >= 0 && row < this->team_list->count()) this->team_list->setCurrentRow(row);
}

void PBSFileEditor::show_pokemon(int row)
{
    this->pokemon_widgets.clear();
    QLayoutItem *item;
    while ((item = this->pokemon_layout->takeAt(0)) != nullptr)
    {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    int index = this->current_index();
    if (row < 0 || index < 0 || row >= this->doc->sections.at(index).pokemon.count()) return;
    const PBSPokemon &p = this->doc->sections.at(index).pokemon.at(row);

    QWidget *box = new QWidget(this->pokemon_form);
    QFormLayout *form = new QFormLayout(box);
    form->setContentsMargins(0, 0, 0, 0);
    PBSField main_field{"Pokemon", "ev", {"@Species", ""}, "Species and level.", {"Species", "Level"}};
    PBSFieldWidget *main = new PBSFieldWidget(main_field, this->project, box);
    main->set_values({p.value});
    connect(main, &PBSFieldWidget::changed, this, [this, main, index, row]() {
        QString value = main->file_values().value(0);
        if (value == this->doc->sections.at(index).pokemon.at(row).value) return;
        this->doc->sections[index].pokemon[row].value = value;
        this->mark_modified();
        QStringList v = PBSDocument::split_csv(main->values().value(0));
        if (this->team_list->item(row))
        {
            this->team_list->item(row)->setText(QString("%1  Lv. %2").arg(v.value(0), v.value(1)));
            this->team_list->item(row)->setIcon(QIcon(this->project->images()->pokemon_icon(v.value(0).trimmed())));
        }
    });
    form->addRow("<b>Pokémon</b>", main);

    for (const PBSField &f : this->schema.sub_fields)
    {
        PBSFieldWidget *w = new PBSFieldWidget(f, this->project, box);
        QStringList values;
        for (const PBSKeyValue &kv : p.fields)
            if (kv.first == f.key) values.append(kv.second);
        w->set_values(values);
        connect(w, &PBSFieldWidget::changed, this, [this, w, index, row]() {
            QList<PBSKeyValue> &fields = this->doc->sections[index].pokemon[row].fields;
            QString key = w->field().key;
            QStringList old;
            for (const PBSKeyValue &kv : fields) if (kv.first == key) old.append(kv.second);
            if (old == w->file_values()) return;
            int pos = -1;
            for (int i = fields.count() - 1; i >= 0; i--)
                if (fields.at(i).first == key) { pos = i; fields.removeAt(i); }
            if (pos < 0) pos = fields.count();
            for (const QString &v : w->file_values()) fields.insert(pos++, PBSKeyValue(key, v));
            this->mark_modified();
        });
        QLabel *label = new QLabel(f.key, box);
        label->setToolTip(f.description);
        form->addRow(label, with_description(w, f.description, box));
        this->pokemon_widgets.append(w);
    }
    this->pokemon_layout->addWidget(box);
}


// ---------------------------------------------------------------------------
// LINES files (battle tower Pokémon): one record per line, separated by ";"

void PBSFileEditor::build_lines_table()
{
    if (this->lines_table == nullptr)
    {
        this->lines_table = new QTableWidget(0, this->schema.fields.count(), this);
        QStringList headers;
        QString types;
        QList<QStringListModel*> models;
        for (const PBSField &f : this->schema.fields)
        {
            headers.append(f.key);
            types += f.type.right(1);
            models.append(this->project->model(f.enums.value(0)));
        }
        this->lines_table->setHorizontalHeaderLabels(headers);
        this->lines_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        this->lines_table->setEditTriggers(QAbstractItemView::AllEditTriggers);
        this->lines_table->setItemDelegate(new PBSTableDelegate(types, models, this->lines_table));
        connect(this->lines_table, &QTableWidget::itemChanged, this, [this]() { if (!this->updating) this->lines_changed(); });
    }
    this->updating = true;
    this->lines_table->setRowCount(this->doc->lines.count());
    for (int r = 0; r < this->doc->lines.count(); r++)
    {
        QStringList parts = this->doc->lines.at(r).split(';');
        for (int c = 0; c < this->lines_table->columnCount(); c++)
            this->lines_table->setItem(r, c, new QTableWidgetItem(parts.value(c).trimmed()));
    }
    this->updating = false;
}

void PBSFileEditor::lines_changed()
{
    QStringList lines;
    for (int r = 0; r < this->lines_table->rowCount(); r++)
    {
        QStringList parts;
        bool empty = true;
        for (int c = 0; c < this->lines_table->columnCount(); c++)
        {
            QTableWidgetItem *item = this->lines_table->item(r, c);
            QString text = item ? item->text().trimmed() : QString();
            if (!text.isEmpty()) empty = false;
            parts.append(text);
        }
        if (!empty) lines.append(parts.join(";"));
    }
    //compare without the spaces the table drops
    QStringList old;
    for (const QString &l : this->doc->lines)
    {
        QStringList parts = l.split(';');
        for (QString &p : parts) p = p.trimmed();
        while (parts.count() < this->lines_table->columnCount()) parts.append(QString());
        old.append(parts.mid(0, qMax(int(parts.count()), int(this->lines_table->columnCount()))).join(";"));
    }
    QStringList now;
    for (const QString &l : lines)
    {
        QStringList parts = l.split(';');
        while (parts.count() < this->lines_table->columnCount()) parts.append(QString());
        now.append(parts.join(";"));
    }
    if (now == old) return;
    this->doc->lines = lines;
    this->mark_modified();
}
