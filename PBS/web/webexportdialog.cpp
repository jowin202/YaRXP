#include "webexportdialog.h"
#include "ui_webexportdialog.h"

#include "webexporter.h"
#include "webserver.h"
#include "RXIO2/rpgdb.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

WebExportDialog::WebExportDialog(RPGDB *db, QWidget *parent)
    : QDialog(parent), db(db), ui(new Ui::WebExportDialog)
{
    ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose);
    this->server = new WebServer(this);
    this->watch_timer = new QTimer(this);
    this->watch_timer->setInterval(1500);
    connect(this->watch_timer, &QTimer::timeout, this, &WebExportDialog::check_changes);

    this->ui->combo_lang->addItem("English", "en");
    this->ui->combo_lang->addItem("Deutsch", "de");
    auto native = [](QStringList l) { for (QString &s : l) s = QDir::toNativeSeparators(s); return l.join("\n"); };
    this->ui->edit_fluidsynth->setToolTip("Empty: searched in PATH and in\n" + native(MidiRenderer::default_program_dirs("fluidsynth")));
    this->ui->edit_ffmpeg->setToolTip("Empty: searched in PATH and in\n" + native(MidiRenderer::default_program_dirs("ffmpeg")));
    this->ui->edit_soundfont->setToolTip("Empty: mkxp.json \"midiSoundFont\" or a .sf2 in the project folder, otherwise\n" +
                                         native(MidiRenderer::default_soundfonts()));
    this->connect_browse(this->ui->button_engine_folder, this->ui->edit_engine_folder, true, "Engine folder");
    this->connect_browse(this->ui->button_target, this->ui->edit_target, true, "Folder of the web version (created or updated)");
    this->connect_browse(this->ui->button_fluidsynth, this->ui->edit_fluidsynth, false, "fluidsynth program");
    this->connect_browse(this->ui->button_ffmpeg, this->ui->edit_ffmpeg, false, "ffmpeg program");
    this->connect_browse(this->ui->button_soundfont, this->ui->edit_soundfont, false, "SoundFont (*.sf2)");

    // ---- settings
    QSettings settings;
    this->ui->edit_target->setText(settings.value(settings_key("target")).toString());
    (settings.value(settings_key("zip"), false).toBool() ? this->ui->radio_zip : this->ui->radio_folder)->setChecked(true);
    this->ui->combo_lang->setCurrentIndex(qMax(0, this->ui->combo_lang->findData(settings.value("web_export/lang", "en").toString())));
    this->ui->check_engine_folder->setChecked(settings.value("web_export/use_engine_folder", false).toBool());
    this->ui->edit_engine_folder->setText(settings.value("web_export/engine_folder").toString());
    this->ui->edit_fluidsynth->setText(settings.value("web_export/fluidsynth").toString());
    this->ui->edit_ffmpeg->setText(settings.value("web_export/ffmpeg").toString());
    this->ui->edit_soundfont->setText(settings.value(settings_key("soundfont")).toString());
    this->ui->check_watch->setChecked(settings.value("web_export/watch", true).toBool());
    this->ui->check_reexport->setChecked(settings.value(settings_key("reexport"), false).toBool());

    // ---- connections
    connect(this->ui->button_export, &QPushButton::clicked, this, [this]() { this->do_export(false); });
    connect(this->ui->button_open, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(this->ui->edit_target->text().trimmed()));
    });
    connect(this->ui->button_play, &QPushButton::clicked, this, [this]() { this->play(false); });
    connect(this->ui->button_play_export, &QPushButton::clicked, this, [this]() { this->play(true); });
    connect(this->ui->button_stop, &QPushButton::clicked, this, &WebExportDialog::stop_server);
    connect(this->ui->button_close, &QPushButton::clicked, this, &QDialog::close);
    connect(this->server, &WebServer::midi_rendering, this, [this](QString file) { this->log("Converting music: " + file); });
    for (QLineEdit *e : {this->ui->edit_target, this->ui->edit_engine_folder})
        connect(e, &QLineEdit::textChanged, this, &WebExportDialog::update_state);
    for (QLineEdit *e : {this->ui->edit_fluidsynth, this->ui->edit_ffmpeg, this->ui->edit_soundfont})
        connect(e, &QLineEdit::editingFinished, this, &WebExportDialog::update_midi_info);
    connect(this->ui->check_engine_folder, &QCheckBox::toggled, this, &WebExportDialog::update_state);
    connect(this->ui->check_watch, &QCheckBox::toggled, this, &WebExportDialog::update_state);
    connect(this->ui->check_reexport, &QCheckBox::toggled, this, &WebExportDialog::update_state);

    this->update_midi_info();
    this->update_state();
}

