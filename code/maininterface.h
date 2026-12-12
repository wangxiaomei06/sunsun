#ifndef MAININTERFACE_H
#define MAININTERFACE_H

#include <QImage>
#include <QPointF>
#include <QPixmap>
#include <QRectF>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include "detectioncontroller.h"   // onCameraRunFinished 用到 RunResult 完整类型

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;
class QTabBar;
class QTimer;
class QToolButton;
class CanvasWidget;
class DefectThumb;
class LocalImageBrowser;
class StartButton;
class StatCell;

// 主界面：左图像区 + 中统计/缺陷区 + 底部日志
class MainInterface : public QWidget
{
    Q_OBJECT

public:
    explicit MainInterface(QWidget *parent = nullptr);

    void setRunning(bool running);
    bool isRunning() const { return m_running; }

    // 供外部（启动参数/演示）批量导入本地图像
    void addLocalImages(const QStringList &paths);

    // 由 MainWindow 注入检测控制器（VM 方案 + 拼接 + DL 检测）
    void setDetectionController(DetectionController *controller);
    DetectionController *detectionController() const { return m_detection; }

    // 执行一次检测（手动/通讯触发共用）
    void performDetection();
    // 停止检测：不再送新片，当前片跑完返回（检测在后台线程，不能强杀 SDK）
    void requestStopDetection();

    // 历史查询/生产走势数据刷新入口
    void refreshHistory();

    // 自测（--probe）：逐序列切换，回读右侧缺陷表与缺陷小图，返回多行文本
    QString sequenceSelfTest();

    // 启动清理等系统级提示：走主界面日志（保留在日志表里可见）
    void appendStartupNotice(const QString &message);

    // 权限联动：Operator 仅可查看（禁止模式切换 / 图像导入 / 发起检测）
    void setUiReadOnly(bool readOnly);
    bool isUiReadOnly() const { return m_readOnly; }

    // ---- 在线/离线模式联动（对应设计稿时序图）----
    bool isOffline() const;
    void setCameraStatus(const QString &text, bool connected);
    void setCommStatus(const QString &text, bool connected);
    void setSolutionStatus(const QString &text, bool ok);
    // 在线模式下由外部注入图像源（相机采集帧的落地路径 / 预置图像）
    void setOnlineImages(const QStringList &paths);

signals:
    void productionRequested();
    // 模式切换：true=离线，false=在线（MainWindow 据此调整状态栏/通讯）
    void runModeChanged(bool offline);
    // 一次检测（可能包含两台相机多轮序列）全部结束：自测/外部等待用
    void detectionFinished();

private:
    // 一个「序列」= 一次拼接的产物（4 帧拼一片），各自独立判定、独立拼接图
    struct SeqView {
        QImage  image;        // 该序列的横向拼接图（原分辨率，缺陷小图/落盘用）
        QImage  display;      // 上屏用降采样图（无降采样时与 image 相同）
        QString stitchedPath; // 拼接图落盘路径
        QVector<QRectF> boxes;// 缺陷框（拼接图像素坐标）
        QStringList names;    // 与 boxes 对应的缺陷名
        QString verdict;      // OK / NG
        bool    unreliable = false;  // 检测异常（模块执行失败），缺陷集不可信
        QString issue;               // 异常原因，展示在缺陷列表里
        double  elapsedMs = 0.0;
    };

    // 单台相机的检测展示数据（相机1/相机2 各自独立，切换页签时切换展示）
    struct CameraView {
        QVector<SeqView> seqs;   // 本轮的所有序列
        int     cur = 0;         // 当前展示的序列下标
        QImage  image;        // 当前序列的拼接图（= seqs[cur].image，原分辨率）
        QImage  display;      // 当前序列上屏用降采样图
        QString stitchedPath; // 当前序列拼接图落盘路径
        QVector<QRectF> boxes;// 当前序列的缺陷框
        QStringList names;    // 与 boxes 对应的缺陷名
        QStringList scores;   // 与 boxes 对应的置信度
        QString verdict;      // 当前序列 OK / NG
        bool    unreliable = false;  // 当前序列检测异常
        QString issue;               // 异常原因
        double elapsedMs = 0.0;
    };

    QWidget *buildLeftPanel();
    QWidget *buildRightPanel();
    QWidget *buildLogPanel();
    void updateModeUi();
    void appendLog(const QString &message, const QString &level = QStringLiteral("信息"));
    void writeLogFile(const QString &message, const QString &level);
    void applyLogFilter();   // 日志按级别过滤（-1 全部 / 0 信息 / 1 警告 / 2 错误）
    void showCurrentImage(const QPixmap &pixmap, const QString &path);

