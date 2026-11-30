#include "SingleInstanceController.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QThread>
#include <QtEndian>

namespace {
constexpr quint32 kMaximumMessageSize = 16U * 1024U * 1024U;
constexpr int kDataStreamVersion = QDataStream::Qt_5_12;
const QString kMessageMagic =
    QStringLiteral("NebulaMarkdownEditor.OpenFiles.v1");
constexpr auto kClientBufferProperty = "nebulaSingleInstanceBuffer";

QString instanceKey()
{
    QString source =
        qEnvironmentVariable("NEBULA_MARKDOWN_EDITOR_INSTANCE_KEY");
    if (source.isEmpty()) {
        source = QFileInfo(
            QCoreApplication::applicationFilePath())
            .canonicalFilePath();
    }
    if (source.isEmpty()) {
        source = QCoreApplication::applicationFilePath();
    }
    return QString::fromLatin1(
        QCryptographicHash::hash(
            source.toUtf8(), QCryptographicHash::Sha256)
            .toHex()
            .left(20));
}

QByteArray encodeFilesMessage(const QStringList& filePaths)
{
    QByteArray payload;
    QDataStream payloadStream(&payload, QIODevice::WriteOnly);
    payloadStream.setVersion(kDataStreamVersion);
    payloadStream << kMessageMagic << filePaths;

    QByteArray message;
    message.resize(sizeof(quint32));
    qToBigEndian<quint32>(
        static_cast<quint32>(payload.size()),
        reinterpret_cast<uchar*>(message.data()));
    message.append(payload);
    return message;
}
}

SingleInstanceController::SingleInstanceController(QObject* parent)
    : QObject(parent)
{
}

SingleInstanceController::~SingleInstanceController()
{
    releaseResources();
}

QString SingleInstanceController::defaultServerName()
{
    return QStringLiteral("NebulaMarkdownEditor-%1")
        .arg(instanceKey());
}

QString SingleInstanceController::defaultLockFilePath()
{
    QString directory =
        QStandardPaths::writableLocation(
            QStandardPaths::AppLocalDataLocation);
    if (directory.isEmpty()) {
        directory = QDir::tempPath();
    }
    QDir().mkpath(directory);
    return QDir(directory).filePath(
        QStringLiteral("single-instance-%1.lock")
            .arg(instanceKey()));
}

bool SingleInstanceController::forwardToRunningInstance(
    const QString& serverName,
    const QStringList& filePaths)
{
    if (serverName.isEmpty()) {
        return false;
    }
    const QByteArray message = encodeFilesMessage(filePaths);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 5000) {
        QLocalSocket socket;
        socket.connectToServer(serverName, QIODevice::WriteOnly);
        QElapsedTimer connectTimer;
        connectTimer.start();
        while (socket.state() == QLocalSocket::ConnectingState
               && connectTimer.elapsed() < 150) {
            QCoreApplication::processEvents(
                QEventLoop::ExcludeUserInputEvents, 5);
        }
        if (socket.state() == QLocalSocket::ConnectedState
            && socket.write(message) == message.size()
            && socket.waitForBytesWritten(500)) {
            socket.disconnectFromServer();
            return true;
        }
        QThread::msleep(75);
    }
    return false;
}

SingleInstanceController::StartResult
SingleInstanceController::start(const QStringList& filePaths)
{
    return start(
        defaultServerName(),
        defaultLockFilePath(),
        filePaths);
}

SingleInstanceController::StartResult
SingleInstanceController::start(
    const QString& serverName,
    const QString& lockFilePath,
    const QStringList& filePaths)
{
    if (m_started) {
        return m_server ? StartResult::Primary
                        : StartResult::Forwarded;
    }
    m_started = true;

    if (serverName.isEmpty() || lockFilePath.isEmpty()) {
        return StartResult::Failed;
    }

    m_lockFile = new QLockFile(lockFilePath);
    m_lockFile->setStaleLockTime(30000);
    if (!m_lockFile->tryLock(0)) {
        if (forwardToRunningInstance(serverName, filePaths)) {
            return StartResult::Forwarded;
        }
        releaseResources();
        return StartResult::Failed;
    }

    m_serverName = serverName;
    QLocalServer::removeServer(serverName);
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection,
            this, &SingleInstanceController::acceptConnections);
    if (!m_server->listen(serverName)) {
        releaseResources();
        return StartResult::Failed;
    }
    return StartResult::Primary;
}

void SingleInstanceController::acceptConnections()
{
    while (m_server && m_server->hasPendingConnections()) {
        QLocalSocket* socket = m_server->nextPendingConnection();
        if (!socket) {
            continue;
        }
        socket->setProperty(kClientBufferProperty, QByteArray());
        connect(socket, &QLocalSocket::readyRead, this,
                [this, socket] {
                    readClient(socket);
                });
        connect(socket, &QLocalSocket::disconnected,
                socket, &QLocalSocket::deleteLater);
        readClient(socket);
    }
}

void SingleInstanceController::readClient(QLocalSocket* socket)
{
    QByteArray buffer =
        socket->property(kClientBufferProperty).toByteArray();
    buffer.append(socket->readAll());

    while (buffer.size() >= static_cast<int>(sizeof(quint32))) {
        const quint32 payloadSize = qFromBigEndian<quint32>(
            reinterpret_cast<const uchar*>(buffer.constData()));
        if (payloadSize > kMaximumMessageSize) {
            socket->disconnectFromServer();
            return;
        }
        const int messageSize =
            static_cast<int>(sizeof(quint32) + payloadSize);
        if (buffer.size() < messageSize) {
            break;
        }

        QDataStream stream(buffer.mid(sizeof(quint32), payloadSize));
        stream.setVersion(kDataStreamVersion);
        QString magic;
        QStringList filePaths;
        stream >> magic >> filePaths;
        if (stream.status() != QDataStream::Ok
            || magic != kMessageMagic) {
            socket->disconnectFromServer();
            return;
        }
        buffer.remove(0, messageSize);
        emit filesReceived(filePaths);
    }
    socket->setProperty(kClientBufferProperty, buffer);
}

void SingleInstanceController::releaseResources()
{
    if (m_server) {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
    if (!m_serverName.isEmpty()) {
        QLocalServer::removeServer(m_serverName);
        m_serverName.clear();
    }
    if (m_lockFile) {
        m_lockFile->unlock();
        delete m_lockFile;
        m_lockFile = nullptr;
    }
}