WebExportDialog::~WebExportDialog()
{
    this->server->stop();
    delete ui;
}

void WebExportDialog::connect_browse(QToolButton *button, QLineEdit *edit, bool folder, QString title)
{
    connect(button, &QToolButton::clicked, this, [=]() {
        QString start = edit->text().trimmed();
        if (start.isEmpty()) start = folder ? QDir::homePath() : this->db->project_dir;
        QString chosen = folder ? QFileDialog::getExistingDirectory(this, title, start)
                                : QFileDialog::getOpenFileName(this, title, start);
        if (!chosen.isEmpty())
        {
            edit->setText(chosen);
            emit edit->editingFinished();
        }
    });
}

//per project, so every game remembers its own target folder
QString WebExportDialog::settings_key(QString name)
{
    return "web_export/" + QString(QDir(this->db->project_dir).absolutePath().toUtf8().toBase64()) + "/" + name;
}

void WebExportDialog::save_settings()
{
    QSettings settings;
    settings.setValue(settings_key("target"), this->ui->edit_target->text().trimmed());
    settings.setValue(settings_key("zip"), this->ui->radio_zip->isChecked());
    settings.setValue(settings_key("soundfont"), this->ui->edit_soundfont->text().trimmed());
    settings.setValue(settings_key("reexport"), this->ui->check_reexport->isChecked());
    settings.setValue("web_export/lang", this->lang());
    settings.setValue("web_export/use_engine_folder", this->ui->check_engine_folder->isChecked());
    settings.setValue("web_export/engine_folder", this->ui->edit_engine_folder->text().trimmed());
    settings.setValue("web_export/fluidsynth", this->ui->edit_fluidsynth->text().trimmed());
    settings.setValue("web_export/ffmpeg", this->ui->edit_ffmpeg->text().trimmed());
    settings.setValue("web_export/watch", this->ui->check_watch->isChecked());
}

MidiSettings WebExportDialog::midi_settings()
{
    MidiSettings m;
    m.fluidsynth = this->ui->edit_fluidsynth->text().trimmed();
    m.ffmpeg = this->ui->edit_ffmpeg->text().trimmed();
    m.soundfont = this->ui->edit_soundfont->text().trimmed();
    return m;
}

QString WebExportDialog::engine_folder()
{
    return this->ui->check_engine_folder->isChecked() ? this->ui->edit_engine_folder->text().trimmed() : QString();
}

QString WebExportDialog::lang()
{
    return this->ui->combo_lang->currentData().toString();
}

