#include "detectioncontroller.h"
#include "appsettings.h"
#include "defectnames.h"
#include "vmsolutionengine.h"
#include "stitcher.h"

#include <QCoreApplication>
#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include "appconfig.h"
#include <QStringList>
#include <QTransform>
#include <QThread>
#include <QVector>

#include <atomic>

#ifdef Q_OS_WIN
#include <objbase.h>
#endif

// 上屏不再预降采样：CanvasWidget 自己按缩放取样（缩小走缓存的逐级降采样，
// 放大只取可见区域），因此这里不保留「上屏最大宽度」常量。

// 绿色部署：相对路径一律基于 exe 所在目录解析
static QString resolveAgainstAppDir(const QString &path){
    if (path.isEmpty())
        return path;
    const QFileInfo fi(path);
    if (fi.isAbsolute())
        return path;
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/") + path);
}

// 渲染图：把缺陷框与类别标到拼接图副本上（系统配置「存图」页的渲染图开关用）
static QImage renderPiece(const QImage &src, const QVector<DetectionBox> &defects, int seq){
    if (src.isNull())
        return QImage();
    QImage img = src.convertToFormat(QImage::Format_RGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const int h = img.height();
    const int penW = qMax(3, h / 400);
    const int fontPx = qMax(20, h / 55);
    QFont font = p.font();
    font.setPixelSize(fontPx);
    font.setBold(true);
    p.setFont(font);

    p.setPen(QPen(QColor("#F76900"), penW));
    p.setBrush(Qt::NoBrush);
    for (const DetectionBox &d : defects) {
        const QRectF r(d.box.centerX - d.box.width / 2.0,
                       d.box.centerY - d.box.height / 2.0,
                       d.box.width, d.box.height);
        p.drawRect(r);

        const QString label = QStringLiteral("%1 %2%")
                                  .arg(canonicalDefectName(d.labelName))
                                  .arg(d.confidence * 100.0, 0, 'f', 1);
        const QFontMetricsF fm(font);
        const QRectF textRect = fm.boundingRect(label).adjusted(-penW * 2, -penW, penW * 2, penW);
        QRectF boxRect(r.left(), r.top() - textRect.height(), textRect.width(), textRect.height());
        if (boxRect.top() < 0)
            boxRect.moveTop(r.top());
        p.fillRect(boxRect, QColor(0xF7, 0x69, 0x00, 210));
        p.setPen(QColor("#FFFFFF"));
        p.drawText(boxRect, Qt::AlignCenter, label);
        p.setPen(QPen(QColor("#F76900"), penW));
    }

    // 左上角标注序列号，便于对着历史列表核对
    const QString cap = QStringLiteral("序列 %1").arg(seq);
    const QFontMetricsF fm(font);
    const QRectF capRect(penW * 4, penW * 4,
                         fm.horizontalAdvance(cap) + penW * 6, fm.height() + penW * 2);
    p.fillRect(capRect, QColor(0, 0, 0, 160));
    p.setPen(QColor("#FFFFFF"));
    p.drawText(capRect, Qt::AlignCenter, cap);
    p.end();
    return img;
}

DetectionController::DetectionController(QObject *parent)
    : QObject(parent)
{
    // runFinished 跨线程排队投递需要注册元类型
    qRegisterMetaType<DetectionController::RunResult>("DetectionController::RunResult");
    m_resRoot = QCoreApplication::applicationDirPath() + QStringLiteral("/res");
}

DetectionController::~DetectionController()
{
    // SDK 对象只能在它自己的线程里销毁：线程还在时先转发过去收尾，
    // 线程已结束时直接本地收尾（此时不会有两个线程同时碰 SDK）
    QThread *t = thread();
    if (t && t != QThread::currentThread() && t->isRunning()) {
        QMetaObject::invokeMethod(this, [this]() { shutdownInWorker(); },
                                  Qt::BlockingQueuedConnection);
        return;
    }
    shutdownInWorker();
}

// ---------------------------------------------------------------------------
// 线程归属
// 所有 VM SDK 调用都必须在控制器所属线程（检测线程）里执行。主线程调用公开接口时
// 由下面的转发层排队到检测线程执行，避免两个线程同时操作同一套 SDK 模块。
// ---------------------------------------------------------------------------
bool DetectionController::inWorker() const
{
    QThread *t = thread();
    // 还没被 moveToThread / 线程未运行时，直接在当前线程执行（不可阻塞等待，
    // 否则调用方会死等一个永远不会处理事件的目标线程）
    return !t || t == QThread::currentThread() || !t->isRunning();
}

void DetectionController::cacheReady(bool ready)
{
    QMutexLocker locker(&m_metaMutex);
    m_readyCache = ready;
}

void DetectionController::cacheModelPath(const QString &path)
{
    QMutexLocker locker(&m_metaMutex);
    m_modelPathCache = path;
}

bool DetectionController::initialize(QString *error)
{
    if (!inWorker()) {
        bool ok = false;
        QString err;
        QMetaObject::invokeMethod(
            this, [this, &ok, &err]() { ok = initializeImpl(&err); },
            Qt::BlockingQueuedConnection);
        if (error) *error = err;
        return ok;
    }
    return initializeImpl(error);
}

bool DetectionController::initializeImpl(QString *error)
{
    if (m_initialized)
        return true;

#ifdef Q_OS_WIN
    // VM SDK 的模块内部用到 COM。主线程在 QApplication 构造时已由 OleInitialize 初始化为
    // STA，检测线程是新线程，必须自己初始化——否则 SDK 在后台线程里的 COM 调用会抛异常
    // （表现为每次检测都生成一份 bin/sunSun.exe-*.dmp 崩溃记录，功能看起来却正常）。
    if (!m_comInitialized) {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        m_comInitialized = (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE);
        if (!m_comInitialized)
            emit logMessage(QStringLiteral("检测线程 COM 初始化失败（0x%1），后台检测可能异常")
                                .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0')), 1);
    }
#endif

    // 结果根目录要在 SDK 起来之前就定好：SDK 初始化本身会打一条日志，
    // 那时如果还用构造函数里的 exe/res 默认值，就会凭空建出 bin/res/log
    QSettings *settings = appSettings();
    m_resRoot = resolveAgainstAppDir(
        settings->value(QStringLiteral("save/resRoot"), m_resRoot).toString());
    m_engine = new VmSolutionEngine(this);
    connect(m_engine, &VmSolutionEngine::logMessage,
            this, &DetectionController::logMessage);
    if (!m_engine->initialize(error))
        return false;
    m_initialized = true;

    m_minScore = settings->value(QStringLiteral("detect/minScore"), 0.3).toDouble();
    m_stitchEnabled = settings->value(QStringLiteral("detect/stitchEnabled"), true).toBool();
    m_uniformHeight = settings->value(QStringLiteral("detect/uniformHeight"), 0).toInt();
    m_dropBlank = settings->value(QStringLiteral("detect/dropBlank"), false).toBool();
    m_rotate90 = settings->value(QStringLiteral("detect/rotate90"), true).toBool();
    // 旋转方向：left（默认，逆时针 90°）= 拼接长条的顶端转到左侧
    m_rotateLeft = settings->value(QStringLiteral("detect/rotateLeft"), true).toBool();
    m_framesPerStitch = qMax(1, settings->value(QStringLiteral("detect/framesPerStitch"), 4).toInt());
    return true;
}

bool DetectionController::loadSolution(const QString &path, QString *error)
{
    if (!inWorker()) {
        bool ok = false;
        QString err;
        QMetaObject::invokeMethod(
            this, [this, &path, &ok, &err]() { ok = loadSolutionImpl(path, &err); },
            Qt::BlockingQueuedConnection);
        if (error) *error = err;
        return ok;
    }
    return loadSolutionImpl(path, error);
}

bool DetectionController::loadSolutionImpl(const QString &path, QString *error)
{
    if (!initializeImpl(error))
        return false;
    if (!m_engine->loadSolution(path, QString(), error))
        return false;

    // 模型由流程内的「DL目标检测」模块加载（流程层实现）。
    // 方案里保存的是建模机上的绝对路径，换机器会失效；这里按以下优先级给出可用路径：
    //   1) SunSun.ini 的 detect/modelPath（显式指定，用于换模型/调试）
    //   2) exe 同目录 data/1/<方案内模型文件名>（随包分发，绿色部署）
    //   3) 方案内原路径（本机建模环境）
    QSettings *settings = appSettings();
    const QString explicitModel = resolveAgainstAppDir(
        settings->value(QStringLiteral("detect/modelPath")).toString());
    const QString solutionModel = m_engine->detectModelPath();
    const QString bundledModel = QCoreApplication::applicationDirPath()
        + QStringLiteral("/data/1/") + QFileInfo(solutionModel).fileName();

    QString applied;
    if (!explicitModel.isEmpty() && QFile::exists(explicitModel)) {
        applied = explicitModel;
    } else if (QFile::exists(bundledModel)) {
        applied = bundledModel;
    } else if (!solutionModel.isEmpty() && QFile::exists(resolveAgainstAppDir(solutionModel))) {
        applied = resolveAgainstAppDir(solutionModel);
    }
    if (!applied.isEmpty() && QDir::cleanPath(applied) != QDir::cleanPath(solutionModel))
        m_engine->setDetectModelPath(applied, nullptr);

    m_engine->setDetectMinScore(m_minScore, nullptr);
    // 系统配置里保存过视觉参数时，加载完方案就把界面值写回模块；
    // 没保存过时反过来把方案里的真实值缓存到配置，让配置页显示的就是实际生效值。
    if (cfg::visionSynced()) {
        QStringList applied;
        QStringList missing;
        m_engine->applyVisionParams(cfg::visionParams(), &applied, &missing);
        if (!applied.isEmpty())
            emit logMessage(QStringLiteral("已应用系统配置的视觉参数：%1")
                                .arg(applied.join(QStringLiteral("，"))), 0);
        if (!missing.isEmpty())
            emit logMessage(QStringLiteral("方案中缺少模块，未应用：%1")
                                .arg(missing.join(QStringLiteral("，"))), 1);
    } else {
        VisionParams current;
        QStringList missing;
        if (m_engine->readVisionParams(&current, &missing))
            cfg::cacheVisionParams(current);
    }
    emit logMessage(QStringLiteral("方案加载完成：%1（流程 %2 个模块，DL 模型：%3）")
                        .arg(QFileInfo(path).fileName())
                        .arg(m_engine->moduleSummary().size())
                        .arg(m_engine->detectModelPath()), 0);
    cacheModelPath(m_engine->detectModelPath());
    cacheReady(m_engine->isLoaded());
    return true;
}

// 就绪状态走缓存：主线程要频繁判断（按钮可用性、触发前校验），
// 不能每次都阻塞转发到检测线程
bool DetectionController::isReady() const
{
    QMutexLocker locker(&m_metaMutex);
    return m_readyCache;
}

void DetectionController::setMinScore(double score)
{
    m_minScore = score;
    if (!inWorker()) {
        QMetaObject::invokeMethod(
            this,
            [this, score]() {
                if (m_engine)
                    m_engine->setDetectMinScore(score, nullptr);
            },
            Qt::BlockingQueuedConnection);
        return;
    }
    if (m_engine)
        m_engine->setDetectMinScore(score, nullptr);
}

// ---------------------------------------------------------------------------
// 运行期切换模型：系统配置「方案 → 模型文件」选定后立即写入当前方案，
// 下一次检测即按新模型执行（无需重启程序/重新载入方案）。
// ---------------------------------------------------------------------------
bool DetectionController::applyModelPath(const QString &path, QString *error)
{
    if (!inWorker()) {
        bool ok = false;
        QString err;
        QMetaObject::invokeMethod(
            this, [this, &path, &ok, &err]() { ok = applyModelPath(path, &err); },
            Qt::BlockingQueuedConnection);
        if (error) *error = err;
        return ok;
    }

    auto fail = [&](const QString &message) {
        if (error) *error = message;
        emit logMessage(message, 1);
        return false;
    };

    if (!m_engine || !m_engine->isLoaded())
        return fail(QStringLiteral("模型未切换：VM 方案尚未加载"));

    const QString raw = path.trimmed();
    if (raw.isEmpty()) {
        emit logMessage(QStringLiteral("模型文件已清空：继续使用方案内置模型"), 0);
        return true;
    }

    const QString abs = resolveAgainstAppDir(raw);
    if (!QFile::exists(abs))
        return fail(QStringLiteral("模型文件不存在：%1").arg(abs));

    QString engineError;
    if (!m_engine->setDetectModelPath(abs, &engineError))
        return fail(QStringLiteral("模型切换失败：%1").arg(
            engineError.isEmpty() ? QStringLiteral("方案中没有 DL目标检测模块") : engineError));

    emit logMessage(QStringLiteral("已切换缺陷检测模型：%1（下次检测生效）")
                        .arg(QFileInfo(abs).fileName()), 0);
    cacheModelPath(m_engine->detectModelPath());
    return true;
}

QString DetectionController::modelPath() const
{
    QMutexLocker locker(&m_metaMutex);
    return m_modelPathCache;
}

// 系统配置「方案」页 → 方案内模块参数（矩形检测 / 图像滤波 / 图像二值化）
bool DetectionController::applyVisionParams(const VisionParams &params, QStringList *applied,
                                           QStringList *missing)
{
    if (!inWorker()) {
        bool ok = false;
        QStringList okList;
        QStringList failList;
        QMetaObject::invokeMethod(
            this,
            [this, &params, &ok, &okList, &failList]() {
                ok = applyVisionParams(params, &okList, &failList);
            },
            Qt::BlockingQueuedConnection);
        if (applied) *applied = okList;
        if (missing) *missing = failList;
        return ok;
    }

    if (!m_engine || !m_engine->isLoaded()) {
        if (missing) *missing << QStringLiteral("VM 方案未加载");
        return false;
    }
    QStringList ok;
    QStringList fail;
    const bool any = m_engine->applyVisionParams(params, &ok, &fail);
    if (applied) *applied = ok;
    if (missing) *missing = fail;
    if (!ok.isEmpty())
        emit logMessage(QStringLiteral("视觉参数已写入方案：%1").arg(ok.join(QStringLiteral("，"))), 0);
    if (!fail.isEmpty())
        emit logMessage(QStringLiteral("以下参数未生效（方案中没有对应模块）：%1")
                            .arg(fail.join(QStringLiteral("，"))), 1);
    return any;
}

bool DetectionController::readVisionParams(VisionParams *out, QStringList *missing)
{
    if (!inWorker()) {
        bool ok = false;
        VisionParams got;
        QStringList failList;
        QMetaObject::invokeMethod(
            this,
            [this, &ok, &got, &failList]() { ok = readVisionParams(&got, &failList); },
            Qt::BlockingQueuedConnection);
        if (out) *out = got;
        if (missing) *missing = failList;
        return ok;
    }

    if (!m_engine || !m_engine->isLoaded()) {
        if (missing) *missing << QStringLiteral("VM 方案未加载");
        return false;
    }
    return m_engine->readVisionParams(out, missing);
}

// ---------------------------------------------------------------------------
// 异步检测：主线程只投递，SDK 全流程在检测线程里跑
// ---------------------------------------------------------------------------
int DetectionController::runAsync(const QStringList &imagePaths, const QString &trigger)
{
    const int id = ++m_requestSeq;
    m_cancelRequested.store(false, std::memory_order_release);
    m_busy.store(true, std::memory_order_release);
    emit busyChanged(true);

    QMetaObject::invokeMethod(
        this,
        [this, id, imagePaths, trigger]() {
            RunResult result = runOnce(imagePaths, trigger);
            m_busy.store(false, std::memory_order_release);
            emit busyChanged(false);
            emit runFinished(id, result);
        },
        Qt::QueuedConnection);
    return id;
}

void DetectionController::cancelAsync()
{
    m_cancelRequested.store(true, std::memory_order_release);
}

void DetectionController::releaseEngine()
{
    if (!inWorker()) {
        QMetaObject::invokeMethod(this, [this]() { shutdownInWorker(); },
                                  Qt::BlockingQueuedConnection);
        return;
    }
    shutdownInWorker();
}

void DetectionController::shutdownInWorker()
{
    if (m_workerShutdownDone)
        return;
    if (m_engine) {
        m_engine->shutdown();
        delete m_engine;
        m_engine = nullptr;
    }
    m_initialized = false;
    cacheReady(false);
    m_workerShutdownDone = true;
}

// ---------------------------------------------------------------------------
// 拼接：复用 VisionStitch 的 loadFrames + stitchQt。X 方向焊带位置贯通，
// 按文件名时间戳首尾相接（step=0），对齐高度后直接纵向拼接。
// ---------------------------------------------------------------------------
bool DetectionController::stitchFrames(const QStringList &paths, QImage *out,
                                        QStringList *usedPaths, QString *error,
                                        QVector<QImage> *framesOut)
{
    if (paths.isEmpty()) {
        if (error) *error = QStringLiteral("没有可拼接的图像");
        return false;
    }

    QList<QImage> frames;
    QList<FrameMeta> metas;
    QString err;

    if (paths.size() == 1) {
        QImageReader reader(paths.first());
        reader.setAllocationLimit(0);
        reader.setDecideFormatFromContent(true);
        QImage img = reader.read();
        if (img.isNull()) {
            if (error) *error = reader.errorString();
            return false;
        }
        frames << img.convertToFormat(QImage::Format_Grayscale8);
        FrameMeta m;
        m.file = QFileInfo(paths.first()).fileName();
        m.origWidth = img.width();
        m.origHeight = img.height();
        m.usedHeight = img.height();
        metas << m;
    } else {
        // 先把本批帧读出来（解码互相独立，可并行），再统一高度后拼接。
        // 目标高度：配置 >0 时按配置裁切；=0 时取本批最大高度（自适应不同相机/ROI）。
        QVector<QImage> decoded(paths.size());
        QVector<int> origH(paths.size(), 0);
        QVector<int> origW(paths.size(), 0);
        QVector<bool> okFlag(paths.size(), false);

        // 解码是纯 CPU 的正交工作，多线程分摊（大图单帧解码就要几十毫秒）
        const int workers = qBound(1, QThread::idealThreadCount(), 8);
        QVector<int> todo;
        for (int i = 0; i < paths.size(); ++i)
            todo << i;
        std::atomic<int> cursor{0};
        auto decodeWorker = [&]() {
            for (;;) {
                const int i = cursor.fetch_add(1);
                if (i >= todo.size())
                    return;
                const int idx = todo[i];
                QImageReader reader(paths.at(idx));
                reader.setAllocationLimit(0);
                reader.setDecideFormatFromContent(true);
                QImage img = reader.read();
                if (img.isNull())
                    continue;
                decoded[idx] = img.convertToFormat(QImage::Format_Grayscale8);
                origW[idx] = img.width();
                origH[idx] = img.height();
                okFlag[idx] = true;
            }
        };
        QVector<QThread *> pool;
        for (int t = 0; t < workers && t < todo.size(); ++t) {
            auto *th = QThread::create(decodeWorker);
            pool << th;
            th->start();
        }
        for (QThread *th : pool) {
            th->wait();
            delete th;
        }

        int targetH = m_uniformHeight;
        if (targetH <= 0) {
            for (int i = 0; i < decoded.size(); ++i)
                if (okFlag[i])
                    targetH = qMax(targetH, decoded[i].height());
        }

        for (int i = 0; i < decoded.size(); ++i) {
            if (!okFlag[i])
                continue;
            QImage g = decoded[i];
            if (m_uniformHeight > 0 && g.height() != targetH) {
                QImage dst(g.width(), targetH, QImage::Format_Grayscale8);
                dst.fill(0);
                if (g.height() > targetH) {
                    const int top = (g.height() - targetH) / 2;
                    for (int y = 0; y < targetH; ++y)
                        memcpy(dst.scanLine(y), g.constScanLine(top + y), g.width());
                } else {
                    // 自动高度下不会走到这里；显式配置时才补黑边对齐
                    const int top = (targetH - g.height()) / 2;
                    for (int y = 0; y < g.height(); ++y)
                        memcpy(dst.scanLine(top + y), g.constScanLine(y), g.width());
                }
                g = dst;
            }
            FrameMeta m;
            m.file = QFileInfo(paths.at(i)).fileName();
            m.origWidth = origW[i];
            m.origHeight = origH[i];
            m.usedHeight = g.height();
            frames << g;
            metas << m;
        }
    }

    if (frames.isEmpty()) {
        if (error) *error = QStringLiteral("所有图像解码失败");
        return false;
    }

    if (usedPaths) {
        usedPaths->clear();
        for (const FrameMeta &m : metas)
            usedPaths->append(m.file);
    }

    if (framesOut)
        *framesOut = frames;

    if (!Stitcher::stitchQt(frames, 0, out, &err)) {
        if (error) *error = err;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 缺陷类别映射与优先级
// 优先级（PDF）：破片 > 焊带缺失 > 焊带滑移（前/后溜）> 焊带偏移
// 模型标签里的「（前）/（后）」等后缀统一归并到四类，见 defectnames.h
// ---------------------------------------------------------------------------
QString DetectionController::mapLabelToDefect(const QString &labelName) const
{
    return canonicalDefectName(labelName);
}

int DetectionController::defectPriority(const QString &defect) const
{
    if (defect == QStringLiteral("破片")) return 4;
    if (defect == QStringLiteral("焊带缺失")) return 3;
    if (defect == QStringLiteral("焊带滑移")) return 2;
    if (defect == QStringLiteral("焊带偏移")) return 1;
    return 0;
}

QString DetectionController::saveDirAbs(const QString &sub) const
{
    if (sub.isEmpty())
        return QDir::cleanPath(m_resRoot);
    if (QFileInfo(sub).isAbsolute())
        return QDir::cleanPath(sub);
    return QDir::cleanPath(m_resRoot + QLatin1Char('/') + sub);
}

DetectionController::RunResult DetectionController::runOnce(
    const QStringList &imagePaths, const QString &trigger)
{
    RunResult result;
    QElapsedTimer timer;
    timer.start();

    if (!isReady()) {
        result.error = QStringLiteral("VM 方案未加载");
        return result;
    }

    // 1. 分批：每 detect/framesPerStitch（默认 4）帧拼成一片，逐片送检；
    //    关闭拼接或只有 1 帧时按单片处理。
    //    帧数除不尽时按「均衡分配」而不是「4+1」：5 帧 → 3+2。
    //    过短的单帧片（如 1 帧）在高分辨率模型上容易报 0xE0000510，均衡切分可避开。
    QVector<QStringList> batches;
    if (!m_stitchEnabled || imagePaths.size() <= 1) {
        batches << QStringList{imagePaths.value(0)};
    } else {
        const int per = qMax(1, m_framesPerStitch);
        const int n = imagePaths.size();
        const int pieces = qMax(1, (n + per - 1) / per);
        const int base = n / pieces;
        const int rem = n % pieces;
        int offset = 0;
        for (int i = 0; i < pieces; ++i) {
            const int take = base + (i < rem ? 1 : 0);
            batches << imagePaths.mid(offset, take);
            offset += take;
        }
    }
    emit logMessage(QStringLiteral("分批拼接：每 %1 帧拼一片，共 %2 帧 → %3 片")
                        .arg(qMax(1, m_framesPerStitch))
                        .arg(imagePaths.size())
                        .arg(batches.size()), 0);

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss_zzz"));
    QDir().mkpath(m_resRoot + QStringLiteral("/拼接"));

    // 每个序列用各自的临时文件名：复用同一个路径时，VM 可能按路径缓存上一片的图
    QString tmpKey = stamp;

    // 每次 Run 都要重新送图：SDK 模式下图像数据只在当次执行有效
    // feed: 0=流程自己从图像源取图 1=给流程入口「矩形检测」送图 2=直接给 DL 模块送图
    auto runFlow = [&](const QImage &image, int feed, bool reuseTmp,
                       FrameResult *out, QString *why) -> bool {
        const QString tmp = QDir::tempPath() + QStringLiteral("/sunsun_full_")
            + tmpKey + (reuseTmp ? QStringLiteral(".bmp") : QStringLiteral("_f.bmp"));
        image.save(tmp, "BMP");
        if (!m_engine->useLocalImage(tmp, why)) {
            QFile::remove(tmp);
            return false;
        }
        if (feed == 1) {
            m_engine->clearDetectInputFrame();
            m_engine->setFlowInputFrame(image, nullptr);
        } else if (feed == 2) {
            m_engine->clearFlowInputFrame();
            m_engine->setDetectInputFrame(image, nullptr);
        } else if (feed == 3) {
            // 流程供图，只补 DL 的整图 ROI
            m_engine->clearFlowInputFrame();
            m_engine->clearDetectInputFrame();
            m_engine->setDetectRoi(image.size(), nullptr);
        } else {
            m_engine->clearFlowInputFrame();
            m_engine->clearDetectInputFrame();
            m_engine->clearDetectRoi();
        }
        const bool ran = m_engine->runOnce(trigger, *out, why);
        QFile::remove(tmp);
        return ran;
    };

    QVector<DetectionController::PieceResult> pieces;
    QStringList usedNames;
    int failedBatches = 0;

    // 2. 逐片：拼接 → 旋转 90° 送检 → 缺陷框反算回本片坐标
    for (int bi = 0; bi < batches.size(); ++bi) {
        // 用户点了「停止检测」：不再开新片，已完成的片照常返回给界面
        if (m_cancelRequested.load(std::memory_order_acquire)) {
            result.cancelled = true;
            emit logMessage(QStringLiteral("检测已停止：完成 %1/%2 片，未开始的不再送检")
                                .arg(bi).arg(batches.size()), 1);
            break;
        }
        const QStringList &sub = batches.at(bi);
        // 序列号从 1 开始：一次拼接 = 一条独立结果，不再合并成一张大图
        const QString batchTag = QStringLiteral("序列 %1/%2（%3 帧）")
                                     .arg(bi + 1).arg(batches.size()).arg(sub.size());
        tmpKey = stamp + QStringLiteral("_s%1").arg(bi + 1);

        QImage piece;
        if (m_stitchEnabled && sub.size() > 1) {
            QStringList subNames;
            QString stitchErr;
            if (!stitchFrames(sub, &piece, &subNames, &stitchErr)) {
                emit logMessage(batchTag + QStringLiteral("拼接失败，跳过：%1").arg(stitchErr), 1);
                continue;
            }
            usedNames += subNames;
        } else {
            QImageReader reader(sub.value(0));
            reader.setAllocationLimit(0);
            reader.setDecideFormatFromContent(true);
            piece = reader.read();
            if (piece.isNull()) {
                emit logMessage(batchTag + QStringLiteral("读取失败，跳过：%1")
                                                  .arg(reader.errorString()), 1);
                continue;
            }
            usedNames << QFileInfo(sub.value(0)).fileName();
        }

        // 拼接结果是竖拍长条；.sol 的 ROI 口径与模型训练口径都是「横向长条」，
        // 所以拼接完成后立即左旋 90° 变成横向大图：
        //   · 送检用的就是这张横向图（不再额外旋转）
        //   · 展示、缺陷小图、历史详情、落盘也全部用这张横向图
        //   · 缺陷框本身就在横向图坐标系里，无需再反算
        QImage modelImage = piece;
        if (m_rotate90) {
            QTransform rot;
            rot.rotate(m_rotateLeft ? -90 : 90);
            const QRectF bounds = rot.mapRect(QRectF(piece.rect()));
            const QTransform toLandscape =
                rot * QTransform::fromTranslate(-bounds.x(), -bounds.y());
            modelImage = piece.transformed(toLandscape);
        }
        emit logMessage(QStringLiteral("%1拼接完成 %2×%3 → %4 %5×%6")
                            .arg(batchTag)
                            .arg(piece.width()).arg(piece.height())
                            .arg(m_rotate90 ? (m_rotateLeft ? QStringLiteral("左旋 90°")
                                                            : QStringLiteral("右旋 90°"))
                                            : QStringLiteral("不旋转"))
                            .arg(modelImage.width()).arg(modelImage.height()), 0);

        QVector<DetectionBox> allDefects;
        const qint64 batchStart = timer.elapsed();
        bool batchUnreliable = false;
        QString issue;

        // 依次尝试三条取数路径，前一条拿不到可信结果才降级：
        //   3 = 流程照跑（图像源供图），DL 改用整图 ROI
        //   0 = 方案原样流程（矩形检测给 DL 的 ROI）
        //   2 = 直送 DL 模块（整图 ROI），仍由方案模型推理
        //
        // 首选 3 而不是方案原样的原因：这批长条图上「矩形检测1」经常只框住一段，
        // 交给 DL 的 ROI 会把两侧缺陷裁掉（同一组图 3 帧片按原样 0 缺陷、整图 ROI
        // 检出 2 个），个别片还会直接报 0xe0000511「上游未给出 ROI」。
        // 整图 ROI 才和模型训练口径一致，且流程的前处理（滤波/二值化）照常生效。
        // 降级只针对当前这一片，不能记成方案级开关，否则后面的片会绕开流程。
        FrameResult frame;
        QString why;
        bool got = false;

        if (runFlow(modelImage, 3, true, &frame, &why) && frame.moduleErrors.isEmpty()) {
            got = true;
        } else {
            issue = why.isEmpty() ? frame.moduleErrors.join(QStringLiteral("；")) : why;

            FrameResult plainFrame;
            QString plainWhy;
            if (runFlow(modelImage, 0, true, &plainFrame, &plainWhy)
                && plainFrame.moduleErrors.isEmpty()) {
                frame = plainFrame;
                got = true;
                emit logMessage(batchTag + QStringLiteral("整图 ROI 未通过，已按方案原样流程重跑，结果可用"),
                                1);
            } else {
                if (issue.isEmpty())
                    issue = plainWhy.isEmpty() ? plainFrame.moduleErrors.join(QStringLiteral("；"))
                                               : plainWhy;

                FrameResult directFrame;
                QString directWhy;
                if (runFlow(modelImage, 2, true, &directFrame, &directWhy)
                    && directFrame.moduleErrors.isEmpty()) {
                    frame = directFrame;
                    got = true;
                    emit logMessage(batchTag + QStringLiteral("流程仍无法给出结果，已直送 DL 模块，结果可用"),
                                    1);
                } else if (issue.isEmpty()) {
                    issue = directWhy.isEmpty()
                                ? directFrame.moduleErrors.join(QStringLiteral("；")) : directWhy;
                }
            }
        }

        if (got) {
            allDefects = frame.detections;
            QStringList detail;
            for (const DetectionBox &d : frame.detections) {
                detail << QStringLiteral("%1 %2%").arg(d.labelName)
                              .arg(d.confidence * 100.0, 0, 'f', 1);
            }
            emit logMessage(
                QStringLiteral("%1检测完成：%2 个缺陷框%3，耗时 %4 ms")
                    .arg(batchTag)
                    .arg(frame.detections.size())
                    .arg(detail.isEmpty() ? QString()
                                          : QStringLiteral("（") + detail.join(QStringLiteral("，")) + QStringLiteral("）"))
                    .arg(frame.elapsedMs, 0, 'f', 1), 0);
        } else {
            // 三条路径都拿不到结果：不能记成「无缺陷 OK」，也不能留成「NG 但缺陷为 0」
            allDefects.clear();
            batchUnreliable = true;
            ++failedBatches;
            if (issue.isEmpty())
                issue = QStringLiteral("流程模块执行失败");
            emit logMessage(batchTag + QStringLiteral("检测异常，本片结果不可信：%1").arg(issue), 2);
        }

        emit logMessage(QStringLiteral("%1耗时 %2 ms，缺陷 %3 个%4")
                            .arg(batchTag)
                            .arg(timer.elapsed() - batchStart)
                            .arg(allDefects.size())
                            .arg(batchUnreliable ? QStringLiteral("（检测异常，结果不可信）")
                                                 : QString()),
                        batchUnreliable ? 2 : (allDefects.isEmpty() ? 0 : 1));

        DetectionController::PieceResult pr;
        pr.index = bi + 1;
        pr.image = modelImage;
        // 上屏直接用原图：画布控件会按当前缩放自己取样（缩小时逐级降采样并缓存，
        // 放大/1:1 时只取可见区域），不再需要在这里预缩一份 —— 预缩到 6000 宽会让
        // 放大查看时只剩 40% 分辨率，现场反馈「拼接图很模糊」就是这个原因。
        pr.displayImage = modelImage;
        pr.defects = allDefects;
        pr.unreliable = batchUnreliable;
        pr.frames = sub.size();
        pr.issue = issue;
        pr.elapsedMs = timer.elapsed() - batchStart;
        pr.verdict = (allDefects.isEmpty() && !batchUnreliable)
                         ? QStringLiteral("OK") : QStringLiteral("NG");
        pieces << pr;
    }

    if (pieces.isEmpty()) {
        result.error = QStringLiteral("无可检测图像");
        return result;
    }

    // 3. 每个序列各自成条：不再把多片纵向拼成一张大图。
    //    序列内就是一片完整的横向图，展示/落盘/历史详情都用这一张。
    //    result.pieces 在落盘之后再赋值，否则拿不到各序列的拼接图路径。
    result.batches = pieces.size();
    result.framesUsed = usedNames.size();
    result.failedBatches = failedBatches;

    // 兼容字段：整体结论取「任一片 NG 则 NG」，缺陷取合集，首片图像/路径给旧调用
    int allCount = 0;
    for (const DetectionController::PieceResult &pr : pieces) {
        result.defects += pr.defects;
        allCount += pr.defects.size();
    }
    result.stitchedImage = pieces.first().image;
    result.verdict = (allCount == 0 && failedBatches == 0)
                         ? QStringLiteral("OK") : QStringLiteral("NG");

    result.elapsedMs = timer.elapsed();

    // 4. 逐序列落盘：拼接图 + 结果图（按系统配置的存图开关/压缩比/目录）
    //    命名带 _s<序号>，同一轮的多个序列不会互相覆盖。
    const QString baseName = QFileInfo(imagePaths.value(0)).completeBaseName();
    const int originQuality = cfg::originQuality();
    for (DetectionController::PieceResult &pr : pieces) {
        // 文件名带轮次时间戳：同一批图片重跑不会互相覆盖
        const QString tag = QStringLiteral("%1_%2_s%3").arg(baseName, stamp).arg(pr.index);
        const QString pieceStitched = m_resRoot + QStringLiteral("/拼接/") + stamp
            + QStringLiteral("_s%1_stitched.jpg").arg(pr.index);
        if (pr.image.save(pieceStitched, "JPG", originQuality))
            pr.stitchedPath = pieceStitched;

        // 原图（拼接图）开关：OK 片看 saveOkOrigin，NG 片看 saveNgOrigin
        const bool isOk = (pr.verdict == QStringLiteral("OK"));
        if (pr.unreliable) {
            // 推理失败但没有缺陷框：不写 OK，单独归档待人工复核
            if (cfg::saveNgOrigin()) {
                const QString dir = saveDirAbs(cfg::ngOriginDir()) + QStringLiteral("/检测异常");
                QDir().mkpath(dir);
                pr.image.save(dir + QLatin1Char('/') + tag + QStringLiteral("_检测异常.jpg"),
                              "JPG", originQuality);
            }
        } else if (isOk) {
            if (cfg::saveOkOrigin()) {
                const QString dir = saveDirAbs(cfg::okOriginDir());
                QDir().mkpath(dir);
                pr.image.save(dir + QLatin1Char('/') + tag + QStringLiteral("_OK.jpg"),
                              "JPG", originQuality);
            }
        } else if (cfg::saveNgOrigin()) {
            // 按缺陷类别分目录（同一片有多个缺陷时各类别目录各存一张）
            for (const DetectionBox &d : pr.defects) {
                const QString defect = mapLabelToDefect(d.labelName);
                const QString dir = saveDirAbs(cfg::ngOriginDir()) + QLatin1Char('/') + defect;
                QDir().mkpath(dir);
                const QString outPath = dir + QLatin1Char('/') + tag
                    + QLatin1Char('_') + defect + QStringLiteral(".jpg");
                if (!QFile::exists(outPath))
                    pr.image.save(outPath, "JPG", originQuality);
            }
        }

        // 渲染图：把缺陷框画到拼接图上，单独存一份（历史/复盘看框位）
        const bool wantRender = isOk ? cfg::saveOkRender() : cfg::saveNgRender();
        if (wantRender) {
            const QImage rendered = renderPiece(pr.image, pr.defects, pr.index);
            if (!rendered.isNull()) {
                const QString dir = saveDirAbs(isOk ? cfg::okRenderDir() : cfg::ngRenderDir());
                QDir().mkpath(dir);
                rendered.save(dir + QLatin1Char('/') + tag
                                  + (isOk ? QStringLiteral("_OK_渲染.jpg")
                                          : QStringLiteral("_NG_渲染.jpg")),
                              "JPG", cfg::renderQuality());
            }
        }
    }

    if (!pieces.isEmpty())
        result.stitchedPath = pieces.first().stitchedPath;

    // 落盘完成后再交出逐序列结果（含各自的拼接图路径）
    result.pieces = pieces;

    result.ok = true;
    return result;
}
