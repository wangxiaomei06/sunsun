#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPoint>
#include <QStringList>

class QAction;
class QButtonGroup;
class QEvent;
class QLabel;
class QStackedWidget;
class QTimer;
class QToolButton;
class QThread;
class MainInterface;
class HistoryPage;
class DetectionController;
class CommChannel;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void navigateTo(int index);

    // 主界面本地图像导入（供启动参数 / 演示数据使用）
    void addLocalImages(const QStringList &paths);

    // 由通讯触发执行一次检测（TCP 收到触发指令时调用）
    void triggerDetectionFromComm(const QString &peer);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
#endif

private:
    void initDetection();
    void initComm();
    void restartComm();   // 配置变更后重建通讯通道
    QWidget *buildTopBar();
    void buildStatusBar();
    void setCameraStatusLabel(const QString &text, bool connected);
    void setCommStatusLabel(const QString &text, bool connected);

    void openSystemConfig();
    void openAbout();
    void openLogin();
    void openChangePwd();
    void openUserConfig();
    void openProduction();

    // 按当前登录用户的权限刷新顶栏徽标与各入口可用状态
    void applyPermissions();

    // 按系统配置应用界面设置（标题/最大化）与启动清理（历史/结果图/日志）
    void applyUiSettings();
    void runStartupCleanup();

    QWidget *m_topBar = nullptr;
    QLabel *m_titleLabel = nullptr;
    bool m_dragging = false;
    QPoint m_dragPos;

    QStackedWidget *m_stack = nullptr;
    MainInterface *m_main = nullptr;
    HistoryPage *m_history = nullptr;
    QLabel *m_runtimeLabel = nullptr;
    QLabel *m_vmStatusLabel = nullptr;
    QLabel *m_roleLabel = nullptr;
    QButtonGroup *m_navGroup = nullptr;   // 主界面 / 历史查询 导航组，切换时同步高亮
    QToolButton *m_userBtn = nullptr;
    QAction *m_userInfoAction = nullptr;
    QAction *m_userAction = nullptr;
    QAction *m_pwdAction = nullptr;
    QLabel *m_cameraStatusLabel = nullptr;
    QLabel *m_commStatusLabel = nullptr;
    QTimer *m_uptime = nullptr;
    int m_seconds = 0;

    DetectionController *m_detection = nullptr;
    // 检测线程：VM SDK 的载入/推理/落盘全部在这里跑，主线程只管界面
    QThread *m_detectThread = nullptr;
    CommChannel *m_comm = nullptr;
};

#endif // MAINWINDOW_H
