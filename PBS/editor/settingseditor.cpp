#include "settingseditor.h"
#include "pbswidgets.h"

#include "RXIO2/rpgdb.h"

#include <QCheckBox>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSplitter>
#include <QVBoxLayout>
#include <QtEndian>

// ---------------------------------------------------------------------------
// Scripts.rxdata entries: [size, base64(name), base64(zlib data without qCompress header)]

static QString decode_script(const QJsonArray &entry, QString *name)
{
    if (name) *name = QString::fromUtf8(QByteArray::fromBase64(entry.at(1).toVariant().toByteArray()));
    QByteArray header(4, 0);
    qToBigEndian<quint32>(quint32(entry.at(0).toInt()), header.data());
    return QString::fromUtf8(qUncompress(header + QByteArray::fromBase64(entry.at(2).toVariant().toByteArray())));
}

static QJsonArray encode_script(QJsonArray entry, QString text)
{
    QByteArray data = qCompress(text.toUtf8());
    quint32 size = qFromBigEndian<quint32>(data.constData());
    data.remove(0, 4);
    entry[0] = int(size);
    entry[2] = QString(data.toBase64());
    return entry;
}


// ---------------------------------------------------------------------------
// parsing

int SettingsEditor::bracket_depth(QString text)
{
    int depth = 0;
    QChar quote;
    for (int i = 0; i < text.length(); i++)
    {
        QChar c = text.at(i);
        if (!quote.isNull())
        {
            if (c == '\\') i++;
            else if (c == quote) quote = QChar();
            continue;
        }
        if (c == '"' || c == '\'') quote = c;
        else if (c == '#') { while (i < text.length() && text.at(i) != '\n') i++; }
        else if (c == '(' || c == '[' || c == '{') depth++;
        else if (c == ')' || c == ']' || c == '}') depth--;
    }
    return depth;
}

//position of a trailing comment outside of strings, -1 if none
static int comment_pos(QString text)
{
    QChar quote;
    for (int i = 0; i < text.length(); i++)
    {
        QChar c = text.at(i);
        if (!quote.isNull())
        {
            if (c == '\\') i++;
            else if (c == quote) quote = QChar();
            continue;
        }
        if (c == '"' || c == '\'') quote = c;
        else if (c == '#') return i;
    }
    return -1;
}

bool SettingsEditor::parse(QString text, SettingsScript *script)
{
    script->eol = text.contains("\r\n") ? "\r\n" : "\n";
    QStringList lines = text.split('\n');
    for (QString &l : lines) if (l.endsWith('\r')) l.chop(1);

    static const QRegularExpression constant("^(  ([A-Z][A-Z0-9_]*)\\s*=\\s*)(.*)$");
    bool inside = false, found = false;
    SettingsChunk raw;
    QStringList comments; //comment lines directly above
    auto flush = [&]() {
        if (!raw.raw.isEmpty()) script->chunks.append(raw);
        raw = SettingsChunk();
    };

    for (int i = 0; i < lines.count(); i++)
    {
        const QString &line = lines.at(i);
        if (!inside)
        {
            raw.raw.append(line);
            if (line.startsWith("module Settings")) inside = found = true;
            continue;
        }
        if (line.startsWith("end"))
        {
            inside = false;
            raw.raw.append(line);
            continue;
        }
        QRegularExpressionMatch m = constant.match(line);
        if (!m.hasMatch())
        {
            raw.raw.append(line);
            QString t = line.trimmed();
            if (t.startsWith("#") && !t.startsWith("#==") && !t.startsWith("#--")) comments.append(t.mid(1).trimmed());
            else comments.clear();
            continue;
        }

        SettingsChunk s;
        s.is_setting = true;
        s.name = m.captured(2);
        s.prefix = m.captured(1);
        s.description = comments.join(" ");
        comments.clear();
        QString value = m.captured(3);
        int depth = bracket_depth(value);
        if (depth > 0)
        {
            while (depth > 0 && i + 1 < lines.count())
            {
                i++;
                value += "\n" + lines.at(i);
                depth = bracket_depth(value);
            }
        }
        else
        {
            int c = comment_pos(value);
            if (c >= 0)
            {
                s.comment = value.mid(c);
                value = value.left(c);
            }
            //keep the spaces before the comment in the comment
            int trimmed = value.length();
            while (trimmed > 0 && value.at(trimmed - 1).isSpace()) trimmed--;
            s.comment = value.mid(trimmed) + s.comment;
            value = value.left(trimmed);
        }
        s.value = value;
        flush();
        script->chunks.append(s);
    }
    flush();
    return found;
}

