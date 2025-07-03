#include "musicnetwork.h"

MusicNetwork::MusicNetwork(QObject* parent)
    : QObject(parent)
{
}

MusicNetwork::~MusicNetwork()
{
    if (server) {
        server->close();
        delete server;
    }
    if (clientSocket) {
        clientSocket->close();
        delete clientSocket;
    }
}

void MusicNetwork::connectToServer(const QString& host, quint16 port)
{
    if (clientSocket)
        return;
    clientSocket = new QTcpSocket(this);
    clientSocket->connectToHost(host, port);
    connect(clientSocket, &QTcpSocket::readyRead, this, [=]() {
        handleIncomingMessage(clientSocket);
    });
}

void MusicNetwork::broadcastToClients(const QJsonObject& msg)
{
    QByteArray data = QJsonDocument(msg).toJson(QJsonDocument::Compact) + "\n";
    for (QTcpSocket* sock : clientSockets) {
        sock->write(data);
    }
}

void MusicNetwork::sendToServer(const QJsonObject& msg)
{
    if (clientSocket && clientSocket->state() == QAbstractSocket::ConnectedState) {
        clientSocket->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + "\n");
    }
}

bool MusicNetwork::isServer() const
{
    return server != nullptr;
}

QStringList MusicNetwork::getConnectedClients() const
{
    QStringList clients;
    for (QTcpSocket* socket : clientSockets) {
        clients << socket->peerAddress().toString() + ":" +
                       QString::number(socket->peerPort());
    }
    return clients;
}

bool MusicNetwork::isConnected() const
{
    if (server) {
        return server->isListening();
    } else if (clientSocket) {
        return clientSocket->state() == QAbstractSocket::ConnectedState;
    }
    return false;
}

