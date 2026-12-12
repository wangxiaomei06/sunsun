#ifndef COMMCHANNEL_H
#define COMMCHANNEL_H

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

class QHostAddress;
class QTcpServer;
class QTcpSocket;

/**
 * @brief 与上位机/PLC 的通讯通道（TCP）
 *
 * 支持两种角色，覆盖现场常见接法：
 *  - Server：本程序监听端口，MES/PLC 连上来下触发、收结果；
 *  - Client：本程序主动连 PLC/网关，PLC 下触发、收结果。
 *
 * 报文按行（\n）分帧。收到触发指令后发出 triggerRequested，
 * 界面执行完流程再调用 sendReply() 把结果回给触发方。
 */
class CommChannel : public QObject
{
    Q_OBJECT

public:
    enum Mode {
        ModeOff = 0,
        ModeServer,
        ModeClient
    };

    explicit CommChannel(QObject *parent = nullptr);
    ~CommChannel() override;

    Mode mode() const { return m_mode; }
    bool isRunning() const { return m_running; }
    /** 是否已存在可回包的连接 */
    bool hasPeer() const;

    bool startServer(quint16 port, bool localOnly = false, QString *error = nullptr);
    bool startClient(const QString &host, quint16 port, QString *error = nullptr);
    void stop();

    /** 触发指令（文本），与收到的整行内容比对；留空表示任意报文都触发 */
    void setTriggerCommand(const QByteArray &command) { m_triggerCommand = command; }
    QByteArray triggerCommand() const { return m_triggerCommand; }

    /** 把结果回给触发方；未连接时直接丢弃 */
    void sendReply(const QString &text);

    QString peerDescription() const;

signals:
    void triggerRequested(const QByteArray &command, const QString &peer);
    void connectionChanged(bool connected, const QString &peer);
    void logMessage(const QString &text, int level);

private:
    void attachSocket(QTcpSocket *socket);
    void handleLine(QTcpSocket *socket, const QByteArray &line);
    void setRunning(bool running, const QString &peer);

    QTcpServer *m_server = nullptr;
    QTcpSocket *m_socket = nullptr;      // Client 模式下的连接
    QPointer<QTcpSocket> m_peer;         // 最近一次发起触发的连接（用于回包）

    QByteArray m_triggerCommand = QByteArrayLiteral("TRIG");
    QHash<QTcpSocket *, QByteArray> m_buffers;   // 每条连接的收包缓冲
    Mode m_mode = ModeOff;
    bool m_running = false;
};

#endif // COMMCHANNEL_H
