#ifndef VMSOLUTIONENGINE_H
#define VMSOLUTIONENGINE_H

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

#include "vmtypes.h"

// 只在头文件里前置声明，SDK 头文件不向界面层扩散
namespace VisionMasterSDK {
namespace VmSolution {
class IVmSolution;
}
namespace VmProcedure {
class IVmProcedure;
}
} // namespace VisionMasterSDK

/**
 * @brief VisionMaster 方案封装
 *
 * 设计约定：
 *  1. 所有 SDK 调用都收敛在本类内部，界面层不直接接触 SDK；
 *  2. 方案单例只能在事件循环启动后创建，因此由 MainWindow 首次显示时调用 initialize()；
 *  3. 模块按"模块类型名"动态查找（如 IMVSRectFindModu），
 *     方案里把模块改成任意中文名都不影响本程序；
 *  4. 运行在界面线程同步完成（Run 的 bIsRespondToUI 传 true，执行期间界面不假死）。
 */
class VmSolutionEngine : public QObject
{
    Q_OBJECT

public:
    explicit VmSolutionEngine(QObject *parent = nullptr);
    ~VmSolutionEngine() override;

    bool initialize(QString *error = nullptr);   // 创建方案单例
    void shutdown();                             // 释放 SDK 资源（退出前调用一次）

    bool loadSolution(const QString &path, const QString &password, QString *error = nullptr);
    void closeSolution();

    bool isLoaded() const { return m_procedure != nullptr; }
    QString solutionPath() const { return m_solutionPath; }
    QString procedureName() const { return m_procedureName; }

    /** 模块清单，形如 "图像源1 [ImageSourceModule]" */
    QStringList moduleSummary() const;

    /** 执行一帧；返回 false 表示执行异常（错误信息写入 error 与 out.error） */
    bool runOnce(const QString &trigger, FrameResult &out, QString *error = nullptr);

    /** 图像源切到 SDK 模式并指定离线图片，便于无相机时调试 */
    bool useLocalImage(const QString &imagePath, QString *error = nullptr);

    /** 是否已缓存离线图像（SDK 模式下每帧执行前会自动重送） */
    bool hasLocalImage() const { return m_hasLocalImage; }
    QString localImagePath() const { return m_localImagePath; }
    void clearLocalImage();

    /** 划片拆分参数（模块参数二次开发示例） */
    bool divideGrid(int *numX, int *numY) const;
    bool setDivideGrid(int numX, int numY, QString *error = nullptr);

    /** DL目标检测模型路径（读取/设置） */
    QString detectModelPath() const;
    bool setDetectModelPath(const QString &path, QString *error = nullptr);
    double detectMinScore() const;
    bool setDetectMinScore(double score, QString *error = nullptr);

    /**
     * 系统配置「方案」页的视觉参数（边缘阈值/滤波尺寸/阈值方式/极性/低阈值）。
     * 分别落在方案内的 IMVSRectFindModu / IMVSImageFilterModu / IMVSBinaryModu 上。
     * read 用于「打开配置页时把方案里的真实值回填到界面」，
     * apply 用于「点确定后把界面值写回方案」；模块缺失时只跳过该模块并回报。
     */
    bool readVisionParams(VisionParams *out, QStringList *missing = nullptr) const;
    bool applyVisionParams(const VisionParams &params, QStringList *applied = nullptr,
                           QStringList *missing = nullptr);

    /**
     * 直接给流程内的 DL目标检测 模块送图并指定整图 ROI（仅当次执行有效）。
     * 用于方案里「矩形检测 → DL」这条链在上游拿不到 ROI 时的降级：
     * 检测仍然由流程内的 DL 模块 + 方案内模型完成，不改为在应用层推理。
     */
    bool setDetectInputFrame(const QImage &frame, QString *error = nullptr);
    /** 清掉下一帧的直送标记（恢复由流程上游供图/供 ROI） */
    void clearDetectInputFrame() { m_detectInputActive = false; }

    /**
     * 只给流程入口的「矩形检测」送图并给整图 ROI，让流程按原设计继续跑：
     * 矩形检测裁出条带 → DL目标检测 在条带上推理。DL 模块本身不覆盖输入。
     */
    bool setFlowInputFrame(const QImage &frame, QString *error = nullptr);
    void clearFlowInputFrame() { m_flowInputActive = false; }

    /** 只给 DL 模块设整图 ROI（图像仍由流程上游供），每帧 Run 前重设 */
    bool setDetectRoi(const QSize &imageSize, QString *error = nullptr);
    void clearDetectRoi() { m_detectRoiActive = false; }

signals:
    void logMessage(const QString &text, int level);   // 0=信息 1=警告 2=错误

private:
    void *findModule(const char *typeName) const;      // 按模块类型名取模块对象指针
    bool feedLocalImage(QString *error);               // 把缓存的离线图像送给图像源（每帧都要送）
    void collectResult(FrameResult &out);              // 运行后采集结果
    void reportError(const QString &api, int code);

    VisionMasterSDK::VmSolution::IVmSolution  *m_solution  = nullptr;
    VisionMasterSDK::VmProcedure::IVmProcedure *m_procedure = nullptr;

    QString m_solutionPath;
    QString m_procedureName;
    quint64 m_frameIndex = 0;
    bool    m_initialized = false;

    // 离线图像缓存：SDK 模式下图像数据只在当次执行有效，执行完会被清空，
    // 所以这里保留一份像素数据，每次 Run 前重新送进图像源。
    QByteArray m_localPixels;
    int        m_localWidth  = 0;
    int        m_localHeight = 0;
    bool       m_hasLocalImage = false;
    bool       m_usePathMode   = false;   // true：图片交给 VM 自己解码（Qt 不支持的格式）
    QString    m_localImagePath;

    // DL 模块直送图像：像素缓冲必须在 Run 期间保持有效
    QImage     m_detectInputImage;
    QByteArray m_detectInputPixels;
    bool       m_detectInputActive = false;
    bool applyDetectInput(QString *error);

    QImage     m_flowInputImage;
    QByteArray m_flowInputPixels;
    bool       m_flowInputActive = false;
    bool applyFlowInput(QString *error);

    QSize      m_detectRoiSize;
    bool       m_detectRoiActive = false;
    bool applyDetectRoi(QString *error);
};

#endif // VMSOLUTIONENGINE_H
