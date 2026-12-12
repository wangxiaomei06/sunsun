#include "commchannel.h"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

CommChannel::CommChannel(QObject *parent)
    : QObject(parent)
{
}

CommChannel::~CommChannel()
{
    stop();
}

bool CommChannel::startServer(quint16 port, bool localOnly, QString *error)
{
    stop();

    // 只监听本机不触发 Windows 防火墙提示，便于上位机与测试脚本自测
    const QHostAddress address = localOnly ? QHostAddress(QHostAddress::LocalHost) : QHostAddress(QHostAddress::AnyIPv4);

    m_server = new QTcpServer(this);
    if (!m_server->listen(address, port)) {
        const QString text = QStringLiteral("监听端口 %1 失败：%2").arg(port).arg(m_server->errorString());
        delete m_server;
        m_server = nullptr;
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    }

    m_mode = ModeServer;
    connect(m_server, &QTcpServer::newConnection, this, [this]() {
        while (m_server && m_server->hasPendingConnections()) {
            attachSocket(m_server->nextPendingConnection());
        }
    });

    setRunning(true, QStringLiteral("监听 %1:%2").arg(address.toString()).arg(port));
    emit logMessage(QStringLiteral("通讯服务端已启动，等待客户端连接（%1:%2）").arg(address.toString()).arg(port), 0);
    return true;
}

bool CommChannel::startClient(const QString &host, quint16 port, QString *error)
{
    stop();

    m_mode   = ModeClient;
    m_socket = new QTcpSocket(this);
    attachSocket(m_socket);

    connect(m_socket, &QTcpSocket::connected, this, [this]() {
        setRunning(true, peerDescription());
        emit logMessage(QStringLiteral("已连接到服务端 %1").arg(peerDescription()), 0);
    });
    connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
        m_peer = nullptr;
        setRunning(false, QString());
        emit logMessage(QStringLiteral("与服务端的连接已断开"), 1);
    });

    m_socket->connectToHost(host, port);
    if (!m_socket->waitForConnected(2000)) {
        const QString text = QStringLiteral("连接 %1:%2 失败：%3").arg(host).arg(port).arg(m_socket->errorString());
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        stop();
        return false;
    }
    return true;
}

void CommChannel::stop()
{
    if (m_server != nullptr) {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
    if (m_socket != nullptr) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_peer = nullptr;
    m_buffers.clear();
    m_mode = ModeOff;
    setRunning(false, QString());
}

void CommChannel::attachSocket(QTcpSocket *socket)
{
    m_buffers.insert(socket, QByteArray());

    connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        QByteArray &buffer = m_buffers[socket];
        buffer.append(socket->readAll());

        int index = buffer.indexOf('\n');
        while (index >= 0) {
            const QByteArray line = buffer.left(index).trimmed();
            buffer.remove(0, index + 1);
            if (!line.isEmpty()) {
                handleLine(socket, line);
            }
            index = buffer.indexOf('\n');
        }
    });

    connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
        const QString peer = QStringLiteral("%1:%2")
                                 .arg(socket->peerAddress().toString())
                                 .arg(socket->peerPort());
        m_buffers.remove(socket);
        if (m_peer == socket) {
            m_peer = nullptr;
        }
        socket->deleteLater();
        emit logMessage(QStringLiteral("连接断开：%1").arg(peer), 1);
        if (m_mode == ModeServer) {
            setRunning(true, QStringLiteral("监听中，无客户端"));
        }
    });

    const QString peer = QStringLiteral("%1:%2")
                             .arg(socket->peerAddress().toString())
                             .arg(socket->peerPort());
    emit logMessage(QStringLiteral("客户端接入：%1").arg(peer), 0);
    if (m_mode == ModeServer) {
        setRunning(true, peer);
    }
}

void CommChannel::handleLine(QTcpSocket *socket, const QByteArray &line)
{
    const QString peer = QStringLiteral("%1:%2")
                             .arg(socket->peerAddress().toString())
                             .arg(socket->peerPort());

    emit logMessage(QStringLiteral("收到报文：%1（来自 %2）").arg(QString::fromUtf8(line), peer), 0);

    m_peer = socket;   // 结果回给本次触发方
    if (m_triggerCommand.isEmpty() || line == m_triggerCommand) {
        emit triggerRequested(line, peer);
    } else {
        emit logMessage(QStringLiteral("报文与触发指令(%1)不匹配，已忽略")
                            .arg(QString::fromUtf8(m_triggerCommand)),
                        1);
    }
}

void CommChannel::sendReply(const QString &text)
{
    QByteArray payload = text.toUtf8();
    if (!payload.endsWith('\n')) {
        payload.append('\n');
    }

    QTcpSocket *target = m_peer ? m_peer.data() : m_socket;
    if (target == nullptr || target->state() != QAbstractSocket::ConnectedState) {
        emit logMessage(QStringLiteral("未建立连接，结果未回传"), 1);
        return;
    }
    target->write(payload);
    target->flush();
    emit logMessage(QStringLiteral("回传结果：%1").arg(text), 0);
}

bool CommChannel::hasPeer() const
{
    QTcpSocket *socket = m_peer ? m_peer.data() : m_socket;
    return socket != nullptr && socket->state() == QAbstractSocket::ConnectedState;
}

QString CommChannel::peerDescription() const
{
    QTcpSocket *socket = m_peer ? m_peer.data() : m_socket;
    if (socket == nullptr) {
        return QString();
    }
    return QStringLiteral("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());
}

void CommChannel::setRunning(bool running, const QString &peer)
{
    m_running = running;
    emit connectionChanged(running, peer);
}
