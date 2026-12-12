#include "vmsolutionengine.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>

#include <cstring>

#include "IVmDivideImage.h"
#include "IVmImageBinary.h"
#include "IVmImageFilter.h"
#include "IVmImageSource.h"
#include "IVmProcedure.h"
#include "IVmRectFind.h"
#include "IVmSolution.h"
#include "IVmCnnDetect.h"
#include "VMException.h"

using namespace VisionMasterSDK;
using namespace VisionMasterSDK::VmSolution;
using namespace VisionMasterSDK::VmProcedure;
using namespace VisionMasterSDK::ImageSourceModule;
using namespace VisionMasterSDK::IMVSRectFindModu;
using namespace VisionMasterSDK::IMVSDivideImageModu;
using namespace VisionMasterSDK::IMVSCnnDetectModu;
using namespace VisionMasterSDK::IMVSImageFilterModu;
using namespace VisionMasterSDK::IMVSBinaryModu;

namespace {

/** 方案内名称既可能是 UTF-8 也可能是本地编码，这里做一次兜底解码 */
QString vmString(const char *raw)
{
    const QByteArray bytes(raw);
    if (bytes.isEmpty()) {
        return QString();
    }
    const QString utf8 = QString::fromUtf8(bytes);
    return utf8.contains(QChar(0xFFFD)) ? QString::fromLocal8Bit(bytes) : utf8;
}

/**
 * 把灰度图按「行跨距 = 宽度」紧凑打包。
 *
 * QImage 每行按 4 字节对齐（bytesPerLine ≥ width），而 SDK 的 ImageBaseData 没有行宽
 * 字段，模块一律按 Width 计算行跨距。宽度不是 4 的倍数时，直接把 constBits() 和
 * sizeInBytes() 递进去，每行会多出 1~3 个字节，逐行错位后模块报 0xE0000510
 * 「输入图像非法」—— 22420 宽能过、22421 宽就失败的根因就在这里。
 */
QByteArray packGrayscale(QImage image)
{
    if (image.isNull()) {
        return QByteArray();
    }
    if (image.format() != QImage::Format_Grayscale8) {
        image = image.convertToFormat(QImage::Format_Grayscale8);
    }
    const int width  = image.width();
    const int height = image.height();
    QByteArray out;
    out.resize(static_cast<qsizetype>(width) * height);
    char *dst = out.data();
    for (int y = 0; y < height; ++y) {
        memcpy(dst + static_cast<qptrdiff>(y) * width,
               image.constScanLine(y), static_cast<size_t>(width));
    }
    return out;
}

QImage imageFromBaseData(const ImageBaseData &data)
{
    if (data.ImageData == nullptr || data.Width <= 0 || data.Height <= 0) {
        return QImage();
    }
    const uchar *bits = static_cast<const uchar *>(data.ImageData);
    if (data.Pixelformat == MVD_PIXEL_MONO_08) {
        return QImage(bits, data.Width, data.Height, data.Width, QImage::Format_Grayscale8).copy();
    }
    if (data.Pixelformat == MVD_PIXEL_RGB_RGB24_C3) {
        return QImage(bits, data.Width, data.Height, data.Width * 3, QImage::Format_RGB888).copy();
    }
    return QImage();
}

BoxData boxFromRectBox(const RectBox &box)
{
    BoxData out;
    out.centerX = box.CenterPoint.X;
    out.centerY = box.CenterPoint.Y;
    out.width   = box.BoxWidth;
    out.height  = box.BoxHeight;
    out.angle   = box.Angle;
    return out;
}

/** 把任意类型的流程输出转成可读文本（自适应不同方案的输出项） */
QString ioValueText(VmIoBase *io)
{
    if (io == nullptr) {
        return QString();
    }
    switch (io->eType) {
    case IO_TYPE_INT: {
        const auto *value = static_cast<const IntDataArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pIntVal; ++i) {
            parts << QString::number(value->pIntVal[i]);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_FLOAT: {
        const auto *value = static_cast<const FloatDataArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pFloatVal; ++i) {
            parts << QString::number(value->pFloatVal[i], 'f', 3);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_STRING: {
        const auto *value = static_cast<const StringDataArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->astStringVal; ++i) {
            parts << vmString(value->astStringVal[i].strValue);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_IMAGE: {
        const auto *value = static_cast<const IoImage *>(io);
        return QStringLiteral("图像 %1x%2")
            .arg(value->stImage.Width)
            .arg(value->stImage.Height);
    }
    case IO_TYPE_BYTE: {
        const auto *value = static_cast<const ByteArrayData *>(io);
        return QStringLiteral("二进制 %1 字节").arg(static_cast<qulonglong>(value->nDataLen));
    }
    case IO_TYPE_POINT_F: {
        const auto *value = static_cast<const IoPointArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pPointVal; ++i) {
            parts << QStringLiteral("(%1, %2)")
                         .arg(value->pPointVal[i].X, 0, 'f', 2)
                         .arg(value->pPointVal[i].Y, 0, 'f', 2);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_LINE: {
        const auto *value = static_cast<const IoLineArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pLineVal; ++i) {
            parts << QStringLiteral("(%1,%2)-(%3,%4)")
                         .arg(value->pLineVal[i].StartPoint.X, 0, 'f', 2)
                         .arg(value->pLineVal[i].StartPoint.Y, 0, 'f', 2)
                         .arg(value->pLineVal[i].EndPoint.X, 0, 'f', 2)
                         .arg(value->pLineVal[i].EndPoint.Y, 0, 'f', 2);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_CIRCLE: {
        const auto *value = static_cast<const IoCircleArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pCircleVal; ++i) {
            parts << QStringLiteral("(%1, %2) R=%3")
                         .arg(value->pCircleVal[i].CenterPoint.X, 0, 'f', 2)
                         .arg(value->pCircleVal[i].CenterPoint.Y, 0, 'f', 2)
                         .arg(value->pCircleVal[i].Radius, 0, 'f', 2);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_ROIBOX: {
        const auto *value = static_cast<const IoRectBoxArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pBoxVal; ++i) {
            parts << QStringLiteral("中心(%1, %2) %3x%4 角度%5")
                         .arg(value->pBoxVal[i].CenterPoint.X, 0, 'f', 2)
                         .arg(value->pBoxVal[i].CenterPoint.Y, 0, 'f', 2)
                         .arg(value->pBoxVal[i].BoxWidth, 0, 'f', 2)
                         .arg(value->pBoxVal[i].BoxHeight, 0, 'f', 2)
                         .arg(value->pBoxVal[i].Angle, 0, 'f', 2);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_RECT_F: {
        const auto *value = static_cast<const IoRectFArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pRectVal; ++i) {
            parts << QStringLiteral("(%1, %2) %3x%4")
                         .arg(value->pRectVal[i].RectPoint.X, 0, 'f', 2)
                         .arg(value->pRectVal[i].RectPoint.Y, 0, 'f', 2)
                         .arg(value->pRectVal[i].RectWidth, 0, 'f', 2)
                         .arg(value->pRectVal[i].RectHeight, 0, 'f', 2);
        }
        return parts.join(QStringLiteral(", "));
    }
    case IO_TYPE_POSTURE: {
        const auto *value = static_cast<const IoPostureArray *>(io);
        QStringList parts;
        for (int i = 0; i < value->nValueNum && value->pPosture; ++i) {
            parts << QStringLiteral("(%1, %2) R=%3")
                         .arg(value->pPosture[i].stPoint.X, 0, 'f', 2)
                         .arg(value->pPosture[i].stPoint.Y, 0, 'f', 2)
                         .arg(value->pPosture[i].R, 0, 'f', 2);
        }
        return parts.join(QStringLiteral(", "));
    }
    default:
        return QStringLiteral("不支持直接显示的输出类型(%1)").arg(static_cast<int>(io->eType));
    }
}

} // namespace

VmSolutionEngine::VmSolutionEngine(QObject *parent)
    : QObject(parent)
{
}

VmSolutionEngine::~VmSolutionEngine()
{
    // 注意：SDK 要求资源释放在程序退出前显式调用，析构里只做兜底
    if (m_solution != nullptr) {
        m_solution = nullptr;
    }
}

bool VmSolutionEngine::initialize(QString *error)
{
    if (m_initialized) {
        return true;
    }
    try {
        m_solution = CreateSolutionInstance();
        if (m_solution == nullptr) {
            if (error) {
                *error = QStringLiteral("创建方案实例失败");
            }
            return false;
        }
        // 统一使用 UTF-8，保证中文方案路径/模块名不乱码
        SetGlobalEncoding(IMVS_ENCODING_UTF8);
        m_initialized = true;
        emit logMessage(QStringLiteral("VM SDK 初始化完成"), 0);
        return true;
    } catch (CVmException &ex) {
        const QString text = QStringLiteral("CreateSolutionInstance 失败：0x%1")
                                 .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    } catch (...) {
        const QString text = QStringLiteral("CreateSolutionInstance 接口异常");
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    }
}

void VmSolutionEngine::shutdown()
{
    closeSolution();
    if (m_initialized) {
        try {
            DisposeResource();   // 进程退出前释放 VM 资源
        } catch (...) {
            // 退出阶段忽略异常
        }
        m_initialized = false;
    }
    m_solution = nullptr;
}

bool VmSolutionEngine::loadSolution(const QString &path, const QString &password, QString *error)
{
    if (!initialize(error)) {
        return false;
    }
    closeSolution();

    const QString absolute = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    const QByteArray pathUtf8 = absolute.toUtf8();
    const QByteArray pwdUtf8  = password.toUtf8();

    try {
        m_solution = LoadSolution(pathUtf8.constData(), pwdUtf8.constData(), false);
    } catch (CVmException &ex) {
        const QString text = QStringLiteral("LoadSolution 失败：0x%1")
                                 .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    }

    if (m_solution == nullptr) {
        const QString text = QStringLiteral("LoadSolution 返回空指针：%1").arg(absolute);
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    }

    // 取方案内第一个流程（001.sol 中为“流程1”）
    QString procedureName;
    if (ProcessInfoList *list = m_solution->GetAllProcedureList()) {
        if (list->nNum > 0) {
            procedureName = vmString(list->astProcessInfo[0].strProcessName);
        }
    }
    if (procedureName.isEmpty()) {
        const QString text = QStringLiteral("方案内没有可运行的流程");
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    }

    const QByteArray prcName = procedureName.toUtf8();
    m_procedure = static_cast<IVmProcedure *>((*m_solution)[prcName.constData()]);
    if (m_procedure == nullptr) {
        const QString text = QStringLiteral("找不到流程：%1").arg(procedureName);
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    }

    // 需要读取模块结果，必须使能结果回调
    m_solution->EnableModulesCallback();

    m_solutionPath  = absolute;
    m_procedureName = procedureName;
    m_frameIndex    = 0;

    emit logMessage(QStringLiteral("方案加载成功：%1（流程：%2）").arg(m_solutionPath, m_procedureName), 0);
    return true;
}

void VmSolutionEngine::closeSolution()
{
    if (m_solution != nullptr) {
        try {
            DestroySolutionInstance(m_solution);
        } catch (...) {
            // 关闭阶段的异常不影响流程
        }
    }
    m_solution  = nullptr;
    m_procedure = nullptr;
    m_solutionPath.clear();
    m_procedureName.clear();
    m_frameIndex = 0;
    clearLocalImage();
}

QStringList VmSolutionEngine::moduleSummary() const
{
    QStringList rows;
    if (m_procedure == nullptr) {
        return rows;
    }
    if (ModuleInfoList *list = m_procedure->GetProcedureModuleList()) {
        for (unsigned int i = 0; i < list->nNum; ++i) {
            const ModuInfo &info = list->astModuleInfo[i];
            rows << QStringLiteral("%1  [%2]").arg(vmString(info.strDisplayName), vmString(info.strModuleName));
        }
    }
    return rows;
}

bool VmSolutionEngine::runOnce(const QString &trigger, FrameResult &out, QString *error)
{
    out = FrameResult();
    out.trigger = trigger;

    if (m_procedure == nullptr) {
        out.error = QStringLiteral("方案未加载");
        if (error) {
            *error = out.error;
        }
        return false;
    }

    QElapsedTimer timer;
    timer.start();

    // SDK 模式下图像数据仅当次执行有效，执行后会被清空，所以每帧执行前都要重送
    if (m_hasLocalImage) {
        QString feedError;
        if (!feedLocalImage(&feedError)) {
            out.error = feedError;
            if (error) {
                *error = feedError;
            }
            emit logMessage(feedError, 2);
            return false;
        }
    }

    if (m_flowInputActive) {
        QString flowError;
        if (!applyFlowInput(&flowError)) {
            out.error = flowError;
            if (error) *error = flowError;
            emit logMessage(flowError, 2);
            return false;
        }
    }

    if (m_detectRoiActive && !m_detectInputActive) {
        QString roiError;
        if (!applyDetectRoi(&roiError))
            emit logMessage(roiError, 1);
    }

    if (m_detectInputActive) {
        QString inputError;
        if (!applyDetectInput(&inputError)) {
            out.error = inputError;
            if (error) *error = inputError;
            emit logMessage(inputError, 2);
            return false;
        }
    } else {
        m_detectInputPixels.clear();
    }

    const QByteArray cmd = trigger.toUtf8();
    try {
        m_procedure->Run(cmd.isEmpty() ? nullptr : cmd.constData(), true, true);
    } catch (CVmException &ex) {
        out.error = QStringLiteral("流程执行失败：0x%1")
                        .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        if (error) {
            *error = out.error;
        }
        emit logMessage(out.error, 2);
        return false;
    } catch (...) {
        out.error = QStringLiteral("流程执行接口异常");
        if (error) {
            *error = out.error;
        }
        emit logMessage(out.error, 2);
        return false;
    }

    out.elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1000000.0;

    // 取结果的 SDK 调用同样可能抛异常，必须就地兜住：
    // 任何异常逃出 Qt 槽函数都会直接终止进程（崩溃转储里的 CPP_EH_EXCEPTION 就是这种）
    try {
        collectResult(out);
    } catch (CVmException &ex) {
        out.error = QStringLiteral("结果获取失败：0x%1")
                        .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        emit logMessage(out.error, 2);
    } catch (...) {
        out.error = QStringLiteral("结果获取接口异常");
        emit logMessage(out.error, 2);
    }
    if (!out.moduleErrors.isEmpty())
        emit logMessage(QStringLiteral("流程模块异常：%1").arg(out.moduleErrors.join(QStringLiteral("，"))), 1);
    return true;
}

void VmSolutionEngine::collectResult(FrameResult &out)
{
    if (m_procedure == nullptr) {
        return;
    }

    out.index    = ++m_frameIndex;
    out.executed = (m_procedure->GetIsExecuteNormal() != 0);

    // 图像源1：输出图像
    if (auto *source = static_cast<ImageSourceModuleTool *>(findModule("ImageSourceModule"))) {
        if (ImageSourceResults *result = source->GetResult()) {
            out.image    = imageFromBaseData(result->GetImageData());
            out.frameNum = result->GetFrameNum();
        }
    }

    // 矩形检测1：中心/宽高/角度
    if (auto *rectTool = static_cast<IMVSRectFindModuTool *>(findModule("IMVSRectFindModu"))) {
        if (RectFindResults *result = rectTool->GetResult()) {
            out.rect       = boxFromRectBox(result->GetRectBox());
            out.hasRect    = true;
            out.rectStatus = result->GetModuStatus();
        }
    }

    // DL目标检测1：缺陷检测框（类别/置信度/位置）
    if (auto *detectTool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"))) {
        if (CnnDetectResults *result = detectTool->GetResult()) {
            out.hasDetect    = true;
            out.detectStatus = result->GetModuStatus();
            const int n = qMin(result->GetPredictNumber(), 1000);
            out.detections.reserve(n);
            for (int i = 0; i < n; ++i) {
                ICNNDetectPredInfo *info = result->GetPredictInfo(i);
                if (info == nullptr)
                    continue;
                DetectionBox d;
                d.label      = info->GetLabel();
                d.confidence = info->GetConfidence();
                char name[128] = {0};
                info->GetLabelName(name);
                d.labelName = vmString(name);
                d.box       = boxFromRectBox(info->GetPredictBox());
                out.detections.append(d);
            }
        }
    }

    // 划片拆分2：子图数量与各子图 ROI
    if (auto *divideTool = static_cast<IMVSDivideImageModuTool *>(findModule("IMVSDivideImageModu"))) {
        if (DivideImageResults *result = divideTool->GetResult()) {
            out.divideCount  = result->GetDivideCount();
            out.divideStatus = result->GetModuStatus();
            const int count  = qMin(out.divideCount, 512);
            out.cells.reserve(count);
            for (int i = 0; i < count; ++i) {
                out.cells.append(boxFromRectBox(result->GetDivideRectAt(i)));
            }
        }
    }

    // 流程输出：不依赖具体方案，方案里新增输出也能自动显示
    if (IMVSProcedureResults *result = m_procedure->GetResult()) {
        IoNameInfoArray names = result->GetAllOutputNameInfo();
        for (int i = 0; i < names.nNameNum; ++i) {
            VmIoBase *value = result->GetOutputObject(names.pstIo[i]);
            out.outputs.append(qMakePair(vmString(names.pstIo[i].strIoName), ioValueText(value)));
        }

        // 模块级错误：流程里哪个模块没跑通，直接给出模块名与错误码（排查用）
        if (ModuRunErrorInfoList *errors = m_procedure->GetModuErrorInfoList()) {
            const int n = qMin<int>(errors->nNum, MAX_MODULE_RUN_ERROR_INFO_NUM);
            for (int i = 0; i < n; ++i) {
                const ModuRunErrorInfo &info = errors->stModuErrorInfo[i];
                out.moduleErrors.append(QStringLiteral("%1(0x%2)")
                                            .arg(vmString(info.strDisplayName))
                                            .arg(static_cast<uint>(info.nErrorCode), 0, 16));
            }
        }
    }
}

void *VmSolutionEngine::findModule(const char *typeName) const
{
    if (m_solution == nullptr || m_procedure == nullptr) {
        return nullptr;
    }
    ModuleInfoList *list = m_solution->GetAllModuleList();
    if (list == nullptr) {
        return nullptr;
    }
    for (unsigned int i = 0; i < list->nNum; ++i) {
        const ModuInfo &info = list->astModuleInfo[i];
        if (qstrcmp(info.strModuleName, typeName) != 0) {
            continue;
        }
        // 模块对象访问键为 “流程名.模块显示名”
        const QString key = m_procedureName + QLatin1Char('.') + vmString(info.strDisplayName);
        const QByteArray keyUtf8 = key.toUtf8();
        return (*m_solution)[keyUtf8.constData()];
    }
    return nullptr;
}

bool VmSolutionEngine::feedLocalImage(QString *error)
{
    const bool pathMode = m_usePathMode;
    if (!pathMode && (m_localPixels.isEmpty() || m_localWidth <= 0 || m_localHeight <= 0)) {
        if (error) {
            *error = QStringLiteral("离线图像缓存为空");
        }
        return false;
    }

    auto *source = static_cast<ImageSourceModuleTool *>(findModule("ImageSourceModule"));
    if (source == nullptr) {
        if (error) {
            *error = QStringLiteral("方案中没有图像源模块");
        }
        return false;
    }
    ImageSourceParams *params = source->GetParamObj();
    if (params == nullptr) {
        if (error) {
            *error = QStringLiteral("图像源参数对象获取失败");
        }
        return false;
    }

    if (pathMode) {
        // 交给 VM 解码：路径按本地编码传，SDK 内部以 ANSI 解析
        const QByteArray nativePath = QDir::toNativeSeparators(m_localImagePath).toLocal8Bit();
        try {
            params->SetImageSourceType(ImageSourceType_SDK);
            source->SetImagePath(nativePath.constData());
        } catch (CVmException &ex) {
            if (error) {
                *error = QStringLiteral("图片交给 VM 解码失败：0x%1")
                             .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
            }
            return false;
        }
        return true;
    }

    ImageBaseData data = {};
    data.ImageData   = m_localPixels.data();
    data.DataLen     = static_cast<unsigned int>(m_localPixels.size());
    data.Width       = m_localWidth;
    data.Height      = m_localHeight;
    data.Pixelformat = MVD_PIXEL_MONO_08;

    try {
        params->SetImageSourceType(ImageSourceType_SDK);   // 改由 SDK 供图
        params->SetPixelFormat(PixelFormat_MONO8);
        // 关键点：直接送像素数据。走 SetImagePath 时 SDK 按 ANSI 解析路径，
        // 含中文的目录（如 …\分步骤实现\）会报 0xE0000203 文件不存在。
        source->SetImageData(&data, true);                 // true：SDK 内部拷贝
    } catch (CVmException &ex) {
        if (error) {
            *error = QStringLiteral("送图失败：0x%1").arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        }
        return false;
    }
    return true;
}

bool VmSolutionEngine::useLocalImage(const QString &imagePath, QString *error)
{
    // 统一的失败出口：写入 error 并记一条日志，调用方不必重复记录
    auto fail = [&](const QString &text) {
        if (error) {
            *error = text;
        }
        emit logMessage(text, 2);
        return false;
    };

    const QFileInfo info(imagePath);
    if (!info.exists() || !info.isFile()) {
        return fail(QStringLiteral("离线图片不存在：%1").arg(imagePath));
    }

    // Qt 默认的解码内存上限是 128MB，工业相机图（上亿像素）会被判成“格式不支持”，这里放开
    QImageReader reader(imagePath);
    reader.setDecideFormatFromContent(true);
    reader.setAllocationLimit(0);
    QImage image = reader.read();

    if (image.isNull()) {
        // Qt 解不了（如 TIFF 等插件缺失的格式）就退回“路径模式”，让 VM 自己解码
        m_localImagePath = imagePath;
        m_usePathMode    = true;
        m_hasLocalImage  = true;
        m_localPixels.clear();
        QString pathError;
        if (!feedLocalImage(&pathError)) {
            m_hasLocalImage = false;
            return fail(QStringLiteral("图片无法解码：%1（Qt：%2；VM：%3）")
                            .arg(info.fileName(), reader.errorString(), pathError));
        }
        emit logMessage(QStringLiteral("离线图像已载入：%1（交由 VM 解码）").arg(info.fileName()), 0);
        return true;
    }
    if (image.format() != QImage::Format_Grayscale8) {
        image = image.convertToFormat(QImage::Format_Grayscale8);
    }
    m_usePathMode = false;

    // ImageBaseData 没有行宽字段，按宽度紧凑重排一份，避免 4 字节对齐带来的行尾填充
    const int width  = image.width();
    const int height = image.height();
    m_localPixels.resize(static_cast<qsizetype>(width) * height);
    for (int y = 0; y < height; ++y) {
        memcpy(m_localPixels.data() + static_cast<qptrdiff>(y) * width, image.constScanLine(y), width);
    }
    m_localWidth    = width;
    m_localHeight   = height;
    m_hasLocalImage = true;
    m_localImagePath = imagePath;

    QString feedError;
    if (!feedLocalImage(&feedError)) {
        m_hasLocalImage = false;
        return fail(feedError);
    }

    emit logMessage(QStringLiteral("离线图像已载入：%1（%2×%3 灰度）")
                        .arg(info.fileName()).arg(width).arg(height), 0);
    return true;
}

void VmSolutionEngine::clearLocalImage()
{
    m_usePathMode = false;
    m_localPixels.clear();
    m_localWidth  = 0;
    m_localHeight = 0;
    m_hasLocalImage = false;
    m_localImagePath.clear();
}

bool VmSolutionEngine::divideGrid(int *numX, int *numY) const
{
    auto *tool = static_cast<IMVSDivideImageModuTool *>(findModule("IMVSDivideImageModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr) {
        return false;
    }
    try {
        DivideImageParams *params = tool->GetParamObj();
        if (numX) {
            *numX = params->GetNumX();
        }
        if (numY) {
            *numY = params->GetNumY();
        }
        return true;
    } catch (...) {
        return false;
    }
}

QString VmSolutionEngine::detectModelPath() const
{
    auto *tool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr)
        return QString();
    try {
        return vmString(tool->GetParamObj()->GetLoadModelPath());
    } catch (...) {
        return QString();
    }
}

bool VmSolutionEngine::setDetectModelPath(const QString &path, QString *error)
{
    auto *tool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr) {
        if (error) *error = QStringLiteral("方案中没有 DL目标检测模块");
        return false;
    }
    try {
        tool->GetParamObj()->SetLoadModelPath(QDir::toNativeSeparators(path).toUtf8().constData());
        return true;
    } catch (CVmException &ex) {
        if (error) *error = QStringLiteral("设置模型路径失败：0x%1")
                                .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        return false;
    }
}

double VmSolutionEngine::detectMinScore() const
{
    auto *tool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr)
        return -1.0;
    try {
        return tool->GetParamObj()->GetMinScore();
    } catch (...) {
        return -1.0;
    }
}

bool VmSolutionEngine::setDetectMinScore(double score, QString *error)
{
    auto *tool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr) {
        if (error) *error = QStringLiteral("方案中没有 DL目标检测模块");
        return false;
    }
    try {
        tool->GetParamObj()->SetMinScore(qBound(0.01, score, 1.0));
        return true;
    } catch (CVmException &ex) {
        if (error) *error = QStringLiteral("设置置信度阈值失败：0x%1")
                                .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        return false;
    }
}

bool VmSolutionEngine::setDetectInputFrame(const QImage &frame, QString *error)
{
    if (frame.isNull()) {
        if (error) *error = QStringLiteral("送检图像为空");
        return false;
    }
    m_detectInputImage  = frame.convertToFormat(QImage::Format_Grayscale8);
    m_detectInputActive = true;
    return applyDetectInput(error);
}

// 直送图像/整图 ROI 只在「当次执行」有效，因此每帧 Run 前都要重新设一次
bool VmSolutionEngine::applyDetectInput(QString *error)
{
    auto *tool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr) {
        if (error) *error = QStringLiteral("方案中没有 DL目标检测模块");
        return false;
    }
    if (m_detectInputImage.isNull()) {
        if (error) *error = QStringLiteral("送检图像为空");
        return false;
    }

    const QImage &gray = m_detectInputImage;
    m_detectInputPixels = packGrayscale(gray);

    try {
        CnnDetectParams *params = tool->GetParamObj();
        ImageBaseData data;
        data.ImageData   = m_detectInputPixels.data();
        data.DataLen     = static_cast<unsigned int>(m_detectInputPixels.size());
        data.Width       = gray.width();
        data.Height      = gray.height();
        data.Pixelformat = MVD_PIXEL_MONO_08;
        params->SetInputImage(&data);

        if (CnnDetectRoiManager *roi = params->GetModuRoiManager()) {
            RectBox box;
            box.CenterPoint.X = gray.width() / 2.0f;
            box.CenterPoint.Y = gray.height() / 2.0f;
            box.BoxWidth  = static_cast<float>(gray.width());
            box.BoxHeight = static_cast<float>(gray.height());
            box.Angle     = 0.0f;
            roi->SetRoiRectangle(box);
        }
        return true;
    } catch (CVmException &ex) {
        if (error) *error = QStringLiteral("DL 模块送图失败：0x%1")
                                .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        return false;
    } catch (...) {
        if (error) *error = QStringLiteral("DL 模块送图接口异常");
        return false;
    }
}

bool VmSolutionEngine::setDetectRoi(const QSize &imageSize, QString *error)
{
    if (imageSize.width() <= 0 || imageSize.height() <= 0) {
        if (error) *error = QStringLiteral("ROI 尺寸非法");
        return false;
    }
    m_detectRoiSize   = imageSize;
    m_detectRoiActive = true;
    return applyDetectRoi(error);
}

bool VmSolutionEngine::applyDetectRoi(QString *error)
{
    auto *tool = static_cast<IMVSCnnDetectModuTool *>(findModule("IMVSCnnDetectModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr) {
        if (error) *error = QStringLiteral("方案中没有 DL目标检测模块");
        return false;
    }
    try {
        if (CnnDetectRoiManager *roi = tool->GetParamObj()->GetModuRoiManager()) {
            RectBox box;
            box.CenterPoint.X = m_detectRoiSize.width() / 2.0f;
            box.CenterPoint.Y = m_detectRoiSize.height() / 2.0f;
            box.BoxWidth  = static_cast<float>(m_detectRoiSize.width());
            box.BoxHeight = static_cast<float>(m_detectRoiSize.height());
            box.Angle     = 0.0f;
            roi->SetRoiRectangle(box);
        }
        return true;
    } catch (...) {
        if (error) *error = QStringLiteral("DL 模块 ROI 设置失败");
        return false;
    }
}

bool VmSolutionEngine::setFlowInputFrame(const QImage &frame, QString *error)
{
    if (frame.isNull()) {
        if (error) *error = QStringLiteral("送检图像为空");
        return false;
    }
    m_flowInputImage  = frame.convertToFormat(QImage::Format_Grayscale8);
    m_flowInputActive = true;
    return applyFlowInput(error);
}

// 给「矩形检测」送图 + 整图 ROI，同样每帧 Run 前重设（仅当次执行有效）
bool VmSolutionEngine::applyFlowInput(QString *error)
{
    auto *rect = static_cast<IMVSRectFindModuTool *>(findModule("IMVSRectFindModu"));
    if (rect == nullptr || rect->GetParamObj() == nullptr) {
        if (error) *error = QStringLiteral("方案中没有矩形检测模块");
        return false;
    }
    if (m_flowInputImage.isNull()) {
        if (error) *error = QStringLiteral("送检图像为空");
        return false;
    }

    const QImage &gray = m_flowInputImage;
    m_flowInputPixels = packGrayscale(gray);
    try {
        RectFindParams *params = rect->GetParamObj();
        ImageBaseData data;
        data.ImageData   = m_flowInputPixels.data();
        data.DataLen     = static_cast<unsigned int>(m_flowInputPixels.size());
        data.Width       = gray.width();
        data.Height      = gray.height();
        data.Pixelformat = MVD_PIXEL_MONO_08;
        params->SetInputImage(&data);

        if (RectFindRoiManager *roi = params->GetModuRoiManager()) {
            RectBox box;
            box.CenterPoint.X = gray.width() / 2.0f;
            box.CenterPoint.Y = gray.height() / 2.0f;
            box.BoxWidth  = static_cast<float>(gray.width());
            box.BoxHeight = static_cast<float>(gray.height());
            box.Angle     = 0.0f;
            roi->SetRoiRectangle(box);
        }
        return true;
    } catch (CVmException &ex) {
        if (error) *error = QStringLiteral("矩形检测送图失败：0x%1")
                                .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        return false;
    } catch (...) {
        if (error) *error = QStringLiteral("矩形检测送图接口异常");
        return false;
    }
}

bool VmSolutionEngine::setDivideGrid(int numX, int numY, QString *error)
{
    auto *tool = static_cast<IMVSDivideImageModuTool *>(findModule("IMVSDivideImageModu"));
    if (tool == nullptr || tool->GetParamObj() == nullptr) {
        if (error) {
            *error = QStringLiteral("方案中没有划片拆分模块");
        }
        return false;
    }
    try {
        DivideImageParams *params = tool->GetParamObj();
        params->SetNumX(qBound(1, numX, 50));
        params->SetNumY(qBound(1, numY, 50));
        return true;
    } catch (CVmException &ex) {
        if (error) {
            *error = QStringLiteral("设置划片参数失败：0x%1")
                         .arg(static_cast<uint>(ex.GetErrorCode()), 0, 16);
        }
        return false;
    }
}

// ---------------------------------------------------------------------------
// 系统配置「方案」页的五个视觉参数：直接读写方案内三个模块的参数对象。
// 参数名与 VM 界面一一对应：
//   边缘阈值 → 矩形检测 EdgeStrength
//   滤波尺寸 → 图像滤波 KernelWidth / KernelHeight
//   阈值方式 → 图像二值化 BinaryType（固定 / 自动 OTSU / 相对均值）
//   极性     → 图像二值化 CompareType（由白到黑 = <= 阈值取白，由黑到白 = >=）
//   低阈值   → 图像二值化 LowThreshold
// 任一模块在方案里不存在时只跳过该项，不整体失败（不同方案的模块组合可能不同）。
// ---------------------------------------------------------------------------
bool VmSolutionEngine::readVisionParams(VisionParams *out, QStringList *missing) const
{
    if (out == nullptr) {
        return false;
    }
    bool any = false;

    if (auto *rect = static_cast<IMVSRectFindModuTool *>(findModule("IMVSRectFindModu"))) {
        RectFindParams *p = rect->GetParamObj();
        if (p != nullptr) {
            try {
                out->edgeThreshold = p->GetEdgeStrength();
                any = true;
            } catch (CVmException &) {
                if (missing) *missing << QStringLiteral("矩形检测");
            }
        }
    } else if (missing) {
        missing->append(QStringLiteral("矩形检测"));
    }

    if (auto *filter = static_cast<IMVSImageFilterModuTool *>(findModule("IMVSImageFilterModu"))) {
        ImageFilterParams *p = filter->GetParamObj();
        if (p != nullptr) {
            try {
                out->filterSize = p->GetKernelWidth();
                any = true;
            } catch (CVmException &) {
                if (missing) *missing << QStringLiteral("图像滤波");
            }
        }
    } else if (missing) {
        missing->append(QStringLiteral("图像滤波"));
    }

    if (auto *binary = static_cast<IMVSBinaryModuTool *>(findModule("IMVSBinaryModu"))) {
        ImageBinaryParams *p = binary->GetParamObj();
        if (p != nullptr) {
            try {
                switch (p->GetBinaryType()) {
                case BinaryType_HardThreshold: out->thresholdMode = 0; break;
                case BinaryType_OTSU:          out->thresholdMode = 1; break;
                case BinaryType_MeanThreshold:
                case BinaryType_GaussianThreshold:
                case BinaryType_Sauvola:       out->thresholdMode = 2; break;
                default:                       out->thresholdMode = 0; break;
                }
                out->polarity = (p->GetCompareType() == CompareType_LessEq) ? 0 : 1;
                out->lowThreshold = p->GetLowThreshold();
                any = true;
            } catch (CVmException &) {
                if (missing) *missing << QStringLiteral("图像二值化");
            }
        }
    } else if (missing) {
        missing->append(QStringLiteral("图像二值化"));
    }

    return any;
}

bool VmSolutionEngine::applyVisionParams(const VisionParams &params, QStringList *applied,
                                         QStringList *missing)
{
    bool any = false;

    if (auto *rect = static_cast<IMVSRectFindModuTool *>(findModule("IMVSRectFindModu"))) {
        RectFindParams *p = rect->GetParamObj();
        if (p != nullptr) {
            try {
                p->SetEdgeStrength(qBound(0, params.edgeThreshold, 255));
                if (applied) applied->append(QStringLiteral("边缘阈值 %1").arg(params.edgeThreshold));
                any = true;
            } catch (CVmException &) {
                if (missing) *missing << QStringLiteral("矩形检测(边缘阈值)");
            }
        }
    } else if (missing) {
        missing->append(QStringLiteral("矩形检测(边缘阈值)"));
    }

    if (auto *filter = static_cast<IMVSImageFilterModuTool *>(findModule("IMVSImageFilterModu"))) {
        ImageFilterParams *p = filter->GetParamObj();
        if (p != nullptr) {
            try {
                const int k = qBound(1, params.filterSize, 31);
                p->SetKernelWidth(k);
                p->SetKernelHeight(k);
                if (applied) applied->append(QStringLiteral("滤波尺寸 %1").arg(k));
                any = true;
            } catch (CVmException &) {
                if (missing) *missing << QStringLiteral("图像滤波(滤波尺寸)");
            }
        }
    } else if (missing) {
        missing->append(QStringLiteral("图像滤波(滤波尺寸)"));
    }

    if (auto *binary = static_cast<IMVSBinaryModuTool *>(findModule("IMVSBinaryModu"))) {
        ImageBinaryParams *p = binary->GetParamObj();
        if (p != nullptr) {
            try {
                // 阈值方式：0 固定硬阈值 / 1 自动 OTSU / 2 相对（均值）
                BinaryTypeEnum type = BinaryType_HardThreshold;
                if (params.thresholdMode == 1)      type = BinaryType_OTSU;
                else if (params.thresholdMode == 2) type = BinaryType_MeanThreshold;
                p->SetBinaryType(type);
                // 极性：由白到黑 = 暗目标（<= 阈值转白）；由黑到白 = 亮目标（>= 阈值转白）
                p->SetCompareType(params.polarity == 0 ? CompareType_LessEq
                                                       : CompareType_GreaterEq);
                p->SetLowThreshold(qBound(0, params.lowThreshold, 255));
                if (applied) {
                    applied->append(QStringLiteral("阈值方式 %1")
                                        .arg(params.thresholdMode == 1 ? QStringLiteral("自动")
                                             : params.thresholdMode == 2 ? QStringLiteral("相对")
                                                                         : QStringLiteral("固定")));
                    applied->append(QStringLiteral("极性 %1")
                                        .arg(params.polarity == 0 ? QStringLiteral("由白到黑")
                                                                  : QStringLiteral("由黑到白")));
                    applied->append(QStringLiteral("低阈值 %1").arg(params.lowThreshold));
                }
                any = true;
            } catch (CVmException &) {
                if (missing) *missing << QStringLiteral("图像二值化(阈值/极性)");
            }
        }
    } else if (missing) {
        missing->append(QStringLiteral("图像二值化(阈值/极性)"));
    }

    return any;
}