void WebExportDialog::log(QString message)
{
    this->ui->text_log->appendPlainText(message);
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

void WebExportDialog::update_state()
{
    bool has_project = !this->db->project_dir.isEmpty();
    QString target = this->ui->edit_target->text().trimmed();
    this->ui->edit_engine_folder->setEnabled(this->ui->check_engine_folder->isChecked());
    WebEngine engine(this->engine_folder());
    if (this->ui->check_engine_folder->isChecked())
        this->ui->label_engine->setText("Built-in: " + WebEngine::builtin_version() + "   –   in use: " +
                                    (engine.valid() ? engine.version() : QString("no index.html in this folder")));
    else
        this->ui->label_engine->setText("Built-in: " + WebEngine::builtin_version());

    bool idle = !this->running;
    this->ui->button_export->setEnabled(idle && has_project && !target.isEmpty() && engine.valid());
    this->ui->button_open->setEnabled(QDir(target).exists() && !target.isEmpty());
    this->ui->button_play->setEnabled(idle && has_project && engine.valid());
    this->ui->button_play_export->setEnabled(idle && WebExporter::is_web_export(target) && !target.isEmpty());
    this->ui->button_stop->setEnabled(this->server->running());
    this->ui->check_reexport->setEnabled(this->ui->check_watch->isChecked());
    this->ui->button_close->setEnabled(idle);

    if (this->server->running())
        this->ui->label_url->setText(QString("Running: <a href=\"%1\">%1</a>%2").arg(this->server->url(),
                                 this->server_from_export ? " (export)" : " (project)"));
    else
        this->ui->label_url->setText("Not running. Closing this window stops the server.");

    bool watch = this->server->running() && this->ui->check_watch->isChecked();
    if (watch && !this->watch_timer->isActive())
    {
        this->last_state = this->fingerprint();
        this->watch_timer->start();
    }
    else if (!watch)
        this->watch_timer->stop();
}

void WebExportDialog::update_midi_info()
{
    if (this->db->project_dir.isEmpty())
    {
        this->ui->label_midi->setText("No project is open.");
        return;
    }
    MidiRenderer midi(this->midi_settings(), this->db->project_dir);
    int count = 0;
    QStringList files = WebPlan::project_files(this->db->project_dir);
    QSet<QString> lower;
    for (const QString &f : files) lower.insert(f.toLower());
    for (const QString &f : files)
    {
        QString l = f.toLower();
        if (!l.endsWith(".mid") && !l.endsWith(".midi")) continue;
        QString base = l.left(l.lastIndexOf('.'));
        if (!lower.contains(base + ".ogg") && !lower.contains(base + ".mp3")) count++;
    }
    for (auto pair : {qMakePair(this->ui->edit_fluidsynth, midi.fluidsynth()), qMakePair(this->ui->edit_ffmpeg, midi.ffmpeg()),
                      qMakePair(this->ui->edit_soundfont, midi.soundfont())})
        if (pair.first->text().trimmed().isEmpty())
            pair.first->setPlaceholderText(pair.second.isEmpty() ? "not found (see tooltip for the searched places)"
                                                                 : "automatic: " + QDir::toNativeSeparators(pair.second));

    QString text;
    if (!count)
        text = "The game has no MIDI music without an OGG/MP3 version, nothing to convert.";
    else if (midi.ready())
        text = QString("%1 MIDI tracks: browsers cannot play MIDI, they are converted to %2 with fluidsynth and ffmpeg "
                       "(once, then cached). The sound can differ slightly from the game.")
                   .arg(count).arg(midi.extension().mid(1).toUpper());
    else
        text = QString("<b>%1 MIDI tracks stay silent in the browser</b> (%2). To convert them, install "
                       "<a href=\"https://www.fluidsynth.org\">fluidsynth</a> and <a href=\"https://ffmpeg.org\">ffmpeg</a> "
                       "(<code>%3</code>) or enter their paths below. "
                       "A SoundFont (.sf2) is needed too, best the one of the game.")
                   .arg(count).arg(midi.problem(), MidiRenderer::install_hint().toHtmlEscaped());
    this->ui->label_midi->setText(text);
}

bool WebExportDialog::do_export(bool quiet)
{
    if (this->db->project_dir.isEmpty()) return false;
    WebExporter::Options opt;
    opt.target = this->ui->edit_target->text().trimmed();
    opt.zip = this->ui->radio_zip->isChecked();
    opt.lang = this->lang();
    opt.engine_folder = this->engine_folder();
    opt.midi = this->midi_settings();
    if (opt.target.isEmpty()) return false;

    QDir target(opt.target);
    if (QDir::cleanPath(QDir(opt.target).absolutePath()).startsWith(QDir::cleanPath(QDir(this->db->project_dir).absolutePath()) + "/")
        || QDir(opt.target).absolutePath() == QDir(this->db->project_dir).absolutePath())
    {
        QMessageBox::warning(this, "Web Export", "The target folder must not be inside the project folder.");
        return false;
    }
    if (!quiet && target.exists() && !target.isEmpty() && !WebExporter::is_web_export(opt.target))
    {
        auto answer = QMessageBox::question(this, "Web Export",
            QDir::toNativeSeparators(opt.target) + "\nis not empty and contains no web export. Export into it anyway?");
        if (answer != QMessageBox::Yes) return false;
    }
    this->save_settings();

    if (!quiet) this->ui->text_log->clear();
    this->ui->progress->setValue(0);
    this->running = true;
    this->update_state();
    if (!quiet) QApplication::setOverrideCursor(Qt::WaitCursor);

    WebExporter exporter(this->db, opt);
    exporter.log = [this](QString m) { this->log(m); };
    exporter.progress = [this](int done, int total) {
        this->ui->progress->setMaximum(qMax(1, total));
        this->ui->progress->setValue(done);
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    };
    bool ok = exporter.run();

    if (!quiet) QApplication::restoreOverrideCursor();
    this->running = false;
    this->update_state();
    if (!ok && !quiet)
        QMessageBox::critical(this, "Web Export", "The export failed, see the log.");
    else if (ok && !quiet)
        this->log(exporter.warning_count() ? QString("Done with %1 warnings.").arg(exporter.warning_count()) : QString("Done."));
    return ok;
}

//renders the MIDI tracks before the browser asks for them (the server would block meanwhile)
bool WebExportDialog::prepare_midi()
{
    MidiRenderer midi(this->midi_settings(), this->db->project_dir);
    if (!midi.ready()) return true;
    WebPlan plan(this->db, midi);
    QList<WebFile> todo;
    for (const WebFile &f : plan.files)
        if (f.midi && !midi.is_cached(f.source, f.key_shift)) todo.append(f);
    if (todo.isEmpty()) return true;
    this->running = true;
    this->update_state();
    this->log(QString("Converting %1 MIDI tracks (only once, then cached) ...").arg(todo.count()));
    this->ui->progress->setMaximum(todo.count());
    for (int i = 0; i < todo.count(); i++)
    {
        this->ui->progress->setValue(i);
        this->log("  " + todo.at(i).rel);
        if (midi.render(todo.at(i).source, todo.at(i).key_shift).isEmpty())
            this->log("  ! failed: " + midi.last_error);
    }
    this->ui->progress->setValue(todo.count());
    this->running = false;
    return true;
}

void WebExportDialog::play(bool from_export)
{
    this->save_settings();
    this->stop_server();
    WebServer::Options opt;
    opt.engine_folder = this->engine_folder();
    opt.lang = this->lang();
    opt.midi = this->midi_settings();
    if (from_export)
        opt.web_folder = this->ui->edit_target->text().trimmed();
    else
    {
        opt.db = this->db;
        this->ui->text_log->clear();
        this->prepare_midi();
    }
    if (!this->server->start(opt))
    {
        QMessageBox::warning(this, "Web Export", this->server->error());
        this->update_state();
        return;
    }
    this->server_from_export = from_export;
    this->log((from_export ? "Playing the export: " : "Playing the project: ") + this->server->url());
    if (!from_export)
        this->log("The browser reads the saved files: save the project (Ctrl+S) to see your changes.");
    QDesktopServices::openUrl(QUrl(this->server->url()));
    this->update_state();
}

void WebExportDialog::stop_server()
{
    this->server->stop();
    this->watch_timer->stop();
    this->update_state();
}

QHash<QString, QPair<qint64, qint64>> WebExportDialog::fingerprint()
{
    QHash<QString, QPair<qint64, qint64>> state;
    if (this->db->project_dir.isEmpty()) return state;
    QDir root(this->db->project_dir);
    WebIgnore ignore(this->db->project_dir);
    for (const QString &rel : WebPlan::project_files(this->db->project_dir))
    {
        if (WebPlan::skipped(rel) || ignore.matches(rel) || rel.endsWith(".tmp", Qt::CaseInsensitive) || rel.endsWith("~")) continue;
        QFileInfo fi(root.filePath(rel));
        state.insert(rel, {fi.size(), fi.lastModified().toMSecsSinceEpoch()});
    }
    //not part of the game, but they change what the browser gets: the rules and the icon
    for (const QString &extra : {root.filePath(".pkmn2webignore"), WebPlan::web_icon(this->db->project_dir)})
    {
        QFileInfo fi(extra);
        if (!extra.isEmpty() && fi.isFile()) state.insert(root.relativeFilePath(extra), {fi.size(), fi.lastModified().toMSecsSinceEpoch()});
    }
    return state;
}

//watch mode: a change is handled once the files stay the same for one interval (saving writes many files)
void WebExportDialog::check_changes()
{
    if (this->running) return;
    auto now = this->fingerprint();
    if (now != this->last_state)
    {
        QStringList changed;
        for (auto it = now.constBegin(); it != now.constEnd(); ++it)
            if (this->last_state.value(it.key()) != it.value()) changed.append(it.key());
        for (auto it = this->last_state.constBegin(); it != this->last_state.constEnd(); ++it)
            if (!now.contains(it.key())) changed.append(it.key());
        this->last_state = now;
        this->change_pending = true;
        if (!changed.isEmpty())
            this->log(QTime::currentTime().toString("[hh:mm:ss] ") + "changed: " + changed.mid(0, 3).join(", ") +
                      (changed.count() > 3 ? QString(" (+%1)").arg(changed.count() - 3) : QString()));
        return;
    }
    if (!this->change_pending) return;
    this->change_pending = false;

    bool export_needed = this->server_from_export || this->ui->check_reexport->isChecked();
    if (export_needed && !this->ui->edit_target->text().trimmed().isEmpty())
    {
        if (!this->do_export(true))
        {
            this->log("Export failed, browser not reloaded.");
            return;
        }
    }
    else if (!this->server_from_export)
        this->prepare_midi();
    this->server->reload();
    this->log(QTime::currentTime().toString("[hh:mm:ss] ") + "browser reloaded");
    this->update_state();
}

void WebExportDialog::closeEvent(QCloseEvent *event)
{
    if (this->running)
    {
        event->ignore();
        return;
    }
    this->save_settings();
    this->server->stop();
    QDialog::closeEvent(event);
}
