#ifndef WEBSERVER_H
#define WEBSERVER_H

#include "webplan.h"

#include <QObject>
#include <QHash>
#include <QList>
#include <QPointer>
#include <memory>

class QTcpServer;
class QTcpSocket;
class RPGDB;

/*
 * Local web server to test the web version (startServer() in essential-port/engine/cli/tasks.ts).
 * Only reachable from this computer (localhost).
 *
 * Project mode: the engine comes from WebEngine, game/ straight from the project folder
 *   (game/files.json is planned again on every page load, MIDI is rendered on demand).
 * Folder mode:  serves a finished web export.
 *
 * Live reload: the engine connects to /__livereload; reload() reloads every open browser
 * window, the game continues at the same spot.
 */
class WebServer : public QObject
{
    Q_OBJECT
public:
    explicit WebServer(QObject *parent = nullptr);
    ~WebServer();

    struct Options {
        RPGDB *db = nullptr;       //project mode
        QString web_folder;        //folder mode (instead of db)
        QString engine_folder;     //"" = built-in engine
        QString lang;
        MidiSettings midi;
    };

    //first free port from 8765 on; false if none could be opened (error())
    bool start(Options options);
    void stop();
    bool running() const;
    QString url() const;
    QString error() const { return error_text; }

    void reload();

signals:
    //every answered request: path and HTTP status
    void request(QString path, int status);
    void midi_rendering(QString file);

private slots:
    void on_connection();
    void on_ready_read();

private:
    void answer(QTcpSocket *socket, QByteArray method, QString path);
    void send(QTcpSocket *socket, bool head, int status, QByteArray type, const QByteArray &body);
    QByteArray file_content(QString path, int &status, QByteArray &type);
    static QByteArray mime(QString path);

    QList<QTcpServer*> servers;
    QHash<QTcpSocket*, QByteArray> buffers;
    QList<QPointer<QTcpSocket>> live_clients;
    Options opt;
    std::unique_ptr<WebEngine> engine;
    std::unique_ptr<MidiRenderer> midi;
    std::unique_ptr<WebPlan> plan;
    int port = 0;
    QString error_text;
};

#endif // WEBSERVER_H