    // 拼接大图鼠标交互：点击缺陷框定位到缺陷表行 / 缺陷小图
    void onCanvasClicked(const QPointF &pos, int defectIndex);
    void onRunModeChanged(int index);
    // ---- 异步检测流水线（检测线程 → 主线程回填）----
    struct PendingCamera {
        int cam = 0;
        QStringList paths;
    };
    void startNextCameraDetection();                       // 投递下一台相机给检测线程
    void onCameraRunFinished(int requestId, const DetectionController::RunResult &result);
    void finishDetection();                                // 收尾：状态回填 + 展示
    // 切换展示某一台相机的检测结果（拼接图 + 缺陷框 + 缺陷列表 + 缺陷小图）
    void showCameraView(int camera);
    void clearCameraView(int camera);
    // 序列切换：把 seqs[idx] 载入当前展示（图像/框/列表/小图）
    void applySequence(int camera, int index);
    void stepSequence(int direction);
    // 序列下拉：列出本次检测的全部序列（带 OK/NG 与缺陷数），选中即切图并刷新右侧
    void rebuildSeqCombo(int camera);
    QString seqItemText(int camera, int index) const;
    // 默认展示哪个序列：优先第一片有缺陷的（NG），全 OK 时显示最新一片
    int defaultSequenceToShow(int camera) const;
    // 缺陷小图：按当前窗口起始下标重绘 3 格；左右滑动切换选中缺陷并跟随翻窗
    void refreshDefectThumbs(int camera);
    void stepDefectThumb(int direction);
    // 缺陷表空态：清空后补满空行，保证「未检测 / 无结果」时灰黑条格也铺满面板
    void fillDefectTablePlaceholder();

    // 左：图像区
    QComboBox *m_modeCombo = nullptr;
    QTabBar *m_cameraTabs = nullptr;
    CameraView m_camViews[2];     // 相机1/相机2 的检测结果（最多两台）
    QStringList m_onlineImages;   // 在线模式图像源（相机采集帧落地路径）
    // 图像源标记与重连按钮：仅保留 UI 布局占位（图像源模块已移除，逻辑待接入）
    QLabel *m_vmBadge = nullptr;
    QToolButton *m_vmReloadButton = nullptr;
    LocalImageBrowser *m_browser = nullptr;
    CanvasWidget *m_canvas = nullptr;
    // 序列导航（一次拼接 = 一个序列，多于 1 个时显示 ‹ 序列下拉 ›）
    QToolButton *m_seqPrev = nullptr;
    QToolButton *m_seqNext = nullptr;
    QComboBox *m_seqCombo = nullptr;   // 序列选择：下拉列出全部序列，选中即切图
    bool m_seqSyncing = false;         // 程序回填下拉条目时屏蔽联动信号

    // 右上：统计
    StatCell *m_statusCell = nullptr;
    StatCell *m_totalCell = nullptr;
    StatCell *m_okCell = nullptr;
    StatCell *m_yieldCell = nullptr;
    StatCell *m_ngCell = nullptr;
    StatCell *m_runtimeCell = nullptr;
    StartButton *m_startButton = nullptr;

    // 右中：缺陷列表 + 小图
    QLabel *m_defectCountLabel = nullptr;
    QLabel *m_defectSeqLabel = nullptr;   // 右侧标题行：当前序列 / 判定 / 缺陷类别数
    QTableWidget *m_defectTable = nullptr;
    QVector<DefectThumb *> m_thumbs;
    // 缺陷小图窗口起点（缺陷数 > 3 时左右滑动翻页），按相机分别记录
    int m_thumbOffset[2] = {0, 0};

    // 底部：日志
    QPushButton *m_logToggle = nullptr;
    QTableWidget *m_logTable = nullptr;

    bool m_running = false;
    bool m_readOnly = false;   // Operator 权限：仅可查看
    int m_logFilter = -1;      // 日志级别过滤：-1 全部 / 0 信息 / 1 警告 / 2 错误
    QTimer *m_clock = nullptr;
    int m_seconds = 0;

    DetectionController *m_detection = nullptr;

    // 统计计数
    int m_totalCount = 0;
    int m_okCount = 0;
    int m_ngCount = 0;
    QString m_lastVerdict;   // 最近一次检测结果（OK/NG），用于「展示最终检测状态」

    // 异步检测：待跑相机队列 + 当前请求号（忽略过期回调）
    QVector<PendingCamera> m_pendingCams;
    int m_pendingIndex = 0;
    int m_pendingRequestId = -1;
    int m_ranCount = 0;
    bool m_stopRequested = false;
};

#endif // MAININTERFACE_H
