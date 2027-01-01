#include "webserver.h"

#include "RXIO2/rpgdb.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

WebServer::WebServer(QObject *parent) : QObject(parent)
{
}

WebServer::~WebServer()
{
    this->stop();
}

bool WebServer::running() const
{
    return !this->servers.isEmpty();
}

QString WebServer::url() const
{
    return this->running() ? QString("http://localhost:%1/").arg(this->port) : QString();
}

bool WebServer::start(Options options)
{
    this->stop();
    this->opt = options;
    this->engine.reset(new WebEngine(options.engine_folder));
    if (!options.web_folder.isEmpty())
    {
        if (!QFile::exists(options.web_folder + "/index.html"))
        {
            this->error_text = "No web export in " + QDir::toNativeSeparators(options.web_folder);
            return false;
        }
    }
    else if (!this->engine->valid())
    {
        this->error_text = "The engine is missing.";
        return false;
    }
    if (options.db)
        this->midi.reset(new MidiRenderer(options.midi, options.db->project_dir));

    //IPv4 and IPv6 localhost, so "localhost" works in every browser; never reachable from outside
    for (int p = 8765; p < 8765 + 20 && this->servers.isEmpty(); p++)
    {
        QTcpServer *v4 = new QTcpServer(this);
        if (!v4->listen(QHostAddress::LocalHost, p)) { delete v4; continue; }
        this->servers.append(v4);
        QTcpServer *v6 = new QTcpServer(this);
        if (v6->listen(QHostAddress::LocalHostIPv6, p)) this->servers.append(v6);
        else delete v6;
        this->port = p;
    }
    if (this->servers.isEmpty())
    {
        this->error_text = "No free port between 8765 and 8784.";
        return false;
    }
    for (QTcpServer *s : this->servers)
        connect(s, &QTcpServer::newConnection, this, &WebServer::on_connection);
    return true;
}

void WebServer::stop()
{
    for (QTcpServer *s : this->servers)
    {
        s->close();
        s->deleteLater();
    }
    this->servers.clear();
    for (auto &c : this->live_clients)
        if (c) c->abort();
    this->live_clients.clear();
    this->plan.reset();
}

void WebServer::reload()
{
    for (auto &c : this->live_clients)
        if (c && c->state() == QAbstractSocket::ConnectedState)
            c->write("data: reload\n\n");
}

void WebServer::on_connection()
{
    QTcpServer *server = qobject_cast<QTcpServer*>(sender());
    while (server && server->hasPendingConnections())
    {
        QTcpSocket *socket = server->nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, this, &WebServer::on_ready_read);
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
            this->buffers.remove(socket);
            socket->deleteLater();
        });
    }
}

void WebServer::on_ready_read()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;
    QByteArray &buf = this->buffers[socket];
    buf += socket->readAll();
    int end = buf.indexOf("\r\n\r\n");
    if (end < 0)
    {
        if (buf.size() > 65536) socket->abort();
        return;
    }
    QList<QByteArray> line = buf.left(buf.indexOf("\r\n")).split(' ');
    buf.clear();
    disconnect(socket, &QTcpSocket::readyRead, this, &WebServer::on_ready_read); //one request per connection
    if (line.size() < 2)
    {
        socket->abort();
        return;
    }
    QString path = QUrl::fromPercentEncoding(line.at(1).split('?').first());
    this->answer(socket, line.at(0), path);
}

QByteArray WebServer::mime(QString path)
{
    static const QHash<QString, QByteArray> types = {
        {"html", "text/html; charset=utf-8"}, {"js", "text/javascript"}, {"css", "text/css"}, {"json", "application/json"},
        {"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"}, {"bmp", "image/bmp"},
        {"ogg", "audio/ogg"}, {"mp3", "audio/mpeg"}, {"wav", "audio/wav"}, {"mid", "audio/midi"}, {"midi", "audio/midi"},
        {"ttf", "font/ttf"}, {"otf", "font/otf"}, {"svg", "image/svg+xml"}, {"zip", "application/zip"}, {"txt", "text/plain; charset=utf-8"},
        {"ico", "image/x-icon"}};
    return types.value(QFileInfo(path).suffix().toLower(), "application/octet-stream");
}

