#ifndef DETECTIONCONTROLLER_H
#define DETECTIONCONTROLLER_H

#include <QObject>
#include <QMutex>
#include <QString>
#include <QStringList>

#include <atomic>

#include "vmtypes.h"

class VmSolutionEngine;

/**
 * @brief 检测业务控制器
 *
 * 把「图像导入 → 拼接 → VM 方案执行 → DL 结果 → 结果落盘」串成一条链：
 *  1. 载入 VM 方案（001.sol）并配置 DL 模型/阈值；
 *  2. 对导入的本地帧做拼接（可关闭），得到整片大图；
 *  3. 逐帧/逐片调用 VM 流程，采集 DL目标检测 的缺陷框；
 *  4. 按缺陷优先级合并同一位置的重复框，判定 OK/NG；
 *  5. 结果按 PDF 要求写入 res/OK、res/NG/<缺陷类别>/ 目录。
 */
class DetectionController : public QObject
{
    Q_OBJECT

public:
    explicit DetectionController(QObject *parent = nullptr);
    ~DetectionController() override;

    bool initialize(QString *error = nullptr);
    bool loadSolution(const QString &path, QString *error = nullptr);
    bool isReady() const;

    // 配置
    void setResRoot(const QString &dir) { m_resRoot = dir; }
    QString resRoot() const { return m_resRoot; }
    void setMinScore(double score);
    // 运行期切换 DL目标检测模型文件（系统配置里选定的模型）
    // 空路径：保留方案内置模型；相对路径以 exe 目录为基准解析
    bool applyModelPath(const QString &path, QString *error = nullptr);
    // 当前方案实际生效的 DL 模型路径（诊断/显示用，未加载方案时返回空）
    QString modelPath() const;
    void setStitchEnabled(bool enabled) { m_stitchEnabled = enabled; }
    void setUniformHeight(int h) { m_uniformHeight = h; }
    void setDropBlank(bool drop) { m_dropBlank = drop; }
    // 每多少帧拼接一次（默认 4：4 帧合成一片再送检）
    void setFramesPerStitch(int n) { m_framesPerStitch = qMax(1, n); }
    int framesPerStitch() const { return m_framesPerStitch; }

    // 视觉参数（系统配置「方案」页）：写入方案内 矩形检测/图像滤波/图像二值化
    bool applyVisionParams(const VisionParams &params, QStringList *applied = nullptr,
                          QStringList *missing = nullptr);
    // 从方案读回当前生效的视觉参数（打开配置页时回填界面）
    bool readVisionParams(VisionParams *out, QStringList *missing = nullptr);

    // 执行一次完整检测：输入本地图像路径列表
    //
    // 每拼接一次 = 一个「序列」：4 帧拼一片，这一片就是一条独立结果
    // （独立 verdict / 独立拼接图 / 独立缺陷集），多片不再拼成一张大图。
    struct PieceResult {
        int     index = 0;        // 序列号（从 1 开始）
        QImage  image;            // 该序列的横向拼接图（送检用的同一张，原分辨率）
        QImage  displayImage;     // 上屏用降采样图（缺陷小图/落盘仍用 image）
        QString stitchedPath;     // 该序列拼接图落盘路径
        QVector<DetectionBox> defects;
        QString verdict;          // OK / NG
        bool    unreliable = false;   // 模块异常，结果不可信
        QString issue;            // 检测异常时的原因（供界面/历史说明，正常为空）
        double  elapsedMs = 0.0;
        int     frames = 0;       // 本序列用了多少帧
    };

    struct RunResult {
        bool    ok = false;
        QString verdict;          // OK / NG（任一片 NG 则整体 NG）
        QString stitchedPath;     // 第一片的拼接图（兼容旧调用）
        QImage  stitchedImage;    // 第一片的图像（兼容旧调用）
        QVector<DetectionBox> defects;   // 所有片的缺陷合集
        QVector<PieceResult> pieces;     // 逐序列结果
        double  elapsedMs = 0.0;
        QString error;
        int     batches = 0;      // 本次按每 N 帧分批拼接的批数（= 序列数）
        int     framesUsed = 0;   // 实际参与拼接的帧数
        int     failedBatches = 0; // 模块异常、结果不可信的片数
        bool    cancelled = false; // 用户中途停止：pieces 为已完成的部分
    };
    RunResult runOnce(const QStringList &imagePaths, const QString &trigger = QStringLiteral("TRIG"));