QString SettingsScript::text() const
{
    QStringList lines;
    for (const SettingsChunk &c : this->chunks)
    {
        if (!c.is_setting) lines.append(c.raw);
        else lines.append((c.prefix + c.value + c.comment).split('\n'));
    }
    return lines.join(this->eol);
}


// ---------------------------------------------------------------------------
// editor

SettingsEditor::SettingsEditor(RPGDB *db, QWidget *parent) : QWidget(parent), db(db)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    QLabel *title = new QLabel("<b>Settings (Scripts)</b>", this);
    title->setStyleSheet("font-size: 15px;");
    layout->addWidget(title);
    this->label_info = new QLabel(this);
    this->label_info->setWordWrap(true);
    layout->addWidget(this->label_info);

    QSplitter *splitter = new QSplitter(this);
    QWidget *left = new QWidget(splitter);
    QVBoxLayout *left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 0, 0);
    this->list = new QListWidget(left);
    left_layout->addWidget(this->list);
    QWidget *right = new QWidget(splitter);
    QVBoxLayout *right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(0, 0, 0, 0);
    this->edit_filter = new QLineEdit(right);
    this->edit_filter->setPlaceholderText("Filter settings (name or description)");
    this->edit_filter->setClearButtonEnabled(true);
    right_layout->addWidget(this->edit_filter);
    this->scroll = new QScrollArea(right);
    this->scroll->setWidgetResizable(true);
    right_layout->addWidget(this->scroll, 1);
    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({220, 740});
    layout->addWidget(splitter, 1);

    connect(this->list, &QListWidget::currentRowChanged, this, &SettingsEditor::build_form);
    connect(this->edit_filter, &QLineEdit::textChanged, this, &SettingsEditor::filter_changed);
    this->reload();
}

bool SettingsEditor::is_modified() const
{
    for (const SettingsScript &s : this->scripts)
        if (s.modified) return true;
    return false;
}

void SettingsEditor::reload()
{
    this->scripts.clear();
    QJsonArray all = this->db->get_scripts();
    for (int i = 0; i < all.count(); i++)
    {
        QJsonArray entry = all.at(i).toArray();
        if (entry.count() < 3) continue;
        SettingsScript script;
        script.index = i;
        QString text = decode_script(entry, &script.name);
        if (!text.contains("module Settings")) continue;
        if (parse(text, &script))
        {
            bool any = false;
            for (const SettingsChunk &c : script.chunks) any |= c.is_setting;
            if (any) this->scripts.append(script);
        }
    }

    int row = qMax(0, this->list->currentRow());
    this->list->blockSignals(true);
    this->list->clear();
    for (const SettingsScript &s : this->scripts)
        this->list->addItem(s.name.isEmpty() ? QString("Script %1").arg(s.index + 1) : s.name);
    this->list->blockSignals(false);

    this->label_info->setText(this->scripts.isEmpty()
        ? "No script with \"module Settings\" constants found. Is this an Essentials project?"
        : "Constants of \"module Settings\" in Scripts.rxdata. Values are Ruby expressions. "
          "Saving writes Scripts.rxdata directly (the other data files are not touched).");
    if (this->list->count() > 0) this->list->setCurrentRow(qMin(row, this->list->count() - 1));
    this->build_form(this->list->currentRow());
    emit modified_changed(false);
}

void SettingsEditor::mark_modified(int script)
{
    this->scripts[script].modified = true;
    emit modified_changed(true);
}

