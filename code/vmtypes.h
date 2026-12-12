#ifndef VMTYPES_H
#define VMTYPES_H

#include <QImage>
#include <QMetaType>
#include <QString>
#include <QVector>

/**
 * @brief 带角度矩形（对应 VM 的 RectBox）
 */
struct BoxData
{
    double centerX = 0.0;
    double centerY = 0.0;
    double width   = 0.0;
    double height  = 0.0;
    double angle   = 0.0;
};

/**
 * @brief 单个 DL 目标检测预测框
 *
 * 对应 001.sol 中「DL目标检测1」模块的一条预测：
 *   label/labelName 缺陷类别（当前模型：碎片/异物）
 *   confidence      置信度
 *   box             检测框（中心点 + 宽高 + 角度）
 */
struct DetectionBox
{
    int     label = -1;
    QString labelName;
    double  confidence = 0.0;
    BoxData box;
};

/**
 * @brief 一帧的运行结果
 *
 * 字段与 001.sol 的模块一一对应：
 *   图像源1        -> image / frameNum
 *   矩形检测1      -> rect / rectStatus
 *   划片拆分2      -> cells / divideCount / divideStatus
 *   流程1          -> executed / elapsedMs / outputs
 */
struct FrameResult
{
    quint64 index      = 0;        // 运行序号
    QString trigger;               // 触发字符串
    bool    executed   = false;    // 流程内模块是否全部正常
    double  elapsedMs  = 0.0;      // 本帧耗时

    QImage  image;                 // 图像源输出图像
    int     frameNum   = 0;        // 图像源帧号

    bool    hasRect    = false;    // 是否取到矩形结果
    BoxData rect;                  // 矩形检测1 结果
    int     rectStatus = -1;       // 矩形检测1 模块状态(<0 表示未取到)

    int     divideCount  = 0;      // 划片拆分2 输出子图数量
    int     divideStatus = -1;     // 划片拆分2 模块状态
    QVector<BoxData> cells;        // 划片拆分2 的各子图 ROI

    QVector<DetectionBox> detections;  // DL目标检测1 的预测框（缺陷位置+类别+置信度）
    bool    hasDetect   = false;    // 是否取到 DL 检测结果
    int     detectStatus = -1;      // DL 模块状态

    QVector<QPair<QString, QString>> outputs;  // 流程输出（名称/值），自适应任意方案
    QStringList moduleErrors;      // 本次运行的模块级错误（模块名: 错误码）

    QString error;                 // 失败原因
};

Q_DECLARE_METATYPE(FrameResult)

/**
 * @brief 系统配置「方案」页里的视觉参数（对应方案内三个模块的参数）
 *
 *   edgeThreshold → 矩形检测「边缘阈值」
 *   filterSize    → 图像滤波「核尺寸」（宽高同值）
 *   thresholdMode → 图像二值化「阈值方式」：0=固定 1=自动(OTSU) 2=相对(均值)
 *   polarity      → 图像二值化「极性」：0=由白到黑 1=由黑到白
 *   lowThreshold  → 图像二值化「低阈值」
 */
struct VisionParams
{
    int edgeThreshold = 60;
    int filterSize    = 5;
    int thresholdMode = 0;
    int polarity      = 0;
    int lowThreshold  = 30;
};

#endif // VMTYPES_H