void WebServer::send(QTcpSocket *socket, bool head, int status, QByteArray type, const QByteArray &body)
{
    static const QHash<int, QByteArray> texts = {{200, "OK"}, {403, "Forbidden"}, {404, "Not Found"}, {405, "Method Not Allowed"}, {500, "Internal Server Error"}};
    QByteArray h = "HTTP/1.1 " + QByteArray::number(status) + " " + texts.value(status, "Error") + "\r\n";
    h += "Content-Type: " + type + "\r\n";
    h += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    h += "Cache-Control: no-cache\r\nConnection: close\r\n\r\n";
    socket->write(h);
    if (!head) socket->write(body);
    connect(socket, &QTcpSocket::bytesWritten, socket, [socket]() {
        if (!socket->bytesToWrite()) socket->disconnectFromHost();
    });
    if (!socket->bytesToWrite()) socket->disconnectFromHost();
}

QByteArray WebServer::file_content(QString path, int &status, QByteArray &type)
{
    status = 200;
    if (path.contains("/../") || path.endsWith("/..")) { status = 403; return QByteArray(); }
    QString rel = path.mid(1);
    if (rel.isEmpty()) rel = "index.html";
    type = mime(rel);

    //finished web export
    if (!this->opt.web_folder.isEmpty())
    {
        QFile f(QDir(this->opt.web_folder).filePath(rel));
        if (!f.open(QIODevice::ReadOnly) || QFileInfo(f).isDir()) { status = 404; return QByteArray(); }
        type = mime(rel);
        return f.readAll();
    }

    //project straight from its folder
    if (rel == "game/files.json")
    {
        //planned again on every page load, so changes show up after a reload
        this->plan.reset(new WebPlan(this->opt.db, *this->midi));
        type = "application/json";
        return QJsonDocument(QJsonArray::fromStringList(this->plan->list())).toJson(QJsonDocument::Compact);
    }
    if (rel.startsWith("game/"))
    {
        if (!this->plan) this->plan.reset(new WebPlan(this->opt.db, *this->midi));
        const WebFile *f = this->plan->find(rel.mid(5));
        if (!f) { status = 404; return QByteArray(); }
        QString source = f->source;
        if (f->midi)
        {
            if (!this->midi->is_cached(f->source, f->key_shift)) emit midi_rendering(f->rel);
            source = this->midi->render(f->source, f->key_shift);
            if (source.isEmpty()) { status = 404; return QByteArray(); }
        }
        QFile file(source);
        if (!file.open(QIODevice::ReadOnly)) { status = 404; return QByteArray(); }
        type = mime(f->rel);
        return file.readAll();
    }
    //the icon of the game as the icon of the browser tab, as the export writes it
    QString icon = this->opt.db ? WebPlan::web_icon(this->opt.db->project_dir) : QString();
    QString icon_ext = QFileInfo(icon).suffix().toLower();
    if (rel == "favicon.ico" || rel == "favicon.png" || rel == "favicon.svg")
    {
        QFile file(icon);
        if (icon_ext != QFileInfo(rel).suffix() || !file.open(QIODevice::ReadOnly)) { status = 404; return QByteArray(); }
        return file.readAll();
    }
    if (rel == "index.html")
        return this->engine->index_html(this->opt.lang, icon_ext);
    QByteArray data = this->engine->read(rel);
    if (data.isNull()) status = 404;
    return data;
}

void WebServer::answer(QTcpSocket *socket, QByteArray method, QString path)
{
    bool head = method == "HEAD";
    if (method != "GET" && !head)
    {
        this->send(socket, head, 405, "text/plain", "method not allowed");
        emit request(path, 405);
        return;
    }
    if (path == "/__livereload")
    {
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n: ok\n\n");
        this->live_clients.append(socket);
        return;
    }
    int status;
    QByteArray type;
    QByteArray body = this->file_content(path, status, type);
    if (status != 200) body = "not found", type = "text/plain";
    this->send(socket, head, status, type, body);
    emit request(path, status);
}