    // ---- 多线程执行（界面不卡顿）-------------------------------------------
    // 控制器被 moveToThread 到检测线程后：
    //   · runAsync() 从主线程调用，只投递任务，立即返回 requestId；
    //   · 整条「读图 → 拼接 → 送检 → 落盘」都在检测线程里跑；
    //   · 完成时 runFinished(requestId, result) 以排队连接回到主线程。
    // 其余同步接口（initialize/loadSolution/applyVisionParams…）在非本线程调用时
    // 自动转成 BlockingQueued 到检测线程执行，保证 VM SDK 始终只被一个线程使用。
    int runAsync(const QStringList &imagePaths,
                 const QString &trigger = QStringLiteral("TRIG"));
    // 取消：只丢弃还没开始的片，已完成的片照样返回（用于「停止检测」按钮）
    void cancelAsync();
    bool isBusy() const { return m_busy.load(std::memory_order_acquire); }
    // 关窗/退出前调用：在检测线程里把 VM SDK 收掉（不跨线程碰 SDK 对象）
    void releaseEngine();

signals:
    void logMessage(const QString &text, int level);  // 0=信息 1=警告 2=错误
    void runFinished(int requestId, DetectionController::RunResult result);
    void busyChanged(bool busy);

private:
    // 是否已经在控制器所属线程（VM SDK 的调用线程）里
    bool inWorker() const;
    // 检测线程退出前把 SDK 收掉：不能从主线程碰 SDK 对象
    void shutdownInWorker();
    // 就绪状态/模型路径的跨线程缓存（主线程要频繁查询，不能每次都阻塞转发）
    void cacheReady(bool ready);
    void cacheModelPath(const QString &path);

    bool initializeImpl(QString *error);
    bool loadSolutionImpl(const QString &path, QString *error);

    bool stitchFrames(const QStringList &paths, QImage *out, QStringList *usedPaths, QString *error,
                      QVector<QImage> *framesOut = nullptr);
    QString mapLabelToDefect(const QString &labelName) const;
    int defectPriority(const QString &defect) const;
    // 存图目录：配置值可能是绝对路径，也可能是相对 res 根目录的子目录
    QString saveDirAbs(const QString &sub) const;

    VmSolutionEngine *m_engine = nullptr;
    QString m_resRoot;
    double  m_minScore = 0.3;
    bool    m_stitchEnabled = true;
    int     m_uniformHeight = 5490;
    bool    m_dropBlank = false;
    // 分批拼接：每 N 帧拼成一片送检，默认 4 帧
    int     m_framesPerStitch = 4;
    // 拼接完成后把竖拍长条旋转 90° 成横向大图（.sol ROI 与模型训练口径都要求横向）
    bool    m_rotate90 = true;
    // 旋转方向：true=左旋（逆时针，默认），false=右旋（顺时针）
    bool    m_rotateLeft = true;
    bool    m_initialized = false;

    // --- 多线程 ---
    std::atomic_bool m_busy{false};
    std::atomic_bool m_cancelRequested{false};
    std::atomic_int  m_requestSeq{0};
    mutable QMutex m_metaMutex;      // 保护下面两个缓存
    bool    m_readyCache = false;
    QString m_modelPathCache;
    bool    m_workerShutdownDone = false;
    bool    m_comInitialized = false;   // 检测线程是否已初始化 COM（STA）
};

// runFinished 要跨线程排队投递，必须注册成元类型
Q_DECLARE_METATYPE(DetectionController::RunResult)

#endif // DETECTIONCONTROLLER_H