// بهبود تابع handleIncomingMessage
void MusicNetwork::handleIncomingMessage(QTcpSocket* socket)
{
    // این متغیرها باید استاتیک باشند که بین فراخوانی‌های مختلف حفظ شوند
    static QMap<QTcpSocket*, int> fileSizeMap;
    static QMap<QTcpSocket*, QString> fileSongTitleMap;
    static QMap<QTcpSocket*, QString> fileNameMap;
    static QMap<QTcpSocket*, QByteArray> fileBufferMap;

    while (true) {
        // اگر منتظر دریافت فایل هستیم
        if (fileSizeMap.contains(socket)) {
            int fileSize = fileSizeMap[socket];
            QByteArray& buffer = fileBufferMap[socket];
            int bytesToRead = qMin(fileSize - buffer.size(), socket->bytesAvailable());
            if (bytesToRead > 0) {
                buffer.append(socket->read(bytesToRead));
            }
            // اگر هنوز کامل نرسیده، منتظر شو
            if (buffer.size() < fileSize) {
                return;
            }
            // فایل کامل شد
            emit fileReceivedFromNetwork(fileSongTitleMap[socket], fileNameMap[socket], buffer);
            fileSizeMap.remove(socket);
            fileSongTitleMap.remove(socket);
            fileNameMap.remove(socket);
            fileBufferMap.remove(socket);
            continue; // ممکنه پیام جدید هم بعدش اومده باشه
        }

        if (!socket->canReadLine())
            break;

        QByteArray line = socket->readLine();
        QJsonDocument doc = QJsonDocument::fromJson(line);

        if (!doc.isObject()) {
            emit networkError("Invalid message format received");
            continue;
        }

        QJsonObject obj = doc.object();
        QString action = obj["action"].toString();

        if (action == "request_file") {

            QString songTitle = obj["song_title"].toString();
            qDebug() << "Received request_file for:" << songTitle;

            emit fileRequestedFromNetwork(songTitle, socket);
            continue;
        }
        else if (action == "send_file") {
            QString songTitle = obj["song_title"].toString();
            QString fileName = obj["file_name"].toString();
            int fileSize = obj["file_size"].toInt();

            // اگر کل داده فایل همین الان در دسترس است
            if (socket->bytesAvailable() >= fileSize) {
                QByteArray fileData = socket->read(fileSize);
                emit fileReceivedFromNetwork(songTitle, fileName, fileData);
            } else {
                // منتظر بقیه داده‌ها بمان
                fileSizeMap[socket] = fileSize;
                fileSongTitleMap[socket] = songTitle;
                fileNameMap[socket] = fileName;
                fileBufferMap[socket] = QByteArray();
            }
            continue;
        }

        QString songTitle = obj["song_title"].toString();
        qint64 position = obj["position"].toVariant().toLongLong();

        if ((action.isEmpty() || songTitle.isEmpty()) && action != "playlist_sync") {
            // emit networkError("Invalid message data");
            continue;
        }

        if (!action.isEmpty() && action != "send_file" && action != "request_file") {
            if (server && socket != nullptr) {
                broadcastToClients(obj);  // سرور پیام را به دیگر کلاینت‌ها پخش می‌کند
            }
        }
        else if (action == "file_not_found") {
            QString title = obj["song_title"].toString();
            qWarning() << "Requested song not found on sender side:" << title;
            emit networkError("File not found on remote: " + title);
            continue;
        }


        emit playPauseFromNetwork(songTitle, action, position);
    }
}
// بهبود تابع startServer
void MusicNetwork::startServer(quint16 port)
{
    // اگر سرور قبلاً فعال است و در حال گوش دادن است، فقط پیغام بده و خروج
    if (server && server->isListening()) {
        qDebug() << "Server already running on port" << port;
        return;  // اجازه نمیدیم دوباره ساخته شود یا بسته شود
    }

    // اگر سرور هست ولی گوش نمیده (ممکنه قبلاً بسته شده)
    if (server) {
        qDebug() << "Restarting server...";
        server->close();
        server->deleteLater();
        server = nullptr;

        qDeleteAll(clientSockets);
        clientSockets.clear();
    }

    // اگر کلاینت متصل است، قطع اتصال و پاک کنیم
    if (clientSocket) {
        qDebug() << "Client connection detected, disconnecting...";
        clientSocket->disconnectFromHost();
        clientSocket->deleteLater();
        clientSocket = nullptr;
    }

    // ایجاد سرور جدید
    server = new QTcpServer(this);

    if (!server->listen(QHostAddress::Any, port)) {
        QString errorMsg = QString("Could not start server on port %1: %2")
        .arg(port)
            .arg(server->errorString());
        qDebug() << "Server Error:" << errorMsg;
        emit networkError(errorMsg);

        server->deleteLater();
        server = nullptr;
        return;
    }

    connect(server, &QTcpServer::newConnection, this, [this]() {
        while (server->hasPendingConnections()) {
            QTcpSocket* socket = server->nextPendingConnection();
            if (!socket) continue;

            const QString clientAddress = QString("%1:%2")
                                              .arg(socket->peerAddress().toString())
                                              .arg(socket->peerPort());

            qDebug() << "New client connected:" << clientAddress;

            clientSockets.append(socket);

            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                handleIncomingMessage(socket);
            });

            connect(socket, &QTcpSocket::disconnected, this, [this, socket, clientAddress]() {
                qDebug() << "Client disconnected:" << clientAddress;
                clientSockets.removeOne(socket);
                emit clientDisconnected(clientAddress);
                socket->deleteLater();
            });

            connect(socket, &QTcpSocket::errorOccurred, this, &MusicNetwork::handleSocketError);

            emit clientConnected(clientAddress);
        }
    });

    qDebug() << "Server successfully started on port" << port;
    emit serverStarted(port);
}


void MusicNetwork::handleSocketError(QAbstractSocket::SocketError socketError)
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket) {
        QString clientAddress = QString("%1:%2")
        .arg(socket->peerAddress().toString())
            .arg(socket->peerPort());

        QString errorMsg = QString("Client %1 error: %2")
                               .arg(clientAddress)
                               .arg(socket->errorString());
        qDebug() << errorMsg;
        emit networkError(errorMsg);
    }
}

QTcpSocket* MusicNetwork::getClientSocket() const {
    return clientSocket;
}