void SettingsEditor::build_form(int index)
{
    this->rows.clear();
    QWidget *old = this->scroll->takeWidget();
    if (old) old->deleteLater();
    if (index < 0 || index >= this->scripts.count()) return;

    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    QWidget *form = new QWidget();
    QVBoxLayout *layout = new QVBoxLayout(form);
    const QList<SettingsChunk> &chunks = this->scripts.at(index).chunks;
    for (int c = 0; c < chunks.count(); c++)
    {
        const SettingsChunk &chunk = chunks.at(c);
        if (!chunk.is_setting)
        {
            bool separator = false;
            for (const QString &l : chunk.raw) separator |= l.trimmed().startsWith("#==");
            if (separator && c > 0)
            {
                QFrame *line = new QFrame(form);
                line->setFrameShape(QFrame::HLine);
                line->setFrameShadow(QFrame::Sunken);
                layout->addWidget(line);
                this->rows.append(line);
            }
            continue;
        }

        QWidget *row = new QWidget(form);
        row->setProperty("search", chunk.name + " " + chunk.description);
        QVBoxLayout *rl = new QVBoxLayout(row);
        rl->setContentsMargins(0, 2, 0, 4);
        rl->setSpacing(2);
        QString value = chunk.value.trimmed();

        auto set_value = [this, index, c](QString v) {
            if (this->scripts.at(index).chunks.at(c).value == v) return;
            this->scripts[index].chunks[c].value = v;
            this->mark_modified(index);
        };

        if (value == "true" || value == "false")
        {
            QCheckBox *box = new QCheckBox(chunk.name, row);
            box->setFont(mono);
            box->setChecked(value == "true");
            connect(box, &QCheckBox::toggled, this, [set_value](bool on) { set_value(on ? "true" : "false"); });
            rl->addWidget(box);
        }
        else
        {
            QLabel *name = new QLabel("<b>" + chunk.name + "</b>", row);
            name->setFont(mono);
            name->setTextInteractionFlags(Qt::TextSelectableByMouse);
            rl->addWidget(name);
            if (chunk.value.contains('\n'))
            {
                QPlainTextEdit *edit = new QPlainTextEdit(chunk.value, row);
                edit->setFont(mono);
                edit->setLineWrapMode(QPlainTextEdit::NoWrap);
                int lines = qMin(20, int(chunk.value.count('\n')) + 2);
                edit->setFixedHeight(QFontMetrics(mono).lineSpacing() * lines + 12);
                connect(edit, &QPlainTextEdit::textChanged, this, [this, edit, set_value]() {
                    QString v = edit->toPlainText();
                    edit->setStyleSheet(bracket_depth(v) == 0 ? QString() : "background: #ffd0d0;");
                    set_value(v);
                });
                rl->addWidget(edit);
            }
            else
            {
                QLineEdit *edit = new QLineEdit(chunk.value, row);
                edit->setFont(mono);
                connect(edit, &QLineEdit::textChanged, this, [edit, set_value](QString v) {
                    edit->setStyleSheet(bracket_depth(v) == 0 && !v.trimmed().isEmpty() ? QString() : "background: #ffd0d0;");
                    set_value(v);
                });
                rl->addWidget(edit);
            }
        }
        if (!chunk.description.isEmpty())
        {
            QLabel *desc = new QLabel(chunk.description, row);
            desc->setWordWrap(true);
            desc->setStyleSheet("color: gray; font-size: 11px;");
            rl->addWidget(desc);
        }
        layout->addWidget(row);
        this->rows.append(row);
    }
    layout->addStretch(1);
    for (QWidget *w : form->findChildren<QWidget*>()) w->installEventFilter(PBSWheelGuard::instance());
    this->scroll->setWidget(form);
    this->filter_changed(this->edit_filter->text());
}

void SettingsEditor::filter_changed(QString text)
{
    for (QWidget *row : this->rows)
    {
        QString search = row->property("search").toString();
        if (search.isEmpty()) row->setVisible(text.isEmpty()); //separators
        else row->setVisible(text.isEmpty() || search.contains(text, Qt::CaseInsensitive));
    }
}

bool SettingsEditor::save()
{
    if (!this->is_modified()) return true;
    for (const SettingsScript &s : this->scripts)
        for (const SettingsChunk &c : s.chunks)
            if (c.is_setting && (bracket_depth(c.value) != 0 || c.value.trimmed().isEmpty()))
            {
                QMessageBox::critical(this, "Settings", QString("%1 in %2 has no valid value (empty or unbalanced brackets). Nothing was saved.").arg(c.name, s.name));
                return false;
            }

    QJsonArray all = this->db->get_scripts();
    for (SettingsScript &s : this->scripts)
        if (s.modified && s.index < all.count())
            all[s.index] = encode_script(all.at(s.index).toArray(), s.text());
    if (!this->db->save_scripts(all))
    {
        QMessageBox::critical(this, "Settings", "Scripts.rxdata could not be written.");
        return false;
    }
    for (SettingsScript &s : this->scripts) s.modified = false;
    emit modified_changed(false);
    return true;
}
