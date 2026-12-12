#include "maininterface.h"
#include "appsettings.h"
#include "defectnames.h"
#include "detectioncontroller.h"
#include "dialogs.h"
#include "historystore.h"
#include "imagebrowser.h"
#include "vmtypes.h"
#include "widgets.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStyle>
#include <QTabBar>
#include <QTableWidget>
#include <QTextStream>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

// 缺陷列表的行高/最少可见行数：按设计稿取 28 px 一条、整块斑马纹铺满面板
constexpr int kDefectRowHeight = 28;
constexpr int kDefectFillRows = 60;

QWidget *verticalDivider()
{
    auto *w = new QWidget;
    w->setObjectName("statDivider");
    w->setFixedWidth(1);
    return w;
}

} // namespace

// 缺陷标签 → 统一四类名（「焊带偏移（前）/（后）」归为焊带偏移，见 defectnames.h）
static QString defectDisplayName(const QString &label)
{
    return canonicalDefectName(label);
}

MainInterface::MainInterface(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("mainInterface");

    // 左列灰带与右列内容都贴边（与 UI 稿一致），只在顶部留 5px、两列之间留 8px
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 5, 0, 0);
    root->setSpacing(4);

    auto *body = new QHBoxLayout;
    body->setSpacing(8);
    body->addWidget(buildLeftPanel(), 44);
    body->addWidget(buildRightPanel(), 56);
    root->addLayout(body, 1);
    root->addWidget(buildLogPanel());

    m_clock = new QTimer(this);
    m_clock->setInterval(1000);
    connect(m_clock, &QTimer::timeout, this, [this]() { ++m_seconds; });

    updateModeUi();
}

QWidget *MainInterface::buildLeftPanel()
{
    auto *panel = new QWidget;
    panel->setObjectName("panel");

    // 左列结构（对照进阶版 UI 稿）：
    //   模式行(33) / [本地图像：标题 42 + 缩略图 81 + 指示条 16，仅离线模式] /
    //   拼接大图(22) / 深色画布
    auto *v = new QVBoxLayout(panel);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // 第一行：模式 + 相机切换
    auto *headBand = new QWidget(panel);
    headBand->setFixedHeight(33);

    auto *head = new QHBoxLayout(headBand);
    head->setContentsMargins(18, 0, 12, 0);
    head->setSpacing(8);

    m_modeCombo = new QComboBox(headBand);
    m_modeCombo->setObjectName("modeCombo");
    m_modeCombo->addItems({QStringLiteral("在线模式"), QStringLiteral("离线模式")});
    m_modeCombo->setFixedSize(110, 24);

    // 下拉箭头：QComboBox 的 ::down-arrow 无法用纯 QSS 画三角，用角标叠加
    auto *comboArrow = new QLabel(QStringLiteral("▾"), m_modeCombo);
    comboArrow->setObjectName("comboArrow");
    comboArrow->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    comboArrow->setGeometry(110 - 18, 0, 14, 24);
    comboArrow->setAlignment(Qt::AlignCenter);

    m_cameraTabs = new QTabBar(headBand);
    m_cameraTabs->setObjectName("cameraTabs");
    m_cameraTabs->addTab(QStringLiteral("相机1"));
    m_cameraTabs->addTab(QStringLiteral("相机2"));
    m_cameraTabs->setDrawBase(false);
    m_cameraTabs->setFixedSize(160, 32);
    m_cameraTabs->setExpanding(false);
    m_cameraTabs->setUsesScrollButtons(false);
    // 相机页签：切换拼接大图；离线模式下同时切到该相机的本地图像列表
    // （设计稿：不同相机下需单独导入对应图像，最多两台相机）
    connect(m_cameraTabs, &QTabBar::currentChanged, this, [this](int index) {
        const int cam = qBound(0, index, 1);
        if (m_browser)
            m_browser->setCamera(cam);
        showCameraView(cam);
    });

    head->addWidget(m_modeCombo);
    // 模式与相机之间的竖分隔
    auto *modeSep = new QWidget(headBand);
    modeSep->setObjectName("bandSep");
    modeSep->setFixedSize(1, 18);
    head->addWidget(modeSep);
    head->addWidget(m_cameraTabs);
    head->addStretch();

    // 图像源状态标记 + 重连按钮：只保留 UI 稿的布局占位。
    // 图像源模块（原 VisionMaster SetImage 桥接）已移除，逻辑由后续自有实现接管：
    //   m_vmBadge->setText(...) / setProperty("state", "ok") 即可点亮，
    //   ↻ 按钮的 clicked 信号留给新的图像源实现去连接。
    m_vmBadge = new QLabel(headBand);
    m_vmBadge->setObjectName("vmBadge");
    m_vmBadge->setProperty("state", QStringLiteral("off"));
    m_vmBadge->setText(QStringLiteral("图像源：未连接"));
    m_vmBadge->setToolTip(QStringLiteral("图像源模块的接入状态（当前未接入）"));

    m_vmReloadButton = new QToolButton(headBand);
    m_vmReloadButton->setObjectName("canvasToolButton");
    m_vmReloadButton->setText(QStringLiteral("↻"));
    m_vmReloadButton->setFixedSize(22, 22);
    m_vmReloadButton->setCursor(Qt::PointingHandCursor);
    m_vmReloadButton->setToolTip(QStringLiteral("重新加载图像源（待接入）"));

    head->addWidget(m_vmBadge);
    head->addWidget(m_vmReloadButton);
    v->addWidget(headBand);

    // 第二行：本地图像（导入/导出 + 上一张/下一张 + 缩略图）；仅离线模式出现
    m_browser = new LocalImageBrowser(panel);
    v->addWidget(m_browser);

    // 第三行：拼接大图标题 + 画布工具（与左列同色的灰带）
    auto *toolsBand = new QWidget(panel);
    toolsBand->setObjectName("canvasBand");
    toolsBand->setFixedHeight(28);

    auto *tools = new QHBoxLayout(toolsBand);
    tools->setContentsMargins(18, 0, 10, 0);
    tools->setSpacing(0);
    auto *caption = new QLabel(QStringLiteral("拼接大图"), toolsBand);
    caption->setObjectName("sectionCaption");
    tools->addWidget(caption);

    // 序列导航：一次拼接 = 一个序列（4 帧拼一片），多序列时可左右切换查看
    tools->addSpacing(12);
    auto makeSeqBtn = [&](const QString &text, const QString &tip) {
        auto *btn = new QToolButton(toolsBand);
        btn->setObjectName("canvasToolButton");
        btn->setText(text);
        btn->setFixedSize(22, 22);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(tip);
        tools->addWidget(btn);
        return btn;
    };
    m_seqPrev = makeSeqBtn(QStringLiteral("‹"), QStringLiteral("上一个序列"));
    // 序列选择器：一次拼接 = 一个序列。下拉列出本次检测的全部序列，
    // 条目带判定与缺陷数（如「序列 2/4 · NG（2 缺陷）」），选中即切大图与右侧结果
    m_seqCombo = new QComboBox(toolsBand);
    m_seqCombo->setObjectName("canvasSeqCombo");
    m_seqCombo->setFixedSize(176, 22);
    m_seqCombo->setCursor(Qt::PointingHandCursor);
    m_seqCombo->setToolTip(QStringLiteral("选择要查看的序列（每 4 帧拼接一片 = 一个序列）"));
    m_seqCombo->addItem(QStringLiteral("序列 --"));
    m_seqCombo->setEnabled(false);
    tools->addWidget(m_seqCombo);
    // 下拉箭头：与模式下拉一致，用角标叠加（QSS 无法画三角）
    auto *seqArrow = new QLabel(QStringLiteral("▾"), m_seqCombo);
    seqArrow->setObjectName("comboArrow");
    seqArrow->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    seqArrow->setGeometry(176 - 18, 0, 14, 22);
    seqArrow->setAlignment(Qt::AlignCenter);
    m_seqNext = makeSeqBtn(QStringLiteral("›"), QStringLiteral("下一个序列"));

    connect(m_seqPrev, &QToolButton::clicked, this, [this]() { stepSequence(-1); });
    connect(m_seqNext, &QToolButton::clicked, this, [this]() { stepSequence(1); });
    // 下拉选中 → 切到该序列：左侧换拼接大图，右侧换该片的缺陷列表/类别/小图
    connect(m_seqCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                if (m_seqSyncing || index < 0)
                    return;
                const int cam = qBound(0, m_cameraTabs ? m_cameraTabs->currentIndex() : 0, 1);
                if (m_camViews[cam].cur == index)
                    return;
                applySequence(cam, index);
            });
    m_seqPrev->setEnabled(false);
    m_seqNext->setEnabled(false);

    tools->addStretch();

    // 设计稿「组合 1670」：画布工具直接用图片资源（放大 / 缩小 / 1:1 / 适应），不再自绘
    auto addCanvasTool = [&](const QString &resName, const QString &tip) {
        auto *btn = new QToolButton(toolsBand);
        btn->setObjectName("canvasToolButton");
        btn->setIcon(uiIcon(resName));
        btn->setIconSize(QSize(28, 28));
        btn->setFixedSize(28, 28);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(tip);
        tools->addWidget(btn);
        return btn;
    };

    auto *canvas = new CanvasWidget(panel);
    canvas->setGridVisible(false);
    m_canvas = canvas;
    canvas->setToolTip(QStringLiteral("滚轮缩放 · 左键拖动平移 · 单击缺陷框定位 · 双击复位 · hover 看坐标"));
    // 点击缺陷框 → 定位缺陷表行与缺陷小图
    connect(canvas, &CanvasWidget::imageClicked, this, &MainInterface::onCanvasClicked);

    connect(addCanvasTool(QStringLiteral("canvas_zoom_in.png"), QStringLiteral("放大（滚轮）")),
            &QToolButton::clicked, canvas, &CanvasWidget::zoomIn);
    connect(addCanvasTool(QStringLiteral("canvas_zoom_out.png"), QStringLiteral("缩小（滚轮）")),
            &QToolButton::clicked, canvas, &CanvasWidget::zoomOut);
    connect(addCanvasTool(QStringLiteral("canvas_1_1.png"), QStringLiteral("恢复原分辨率（1:1）")),
            &QToolButton::clicked, canvas, &CanvasWidget::actualSize);
    connect(addCanvasTool(QStringLiteral("canvas_fit.png"), QStringLiteral("适应窗口")),
            &QToolButton::clicked, canvas, &CanvasWidget::fitToWindow);
    // 设计稿画布工具仅此四件套，不再额外挂「最大化」按钮

    v->addWidget(toolsBand);
    v->addWidget(m_canvas, 1);

    connect(m_browser, &LocalImageBrowser::currentChanged, this,
            &MainInterface::showCurrentImage);
    connect(m_browser, &LocalImageBrowser::notify, this,
            [this](const QString &message, const QString &level) {
                appendLog(message, level);
            });
    // 图像数量变化会影响「开始检测」可用态；清空后同时丢弃旧的检测结果
    connect(m_browser, &LocalImageBrowser::countChanged, this, [this](int) {
        if (m_browser->allEmpty()) {
            m_camViews[0] = CameraView();
            m_camViews[1] = CameraView();
            m_lastVerdict.clear();
            showCameraView(m_cameraTabs ? m_cameraTabs->currentIndex() : 0);
        }
        updateModeUi();
    });
    // 缩略图 hover 上的「查看」：打开放大查看浮层（支持左右切换）
    connect(m_browser, &LocalImageBrowser::previewRequested, this, [this]() {
        if (m_browser->isEmpty())
            return;
        ImagePreviewDialog dlg(m_browser, window());
        dlg.exec();
    });

    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainInterface::onRunModeChanged);

    return panel;
}

QWidget *MainInterface::buildRightPanel()
{
    auto *panel = new QWidget;
    panel->setObjectName("rightPanel");

    auto *v = new QVBoxLayout(panel);
    v->setContentsMargins(0, 0, 12, 0);
    v->setSpacing(8);

    // ---------- 统计栏 ----------
    auto *stats = new QWidget(panel);
    stats->setObjectName("statsBar");
    stats->setFixedHeight(96);

    auto *sh = new QHBoxLayout(stats);
    sh->setContentsMargins(0, 0, 0, 0);
    sh->setSpacing(0);

    m_statusCell = new StatCell(QStringLiteral("当前检测状态"), QStringLiteral("--"), stats);
    m_totalCell = new StatCell(QStringLiteral("检测总数"), QStringLiteral("0"), stats);
    m_okCell = new StatCell(QStringLiteral("OK总数"), QStringLiteral("0"), stats);
    m_yieldCell = new StatCell(QStringLiteral("OK良率"), QStringLiteral("0"), stats);
    m_ngCell = new StatCell(QStringLiteral("NG总数"), QStringLiteral("0"), stats);
    m_runtimeCell = new StatCell(QStringLiteral("耗时(ms)"), QStringLiteral("0"), stats);

    // 首格用渐隐底突出「当前检测状态」
    m_statusCell->setAccent(true);

    // 宽度比例对照 UI 稿：状态格最宽，运行时间格次宽
    const int stretches[] = {137, 100, 100, 100, 100, 182};
    StatCell *cells[] = {m_statusCell, m_totalCell, m_okCell,
                         m_yieldCell, m_ngCell, m_runtimeCell};
    for (int i = 0; i < 6; ++i) {
        sh->addWidget(cells[i], stretches[i]);
        sh->addWidget(verticalDivider());
    }

    auto *prodBtn = new QPushButton(stats);
    prodBtn->setObjectName("imgTrendBtn");
    prodBtn->setCursor(Qt::PointingHandCursor);
    prodBtn->setFixedSize(100, 32);
    prodBtn->setToolTip(QStringLiteral("生产走势"));
    connect(prodBtn, &QPushButton::clicked, this, &MainInterface::productionRequested);
    sh->addSpacing(12);
    sh->addWidget(prodBtn);
    sh->addSpacing(12);

    m_startButton = new StartButton(stats);
    m_startButton->setObjectName("startButton");
    m_startButton->setText(QStringLiteral("开始检测"));
    // 设计稿：140×116（1920 画板）→ 1600 窗口下 117×96，与状态卡等高
    m_startButton->setFixedSize(117, 96);
    m_startButton->setEnabled(false);
    connect(m_startButton, &QAbstractButton::clicked, this, [this]() {
        if (m_running) {
            requestStopDetection();
        } else {
            setRunning(true);
            performDetection();
        }
    });
    sh->addWidget(m_startButton);

    v->addWidget(stats);

    // ---------- 缺陷列表 ----------
    auto *listFrame = new QWidget(panel);
    listFrame->setObjectName("sectionFrame");
    auto *lv = new QVBoxLayout(listFrame);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);

    // 标题行（灰带）
    auto *listHead = new QWidget(listFrame);
    listHead->setObjectName("bandHeader");
    listHead->setFixedHeight(44);
    auto *lh = new QHBoxLayout(listHead);
    lh->setContentsMargins(14, 0, 14, 0);
    lh->setSpacing(0);

    m_defectCountLabel = new QLabel(listHead);
    m_defectCountLabel->setObjectName("sectionTitle");
    m_defectCountLabel->setTextFormat(Qt::RichText);
    m_defectCountLabel->setText(
        QStringLiteral("缺陷列表（<span style='color:#F76900'>0</span>）"));
    lh->addWidget(m_defectCountLabel);
    lh->addStretch();
    // 标题行右侧：当前看的是哪个序列、这一片的判定与缺陷类别数，
    // 让「切换到别的序列后列表为什么变了」在界面上有明确出处
    m_defectSeqLabel = new QLabel(listHead);
    m_defectSeqLabel->setObjectName("sectionInfo");
    m_defectSeqLabel->setTextFormat(Qt::RichText);
    m_defectSeqLabel->setText(QStringLiteral("序列 --"));
    lh->addWidget(m_defectSeqLabel);
    lv->addWidget(listHead);

    m_defectTable = new QTableWidget(0, 10, listFrame);
    m_defectTable->setObjectName("defectTable");
    m_defectTable->setHorizontalHeaderLabels({
        QStringLiteral("缺陷名"), QStringLiteral("相机"),
        QStringLiteral("像素X"), QStringLiteral("像素Y"),
        QStringLiteral("像素宽"), QStringLiteral("像素高"),
        QStringLiteral("物理X(mm)"), QStringLiteral("物理Y(mm)"),
        QStringLiteral("物理宽(mm)"), QStringLiteral("物理高(mm)")});
    // 与 UI 稿一致：不显示行号列，表体用空行占位撑出斑马纹
    // 行高/表头高按设计稿取 28（原 35 偏松，空表看着像一块板）
    m_defectTable->verticalHeader()->setVisible(false);
    m_defectTable->verticalHeader()->setDefaultSectionSize(kDefectRowHeight);
    m_defectTable->horizontalHeader()->setHighlightSections(false);
    m_defectTable->horizontalHeader()->setFixedHeight(kDefectRowHeight);
    // 设计稿：表头文字左对齐
    m_defectTable->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    // 10 列等分，避免 ResizeToContents 撑出横向滚动条把最后几列挤掉
    m_defectTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    // 设计稿：表头与偶数行同色（#30333B），只有列分隔竖线、无横线
    m_defectTable->horizontalHeader()->setStyleSheet(QStringLiteral(
        "QHeaderView::section {"
        " background-color: #30333B; color: #B5BBC8; border: none;"
        " border-right: 1px solid rgba(255, 255, 255, 5%);"
        " border-bottom: 1px solid #1E2228;"
        " padding: 0px 8px; font-size: 12px; font-weight: 700;"
        " font-family: \"Microsoft YaHei\"; text-align: left; }"));
    m_defectTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_defectTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_defectTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // 设计稿：灰黑交替条格，只有列分隔竖线（由 QSS 的 item 右边框实现），不要横线
    m_defectTable->setAlternatingRowColors(true);
    m_defectTable->setShowGrid(false);
    m_defectTable->setFocusPolicy(Qt::NoFocus);
    // 设计稿：行悬停为橙色高亮（#523926），保留鼠标跟踪
    m_defectTable->setMouseTracking(true);
    m_defectTable->viewport()->setMouseTracking(true);
    m_defectTable->viewport()->setAttribute(Qt::WA_Hover, true);

    // 空状态占位行：仅有斑马纹，不含数据。行列填满可视区，故隐藏竖向滚动条。
    // 行高压到 28 后单屏可见行数变多，占位行数同步加到 60（60×28≈1680 px，
    // 1920×1080 与 2.5K 全屏都够铺满，不会在底部露出单色底）
    fillDefectTablePlaceholder();
    m_defectTable->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    // 表格四周留白，与 UI 稿「表体嵌在面板内」的观感一致
    auto *tableWrap = new QWidget(listFrame);
    auto *twl = new QVBoxLayout(tableWrap);
    twl->setContentsMargins(14, 0, 14, 10);
    twl->setSpacing(0);
    twl->addWidget(m_defectTable);
    lv->addWidget(tableWrap, 1);

    v->addWidget(listFrame, 59);

    // ---------- 缺陷图像 ----------
    auto *imagesFrame = new QWidget(panel);
    imagesFrame->setObjectName("sectionFrame");
    auto *iv = new QVBoxLayout(imagesFrame);
    iv->setContentsMargins(0, 0, 0, 0);
    iv->setSpacing(0);

    // 设计稿：卡片直接贴面板，无分区标题带
    auto *cellsWrap = new QWidget(imagesFrame);
    auto *ch = new QHBoxLayout(cellsWrap);
    ch->setContentsMargins(14, 16, 14, 12);
    ch->setSpacing(8);
    for (int i = 0; i < 3; ++i) {
        auto *thumb = new DefectThumb(cellsWrap);
        thumb->setAutoExclusive(true);
        thumb->setCamera(QStringLiteral("CAM %1").arg(i == 1 ? 2 : 1));
        // 点缺陷小图 → 缺陷表对应行高亮 + 画布缺陷框选中（设计稿的双向联动）
        connect(thumb, &DefectThumb::clicked, this, [this, i]() {
            const int cam = m_cameraTabs ? m_cameraTabs->currentIndex() : 0;
            const int row = m_thumbOffset[qBound(0, cam, 1)] + i;
            if (row < m_defectTable->rowCount() && m_defectTable->item(row, 0)
                && !m_defectTable->item(row, 0)->text().isEmpty()) {
                m_defectTable->selectRow(row);
            }
            if (m_canvas)
                m_canvas->setActiveMarker(row);
        });
        // 左右滑动切换缺陷图片（触屏 / 鼠标拖拽均可）
        connect(thumb, &DefectThumb::swiped, this, &MainInterface::stepDefectThumb);
        m_thumbs.append(thumb);
        ch->addWidget(thumb, 1);
    }
    iv->addWidget(cellsWrap, 1);
    v->addWidget(imagesFrame, 41);

    // 点缺陷表行 → 缺陷小图对应块选中 + 画布缺陷框高亮
    connect(m_defectTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        // 提示行（本序列无缺陷 / 检测异常）是整行合并的说明文字，不是缺陷数据行
        if (m_defectTable->columnSpan(row, 0) > 1 || m_defectTable->columnSpan(row, 1) > 1)
            return;
        if (!m_defectTable->item(row, 0) || m_defectTable->item(row, 0)->text().isEmpty())
            return;
        const int cam = m_cameraTabs ? m_cameraTabs->currentIndex() : 0;
        int &off = m_thumbOffset[qBound(0, cam, 1)];
        // 点到的缺陷不在当前 3 格窗口内时，窗口跟着滑过去
        if (row < off)
            off = row;
        else if (row >= off + m_thumbs.size())
            off = row - m_thumbs.size() + 1;
        refreshDefectThumbs(cam);
        if (m_canvas)
            m_canvas->setActiveMarker(row);
    });

    return panel;
}

QWidget *MainInterface::buildLogPanel()
{
    auto *panel = new QWidget;
    panel->setObjectName("logPanel");

    auto *v = new QVBoxLayout(panel);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto *bar = new QWidget(panel);
    bar->setObjectName("logBar");
    bar->setFixedHeight(32);
    auto *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(0, 0, 10, 0);
    bh->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("日志信息"), bar);
    title->setObjectName("logTitle");

    m_logToggle = new QPushButton(QStringLiteral("▴"), bar);
    m_logToggle->setObjectName("logToggle");
    m_logToggle->setCheckable(true);
    m_logToggle->setFixedSize(22, 22);
    m_logToggle->setCursor(Qt::PointingHandCursor);

    bh->addSpacing(14);
    bh->addWidget(title);
    bh->addStretch();
    bh->addWidget(m_logToggle);

    m_logTable = new QTableWidget(0, 3, panel);
    m_logTable->setObjectName("logTable");
    m_logTable->setHorizontalHeaderLabels({QStringLiteral("时间"),
                                           QStringLiteral("内容"),
                                           QStringLiteral("级别 ▾")});
    m_logTable->verticalHeader()->setVisible(false);
    m_logTable->horizontalHeader()->setHighlightSections(false);
    m_logTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_logTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_logTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_logTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_logTable->setFixedHeight(148);
    m_logTable->setVisible(false);
    m_logTable->setFocusPolicy(Qt::NoFocus);

    v->addWidget(bar);
    v->addWidget(m_logTable);

    connect(m_logToggle, &QPushButton::toggled, this, [this](bool expanded) {
        m_logTable->setVisible(expanded);
        m_logToggle->setText(expanded ? QStringLiteral("▾") : QStringLiteral("▴"));
    });

    // 设计稿：点击「级别」表头下拉选择等级，下方只展示对应等级的日志
    connect(m_logTable->horizontalHeader(), &QHeaderView::sectionClicked, this,
            [this](int section) {
                if (section != 2 || !m_logTable)
                    return;
                static const char *kLevels[] = {"全部级别", "信息", "警告", "错误"};
                QMenu menu(this);
                for (int i = 0; i < 4; ++i) {
                    auto *act = menu.addAction(QString::fromUtf8(kLevels[i]));
                    act->setCheckable(true);
                    act->setChecked(m_logFilter == i - 1);
                    connect(act, &QAction::triggered, this, [this, i]() {
                        m_logFilter = i - 1;   // -1 = 全部
                        applyLogFilter();
                    });
                }
                menu.exec(QCursor::pos());
            });

    return panel;
}

// 按级别过滤日志行：-1 全部 / 0 信息 / 1 警告 / 2 错误
void MainInterface::applyLogFilter()
{
    if (!m_logTable)
        return;

    int shown = 0;
    for (int r = 0; r < m_logTable->rowCount(); ++r) {
        QTableWidgetItem *item = m_logTable->item(r, 2);
        const QString level = item ? item->text() : QString();
        bool match = (m_logFilter < 0);
        if (!match) {
            const QString want = m_logFilter == 0 ? QStringLiteral("信息")
                               : m_logFilter == 1 ? QStringLiteral("警告")
                                                  : QStringLiteral("错误");
            match = (level == want);
        }
        m_logTable->setRowHidden(r, !match);
        if (match)
            ++shown;
    }

    const QString caption = m_logFilter < 0
        ? QStringLiteral("级别")
        : (m_logFilter == 0 ? QStringLiteral("信息")
                            : m_logFilter == 1 ? QStringLiteral("警告")
                                               : QStringLiteral("错误"));
    m_logTable->setHorizontalHeaderItem(
        2, new QTableWidgetItem(QStringLiteral("%1 ▾").arg(caption)));
    if (m_logTable->horizontalHeaderItem(2))
        m_logTable->horizontalHeaderItem(2)->setToolTip(
            QStringLiteral("点击表头按级别筛选，当前显示 %1 条").arg(shown));
}

bool MainInterface::isOffline() const
{
    return m_modeCombo && m_modeCombo->currentIndex() == 1;
}

void MainInterface::updateModeUi()
{
    if (!m_browser || !m_modeCombo)
        return;

    // 时序图差异：
    //  在线模式（默认）—— 本地图像条隐藏，画布占满左列；相机采集由通讯/相机触发驱动，
    //                     「开始检测」进入在线待触发态，不再依赖本地导入。
    //  离线模式       —— 显示本地图像条，手动导入图像后点击「开始检测」执行一次拼接+检测。
    const bool offline = isOffline();

    // 切换模式时清理上一模式遗留的画布内容，避免错位显示
    m_canvas->clearDefectMarkers();
    m_browser->setVisible(offline);
    if (!offline) {
        if (!m_onlineImages.isEmpty() && QFileInfo::exists(m_onlineImages.first())) {
            QPixmap first(m_onlineImages.first());
            if (!first.isNull()) {
                m_canvas->setPixmap(first);
                m_canvas->fitToWindow();
            }
        } else {
            m_canvas->setPixmap(QPixmap());
            m_canvas->setPlaceholderText(
                QStringLiteral("在线模式：等待相机采集 / 通讯触发（TRIG）"));
        }
    } else if (m_browser->isEmpty()) {
        m_canvas->setPixmap(QPixmap());
        m_canvas->setPlaceholderText(QStringLiteral("离线模式：请导入本地图像"));
    }

    // 相机页签：在线模式可切换相机源；离线模式仍可见但仅作显示标记
    if (m_cameraTabs)
        m_cameraTabs->setEnabled(true);

    if (m_startButton) {
        const bool ready = m_detection && m_detection->isReady();
        if (!offline) {
            // 设计稿：在线模式下【开始检测】置灰不可用，检测完全由通讯信号触发
            m_startButton->setEnabled(false);
            m_startButton->setToolTip(
                QStringLiteral("在线模式：检测由通讯信号（TRIG）触发。"
                               "请先在【系统配置 → 通讯】配置通讯参数，"
                               "再由 PLC/MES 下发触发指令。"));
        } else {
            m_startButton->setEnabled(!m_browser->isEmpty() && ready);
            m_startButton->setToolTip(
                ready ? QString()
                      : QStringLiteral("VM 方案未加载，请在【系统配置 → 方案】设置方案路径"));
        }
        m_startButton->setText(m_running ? QStringLiteral("停止检测")
                                         : QStringLiteral("开始检测"));
    }

    // 检测状态格：已有检测结果时保持最终状态；否则在线常态为「等待触发」
    if (!m_running && m_statusCell && m_lastVerdict.isEmpty())
        m_statusCell->setValue(QStringLiteral("--"));

    // 只读权限（Operator）：模式、图像导入、检测触发全部禁用，仅可查看界面参数
    if (m_readOnly) {
        if (m_startButton)
            m_startButton->setEnabled(false);
        m_modeCombo->setEnabled(false);
        if (m_browser)
            m_browser->setEnabled(false);
        if (m_cameraTabs)
            m_cameraTabs->setEnabled(false);
    }
}

void MainInterface::setUiReadOnly(bool readOnly)
{
    if (m_readOnly == readOnly)
        return;
    m_readOnly = readOnly;

    if (readOnly && m_running)
        setRunning(false);

    // 模式下拉在只读时压暗，提示不可切换
    if (m_modeCombo)
        m_modeCombo->setStyleSheet(readOnly
                                       ? QStringLiteral("QComboBox{color:#6E7681;}")
                                       : QString());

    updateModeUi();
    appendLog(readOnly ? QStringLiteral("当前权限为 Operator：界面参数仅可查看，操作已禁用")
                       : QStringLiteral("当前权限允许操作：可导入图像并执行检测"),
              readOnly ? QStringLiteral("警告") : QStringLiteral("信息"));
}

void MainInterface::onRunModeChanged(int index)
{
    Q_UNUSED(index)
    const bool offline = isOffline();
    updateModeUi();
    // 保留各相机已有结果，仅按当前页签重新展示（无结果时由 showCameraView 给出占位说明）
    showCameraView(m_cameraTabs ? m_cameraTabs->currentIndex() : 0);
    // 切换模式时停止运行态，防止在线触发与离线单次检测互相串扰
    if (m_running)
        setRunning(false);
    appendLog(offline ? QStringLiteral("已切换：离线模式（手动导入本地图像 → 开始检测）")
                      : QStringLiteral("已切换：在线模式（相机采集 + 通讯触发 TRIG）"));
    emit runModeChanged(offline);
}

void MainInterface::setCameraStatus(const QString &text, bool connected)
{
    if (!m_vmBadge)
        return;
    m_vmBadge->setText(QStringLiteral("相机状态：%1").arg(text));
    const QByteArray state = connected ? "ok" : "off";
    if (m_vmBadge->property("state").toByteArray() != state) {
        m_vmBadge->setProperty("state", state);
        // 延后到事件循环空闲时刷新样式，避免截图 grab 期间 polish 造成样式重入崩溃
        QMetaObject::invokeMethod(m_vmBadge, [this]() {
            if (m_vmBadge) {
                m_vmBadge->style()->unpolish(m_vmBadge);
                m_vmBadge->style()->polish(m_vmBadge);
            }
        }, Qt::QueuedConnection);
    }
}

void MainInterface::setCommStatus(const QString &text, bool connected)
{
    // 通讯状态显示在状态栏（MainWindow 持有），此处仅经日志记录便于追溯
    appendLog(QStringLiteral("通讯状态：%1").arg(text), connected ? QStringLiteral("信息")
                                                                  : QStringLiteral("警告"));
}

void MainInterface::setSolutionStatus(const QString &text, bool ok)
{
    if (!m_vmBadge)
        return;
    m_vmBadge->setText(QStringLiteral("方案：%1").arg(text));
    const QByteArray state = ok ? "ok" : "off";
    if (m_vmBadge->property("state").toByteArray() != state) {
        m_vmBadge->setProperty("state", state);
        QMetaObject::invokeMethod(m_vmBadge, [this]() {
            if (m_vmBadge) {
                m_vmBadge->style()->unpolish(m_vmBadge);
                m_vmBadge->style()->polish(m_vmBadge);
            }
        }, Qt::QueuedConnection);
    }
    updateModeUi();
}

void MainInterface::setOnlineImages(const QStringList &paths)
{
    m_onlineImages = paths;
    updateModeUi();
}

void MainInterface::addLocalImages(const QStringList &paths)
{
    if (m_readOnly) {
        appendLog(QStringLiteral("当前权限无法导入本地图像"), QStringLiteral("警告"));
        return;
    }
    if (m_browser)
        m_browser->addPaths(paths);
}

void MainInterface::appendLog(const QString &message, const QString &level)
{
    // 1) 文件日志：按系统配置的级别开关与目录落盘（滚动按天，启动时按保留天数清理）
    writeLogFile(message, level);

    if (!m_logTable)
        return;

    auto *item = new QTableWidgetItem(
        QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
    m_logTable->insertRow(0);
    m_logTable->setItem(0, 0, item);
    m_logTable->setItem(0, 1, new QTableWidgetItem(message));
    m_logTable->setItem(0, 2, new QTableWidgetItem(level));

    // 新行按当前级别过滤状态决定是否隐藏
    if (m_logFilter >= 0) {
        const QString want = m_logFilter == 0 ? QStringLiteral("信息")
                           : m_logFilter == 1 ? QStringLiteral("警告")
                                              : QStringLiteral("错误");
        m_logTable->setRowHidden(0, level != want);
    }

    // 只保留最近 200 条
    while (m_logTable->rowCount() > 200)
        m_logTable->removeRow(m_logTable->rowCount() - 1);
}

void MainInterface::appendStartupNotice(const QString &message)
{
    appendLog(message, QStringLiteral("信息"));
}

// 文件日志：<res>/log（或配置的日志目录）/ sunSun_yyyyMMdd.log
void MainInterface::writeLogFile(const QString &message, const QString &level)
{
    if (!cfg::logLevelEnabled(level))
        return;
    // 启动早期的日志（检测控制器还没建好）也要落在配置的结果根目录，
    // 不能默认成 exe/res，否则会凭空多出一个 bin/res/log
    QString resRoot;
    if (m_detection) {
        resRoot = m_detection->resRoot();
    } else {
        const QString raw = appSettings()->value(QStringLiteral("save/resRoot"),
                                                 QStringLiteral("../res")).toString();
        resRoot = QFileInfo(raw).isAbsolute()
            ? raw : QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(raw);
    }
    const QString raw = cfg::logDir();
    const QString dir = QFileInfo(raw).isAbsolute()
        ? raw : QDir(resRoot).filePath(raw);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/sunSun_")
        + QDate::currentDate().toString(QStringLiteral("yyyyMMdd")) + QStringLiteral(".log");

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out << QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
        << QStringLiteral(" [") << level << QStringLiteral("] ") << message << QLatin1Char('\n');
    f.close();
}

void MainInterface::setRunning(bool running)
{
    m_running = running;
    if (m_startButton) {
        m_startButton->setText(running ? QStringLiteral("停止检测")
                                       : QStringLiteral("开始检测"));
        m_startButton->setRunning(running);
        m_startButton->update();
    }

    // 检测结束后保留最终检测状态（OK/NG），无结果时才回到「就绪」
    if (running)
        m_statusCell->setValue(QStringLiteral("采集中"));
    else if (!m_lastVerdict.isEmpty())
        m_statusCell->setValue(m_lastVerdict);
    else
        m_statusCell->setValue(QStringLiteral("就绪"));

    if (running)
        m_clock->start();
    else
        m_clock->stop();
}

// ---------------------------------------------------------------------------
// 当前图像上屏：直接显示本地图像。
// （原「经 VM 图像源模块 SetImage 转发再回读」的实现已移除，
//   后续接入自有图像源时在此处替换 shown 的来源即可。）
// ---------------------------------------------------------------------------
void MainInterface::showCurrentImage(const QPixmap &pixmap, const QString &path)
{
    Q_UNUSED(path)

    m_canvas->setPixmap(pixmap);
    m_canvas->fitToWindow();
    if (pixmap.isNull()) {
        m_canvas->setPlaceholderText(m_modeCombo->currentIndex() == 0
                                         ? QStringLiteral("暂无图像：请导入本地图像")
                                         : QStringLiteral("离线模式：请导入本地图像目录"));
    } else {
        m_canvas->setPlaceholderText(QString());
    }
}

void MainInterface::setDetectionController(DetectionController *controller)
{
    m_detection = controller;
    if (m_detection) {
        connect(m_detection, &DetectionController::logMessage, this,
                [this](const QString &text, int level) {
                    appendLog(text, level == 2 ? QStringLiteral("错误")
                                               : level == 1 ? QStringLiteral("警告")
                                                            : QStringLiteral("信息"));
                });
        // 方案就绪后点亮图像源徽标（状态文本由 setCameraStatus/setSolutionStatus 统一驱动）
        if (m_vmBadge && m_detection->isReady())
            setSolutionStatus(QStringLiteral("已加载"), true);
        // 检测线程跑完一台相机 → 回主线程刷新界面（排队连接，天然跨线程安全）
        connect(m_detection, &DetectionController::runFinished, this,
                &MainInterface::onCameraRunFinished);
    }
}

void MainInterface::refreshHistory()
{
    // 历史查询页由 MainWindow 持有；此处预留数据刷新通知（当前为静态演示数据）
}

// 自测：逐个序列点开，回读「缺陷列表行 / 缺陷小图标题 / 序列下拉与标题」，
// 用于确认「选序列 → 右侧跟着变」这条链路真的通了（--probe 时写入 probe.log）
QString MainInterface::sequenceSelfTest()
{
    QStringList out;
    for (int cam = 0; cam < 2; ++cam) {
        const CameraView &view = m_camViews[cam];
        if (view.seqs.isEmpty())
            continue;
        out << QStringLiteral("cam%1 seq_count=%2").arg(cam + 1).arg(view.seqs.size());
        for (int i = 0; i < view.seqs.size(); ++i) {
            applySequence(cam, i);
            QStringList rows;
            for (int r = 0; r < m_defectTable->rowCount(); ++r) {
                QTableWidgetItem *item = m_defectTable->item(r, 0);
                // 表格末尾补了空行（撑斑马纹），自测只报非空的实际结果行
                if (!item || item->text().isEmpty())
                    continue;
                rows << item->text();
            }
            QStringList thumbs;
            for (DefectThumb *thumb : m_thumbs) {
                thumbs << (thumb->title().isEmpty() ? QStringLiteral("-") : thumb->title());
            }
            out << QStringLiteral("  seq%1 combo='%2' label='%3' rows=%4 [%5] thumbs=[%6]")
                       .arg(i + 1)
                       .arg(m_seqCombo ? m_seqCombo->currentText() : QString())
                       .arg(m_defectSeqLabel ? m_defectSeqLabel->text() : QString())
                       .arg(rows.size())
                       .arg(rows.join(QStringLiteral("|")))
                       .arg(thumbs.join(QStringLiteral("|")));
        }
    }
    return out.join(QLatin1Char('\n'));
}

void MainInterface::performDetection()
{
    if (m_readOnly) {
        appendLog(QStringLiteral("检测未执行：当前权限（Operator）无法发起检测"),
                  QStringLiteral("错误"));
        emit detectionFinished();
        setRunning(false);
        return;
    }
    if (!m_detection || !m_detection->isReady()) {
        appendLog(QStringLiteral("检测未执行：VM 方案未加载，请在 系统配置→方案 中设置方案路径"),
                  QStringLiteral("错误"));
        emit detectionFinished();
        setRunning(false);
        return;
    }
    // 上一轮还在检测线程里跑（点过停止但当前片未结束）：不重复投递，避免两批结果互相覆盖
    if (m_detection->isBusy()) {
        appendLog(QStringLiteral("检测未执行：上一轮检测仍在收尾，请稍候再试"),
                  QStringLiteral("警告"));
        emit detectionFinished();
        setRunning(false);
        return;
    }

    // 图像源：按相机分别收集。在线模式优先用注入的采集帧（归相机1），
    // 否则使用本地图像条中该相机已导入的图像（设计稿：不同相机单独导入）
    const bool offline = isOffline();
    QStringList camPaths[2];
    if (!offline && !m_onlineImages.isEmpty()) {
        for (const QString &p : m_onlineImages) {
            if (QFileInfo::exists(p))
                camPaths[0] << p;
        }
    }
    if (m_browser) {
        for (int cam = 0; cam < 2; ++cam) {
            if (camPaths[cam].isEmpty())
                camPaths[cam] = m_browser->pathsOfCamera(cam);
        }
    }
    if (camPaths[0].isEmpty() && camPaths[1].isEmpty()) {
        appendLog(offline ? QStringLiteral("检测未执行：请先导入本地图像")
                          : QStringLiteral("检测未执行：在线图像源为空，等待相机采集"),
                  QStringLiteral("错误"));
        emit detectionFinished();
        setRunning(false);
        return;
    }

    // 两台相机的图像走同一套 VM 方案，只能串行：按顺序投递给检测线程，
    // 每台跑完回主线程刷新界面后再投下一台。
    m_pendingCams.clear();
    for (int cam = 0; cam < 2; ++cam) {
        if (!camPaths[cam].isEmpty())
            m_pendingCams.append(PendingCamera{cam, camPaths[cam]});
    }
    m_pendingIndex = 0;
    m_pendingRequestId = -1;
    m_ranCount = 0;
    m_stopRequested = false;
    setRunning(true);
    startNextCameraDetection();
}

void MainInterface::requestStopDetection()
{
    if (!m_running && !(m_detection && m_detection->isBusy()))
        return;
    m_stopRequested = true;
    if (m_detection)
        m_detection->cancelAsync();   // 只停还没开始的片，当前片跑完照常出结果
    appendLog(QStringLiteral("停止检测：当前片跑完后不再送检（已完成的序列仍会展示）"),
              QStringLiteral("警告"));
    setRunning(false);
}

// 投递下一台相机：交给检测线程，主线程立刻返回继续响应界面
void MainInterface::startNextCameraDetection()
{
    if (m_stopRequested || m_pendingIndex >= m_pendingCams.size()) {
        finishDetection();
        return;
    }
    const PendingCamera &job = m_pendingCams.at(m_pendingIndex);
    appendLog(QStringLiteral("开始检测（相机%1）：共 %2 帧，每 %3 帧拼接一次（后台线程执行）")
                  .arg(job.cam + 1)
                  .arg(job.paths.size())
                  .arg(m_detection->framesPerStitch()),
              QStringLiteral("信息"));
    m_pendingRequestId = m_detection->runAsync(job.paths);
}

// 检测线程跑完一台相机：把结果落到界面/历史/统计，再投下一台
void MainInterface::onCameraRunFinished(int requestId, const DetectionController::RunResult &result)
{
    // 过期回调（用户中途重开、或旧请求晚到）直接丢掉
    if (requestId != m_pendingRequestId)
        return;
    m_pendingRequestId = -1;
    if (m_pendingIndex >= m_pendingCams.size()) {
        finishDetection();
        return;
    }

    const int cam = m_pendingCams.at(m_pendingIndex).cam;
    ++m_pendingIndex;

    if (result.cancelled)
        m_stopRequested = true;

    if (!result.ok) {
        appendLog(QStringLiteral("相机%1 检测失败：%2").arg(cam + 1).arg(result.error),
                  QStringLiteral("错误"));
        startNextCameraDetection();
        return;
    }

    ++m_ranCount;
    m_lastVerdict = result.verdict;
    const double mmPerPx = 0.5376;   // 2976px ≈ 1600mm，可由标定替换

    // 结果缓存到该相机：一次检测 = 多个序列，每个序列独立成条
    CameraView &view = m_camViews[cam];
    view.seqs.clear();
    // 新一轮结果从第 1 条缺陷开始展示
    m_thumbOffset[cam] = 0;

    int totalDefects = 0;
    QString prevGlassId;
    for (const DetectionController::PieceResult &piece : result.pieces) {
        SeqView sv;
        sv.image = piece.image;
        sv.display = piece.displayImage.isNull() ? piece.image : piece.displayImage;
        sv.stitchedPath = piece.stitchedPath;
        sv.verdict = piece.verdict;
        sv.unreliable = piece.unreliable;
        sv.issue = piece.issue;
        sv.elapsedMs = piece.elapsedMs;
        for (const DetectionBox &d : piece.defects) {
            const QRectF box(d.box.centerX - d.box.width / 2.0,
                             d.box.centerY - d.box.height / 2.0,
                             d.box.width, d.box.height);
            sv.boxes.append(box);
            sv.names.append(defectDisplayName(d.labelName));
        }
        view.seqs.append(sv);
        totalDefects += sv.boxes.size();

        // 统计按「序列」计：每个序列就是一片
        ++m_totalCount;
        if (piece.verdict == QStringLiteral("OK"))
            ++m_okCount;
        else
            ++m_ngCount;

        // 历史：一个序列入库一条，Glass ID 按该序列完成的时刻生成
        HistoryRecord rec;
        rec.time = QDateTime::currentDateTime();
        QString gid = QStringLiteral("VFNE2X%1").arg(
            rec.time.toString(QStringLiteral("MMddHHmmss")));
        // 同一秒内跑完多片时依次往前错一秒：既保证 Glass ID 唯一，
        // 也让列表里「序列 01」排在「序列 02」上面（时间倒序 = 序列顺序）
        while (!prevGlassId.isEmpty() && gid == prevGlassId) {
            rec.time = rec.time.addSecs(-1);
            gid = QStringLiteral("VFNE2X%1").arg(
                rec.time.toString(QStringLiteral("MMddHHmmss")));
        }
        prevGlassId = gid;
        rec.glassId = gid;
        rec.seq = piece.index;      // 一拼接 = 一个序列，序号与拼接图文件名 _s<n> 一致
        rec.verdict = piece.verdict;
        rec.unreliable = piece.unreliable;
        rec.issue = piece.issue;
        rec.defectCount = sv.boxes.size();
        rec.stitchedPath = HistoryStore::instance().toStorablePath(piece.stitchedPath);
        rec.elapsedMs = piece.elapsedMs;
        rec.trigger = isOffline() ? QStringLiteral("离线") : QStringLiteral("TRIG");
        for (int i = 0; i < sv.boxes.size(); ++i) {
            HistoryDefect hd;
            hd.name = sv.names.at(i);
            hd.camera = QStringLiteral("CAM %1").arg(cam + 1);
            hd.box = sv.boxes.at(i);
            hd.physX = hd.box.x() * mmPerPx;
            hd.physY = hd.box.y() * mmPerPx;
            hd.physW = hd.box.width() * mmPerPx;
            hd.physH = hd.box.height() * mmPerPx;
            rec.defects.append(hd);
        }
        HistoryStore::instance().append(rec);
    }

    // 统计更新（每序列一片，累计到本次检测结束统一刷新）
    m_totalCell->setValue(QString::number(m_totalCount));
    m_okCell->setValue(QString::number(m_okCount));
    m_ngCell->setValue(QString::number(m_ngCount));
    const double yieldRate = m_totalCount > 0 ? 100.0 * m_okCount / m_totalCount : 0.0;
    m_yieldCell->setValue(QString::number(yieldRate, 'f', 1));
    // 设计稿第 5 格为「耗时(ms)」：显示本次检测耗时
    m_runtimeCell->setValue(QString::number(result.elapsedMs, 'f', 0));

    // 默认展示：有缺陷的那一片优先（多片时取第一片 NG），全 OK 时显示最新一片。
    // 这样「整批 NG 却看到一片空结果」的情况不会再把不良藏在别的序列里。
    view.cur = defaultSequenceToShow(cam);
    applySequence(cam, view.cur);

    // 逐序列一行汇总，明确告诉用户缺陷落在哪一片上
    QStringList seqBrief;
    for (int i = 0; i < view.seqs.size(); ++i) {
        const SeqView &sv = view.seqs.at(i);
        seqBrief << QStringLiteral("序列%1 %2（%3 缺陷）")
                        .arg(i + 1)
                        .arg(sv.verdict)
                        .arg(sv.boxes.size());
    }
    appendLog(QStringLiteral("相机%1 序列结果：%2（当前显示序列 %3）")
                  .arg(cam + 1)
                  .arg(seqBrief.join(QStringLiteral("，")))
                  .arg(view.cur + 1),
              QStringLiteral("信息"));

    appendLog(QStringLiteral("检测完成（相机%1）：%2，%3 个序列，缺陷 %4 个，耗时 %5 ms%6%7，结果已保存")
                  .arg(cam + 1).arg(result.verdict).arg(result.pieces.size())
                  .arg(totalDefects)
                  .arg(result.elapsedMs, 0, 'f', 1)
                  .arg(result.failedBatches > 0
                           ? QStringLiteral("，%1 片模块异常").arg(result.failedBatches)
                           : QString())
                  .arg(result.cancelled ? QStringLiteral("，已被用户停止") : QString()),
              result.failedBatches > 0 ? QStringLiteral("错误")
                                       : (result.verdict == QStringLiteral("NG")
                                              ? QStringLiteral("警告")
                                              : QStringLiteral("信息")));

    // 结果回填：只刷新「当前页签对应相机」，不抢用户手动选的页签
    // （检测在后台逐台跑，每台完成都回调；抢页签会把用户正在看的内容顶掉）。
    // 例外：本次只跑了一台相机，那必须切过去，否则用户看不到结果。
    if (m_cameraTabs) {
        const int cur = qBound(0, m_cameraTabs->currentIndex(), 1);
        if (cur == cam) {
            showCameraView(cam);
        } else if (m_pendingCams.size() == 1 && m_camViews[cur].image.isNull()) {
            m_cameraTabs->setCurrentIndex(cam);   // 页签回调内部会展示
        }
    } else {
        showCameraView(cam);
    }

    startNextCameraDetection();
}

void MainInterface::finishDetection()
{
    if (m_ranCount == 0) {
        if (!m_stopRequested)
            m_statusCell->setValue(QStringLiteral("检测失败"));
        setRunning(false);
        emit detectionFinished();
        return;
    }

    m_statusCell->setValue(m_lastVerdict);

    // 展示：优先当前页签；该相机无结果时自动切到有结果的那台
    int cam = m_cameraTabs ? qBound(0, m_cameraTabs->currentIndex(), 1) : 0;
    if (m_camViews[cam].image.isNull())
        cam = m_camViews[0].image.isNull() ? 1 : 0;
    if (m_cameraTabs && m_cameraTabs->currentIndex() != cam)
        m_cameraTabs->setCurrentIndex(cam);   // 页签回调内部会展示
    else
        showCameraView(cam);

    setRunning(false);
    emit detectionFinished();
}


// 缺陷表空态：清空后补满空行，让灰黑条格在「未检测 / 无结果」时也铺满面板。
// 之前这里是裸的 setRowCount(0)：一旦某台相机还没有结果（例如刚导入图像还没检测），
// 表体没有任何 item，QSS 的 ::item/:alternate 就不参与绘制，整片回退成
// #defectTable 的单色底 —— 现场看到的就是「加载图片后条格布局没了」。
void MainInterface::fillDefectTablePlaceholder()
{
    if (!m_defectTable)
        return;
    m_defectTable->clearSpans();
    m_defectTable->setRowCount(0);
    while (m_defectTable->rowCount() < kDefectFillRows) {
        const int row = m_defectTable->rowCount();
        m_defectTable->insertRow(row);
        m_defectTable->setRowHeight(row, kDefectRowHeight);
        for (int col = 0; col < m_defectTable->columnCount(); ++col)
            m_defectTable->setItem(row, col, new QTableWidgetItem(QString()));
    }
    // 空表不保留选中态/当前格，避免出现一块高亮的空格子
    m_defectTable->clearSelection();
    m_defectTable->setCurrentIndex(QModelIndex());
}

// 切换展示某台相机的检测结果（拼接图 + 缺陷框 + 缺陷列表 + 缺陷小图）
void MainInterface::showCameraView(int camera)
{
    const int cam = qBound(0, camera, 1);
    if (!m_canvas || !m_defectTable)
        return;

    const CameraView &view = m_camViews[cam];

    // 序列选择器：条目文本带 OK/NG 与缺陷数，当前序列即选中项
    rebuildSeqCombo(cam);
    const int seqCount = view.seqs.size();
    if (m_seqPrev)
        m_seqPrev->setEnabled(seqCount > 1 && view.cur > 0);
    if (m_seqNext)
        m_seqNext->setEnabled(seqCount > 1 && view.cur < seqCount - 1);

    if (view.image.isNull()) {
        m_canvas->setPixmap(QPixmap());
        m_canvas->clearDefectMarkers();
        m_canvas->setPlaceholderText(
            isOffline()
                ? (cam == 1 ? QStringLiteral("相机2：暂无拼接图，等待该相机检测完成")
                            : QStringLiteral("相机1：暂无拼接图，等待检测完成"))
                : QStringLiteral("在线模式：等待相机采集 / 通讯触发（TRIG）"));
        // 无结果时也要保住条格底纹（不能只清空留一块单色板）
        fillDefectTablePlaceholder();
        m_defectCountLabel->setText(
            QStringLiteral("缺陷列表（<span style='color:#F76900'>0</span>）"));
        if (m_defectSeqLabel)
            m_defectSeqLabel->setText(QStringLiteral("序列 --"));
        m_thumbOffset[cam] = 0;
        for (DefectThumb *thumb : m_thumbs) {
            thumb->setThumb(QPixmap());
            thumb->setTitle(QString());
            thumb->setHint(QString());
            thumb->setChecked(false);
        }
        return;
    }

    // 上屏直接用原图（检测线程不再预缩）：画布自己按缩放取样 ——
    // 缩小时逐级降采样并缓存，放大/1:1 只取可见区域，所以放大后是真正的原像素
    const QImage shownImage = view.display.isNull() ? view.image : view.display;
    const qreal coordScale = view.image.width() > 0
                                 ? qreal(shownImage.width()) / qreal(view.image.width())
                                 : 1.0;
    m_canvas->setImage(shownImage);
    m_canvas->fitToWindow();

    // 缺陷框标注（换算到上屏图坐标系；表格与小图仍用原图坐标）
    QVector<CanvasWidget::DefectMarker> markers;
    markers.reserve(view.boxes.size());
    for (int i = 0; i < view.boxes.size(); ++i) {
        CanvasWidget::DefectMarker mk;
        const QRectF &b = view.boxes.at(i);
        mk.box = QRectF(b.x() * coordScale, b.y() * coordScale,
                        b.width() * coordScale, b.height() * coordScale);
        mk.name = view.names.at(i);
        mk.color = QColor("#F76900");
        markers.append(mk);
    }
    m_canvas->setDefectMarkers(markers);

    // 缺陷列表：严格对应当前显示的序列（换序列就换这张片子的缺陷）
    m_defectTable->setRowCount(0);
    m_defectTable->clearSpans();   // 上一轮可能的合并单元格要一起清掉
    const double mmPerPx = 0.5376;
    for (int i = 0; i < view.boxes.size(); ++i) {
        const QRectF &b = view.boxes.at(i);
        const int row = m_defectTable->rowCount();
        m_defectTable->insertRow(row);
        auto cell = [&](int col, const QString &v) {
            m_defectTable->setItem(row, col, new QTableWidgetItem(v));
        };
        cell(0, view.names.at(i));
        cell(1, QStringLiteral("CAM %1").arg(cam + 1));
        cell(2, QString::number(qRound(b.x())));
        cell(3, QString::number(qRound(b.y())));
        cell(4, QString::number(qRound(b.width())));
        cell(5, QString::number(qRound(b.height())));
        cell(6, QString::number(b.x() * mmPerPx, 'f', 2));
        cell(7, QString::number(b.y() * mmPerPx, 'f', 2));
        cell(8, QString::number(b.width() * mmPerPx, 'f', 2));
        cell(9, QString::number(b.height() * mmPerPx, 'f', 2));
    }

    // 缺陷类别（同一类别可能有多处）：用于标题行的「N 类」与悬停说明
    QStringList categories;
    for (const QString &name : view.names) {
        if (!categories.contains(name))
            categories.append(name);
    }

    if (view.unreliable && view.boxes.isEmpty()) {
        // 检测异常且没有缺陷框：必须给出可读原因，不能只留一个空的「缺陷列表（0）」
        const int row = m_defectTable->rowCount();
        m_defectTable->insertRow(row);
        m_defectTable->setItem(row, 0,
            new QTableWidgetItem(QStringLiteral("检测异常（结果不可信）")));
        const QString reason = view.issue.isEmpty()
                                   ? QStringLiteral("流程模块执行失败，详见日志")
                                   : view.issue;
        // 原因文字合并到第 1~9 列，避免被十等分的列宽截断
        m_defectTable->setItem(row, 1, new QTableWidgetItem(
            QStringLiteral("CAM %1 · %2").arg(cam + 1).arg(reason)));
        m_defectTable->setSpan(row, 1, 1, m_defectTable->columnCount() - 1);
        m_defectCountLabel->setText(
            QStringLiteral("缺陷列表（<span style='color:#F76900'>0</span>）"
                           "<span style='color:#F76900'>· 检测异常</span>"));
    } else if (view.boxes.isEmpty()) {
        // 本序列无缺陷：给一行明文，避免「右侧一片空白」被当成功能没生效
        const int row = m_defectTable->rowCount();
        m_defectTable->insertRow(row);
        auto *hint = new QTableWidgetItem(
            QStringLiteral("本序列无缺陷（%1）· 该片未检出任何缺陷").arg(view.verdict));
        hint->setForeground(QColor("#98A1AE"));
        m_defectTable->setItem(row, 0, hint);
        m_defectTable->setSpan(row, 0, 1, m_defectTable->columnCount());
        m_defectCountLabel->setText(
            QStringLiteral("缺陷列表（<span style='color:#F76900'>0</span>）"
                           "<span style='color:#98A1AE'>· 本序列无缺陷</span>"));
    } else {
        m_defectCountLabel->setText(
            QStringLiteral("缺陷列表（<span style='color:#F76900'>%1</span>）")
                .arg(view.boxes.size()));
    }

    // 视觉收口：数据不足一屏时补空行，让灰黑条格一直铺到面板底部
    //（空行是空文本，cellClicked 里已按 columnSpan/空文本跳过，不影响交互）
    while (m_defectTable->rowCount() < kDefectFillRows) {
        const int row = m_defectTable->rowCount();
        m_defectTable->insertRow(row);
        m_defectTable->setRowHeight(row, kDefectRowHeight);
        for (int col = 0; col < m_defectTable->columnCount(); ++col)
            m_defectTable->setItem(row, col, new QTableWidgetItem(QString()));
    }

    // 标题行右侧：序列 n/m · 判定 · N 类缺陷 / 类别名（悬停看全量）
    if (m_defectSeqLabel) {
        QString info;
        if (seqCount == 0) {
            info = QStringLiteral("序列 --");
        } else if (view.unreliable) {
            info = QStringLiteral("序列 %1/%2 · <span style='color:#F76900'>检测异常</span>")
                       .arg(view.cur + 1).arg(seqCount);
        } else {
            info = QStringLiteral("序列 %1/%2 · %3")
                       .arg(view.cur + 1).arg(seqCount)
                       .arg(view.verdict == QStringLiteral("OK")
                                ? QStringLiteral("<span style='color:#3FB950'>OK</span>")
                                : QStringLiteral("<span style='color:#F76900'>NG</span>"));
            info += categories.isEmpty()
                        ? QStringLiteral(" · 无缺陷")
                        : QStringLiteral(" · %1 类缺陷").arg(categories.size());
        }
        m_defectSeqLabel->setText(info);
        m_defectSeqLabel->setToolTip(
            categories.isEmpty()
                ? QStringLiteral("当前序列 %1/%2：未检出缺陷").arg(view.cur + 1).arg(seqCount)
                : QStringLiteral("当前序列 %1/%2 的缺陷类别：%3")
                      .arg(view.cur + 1).arg(seqCount)
                      .arg(categories.join(QStringLiteral("、"))));
    }

    // 缺陷小图：从该相机拼接图上按检测框裁剪，最多 3 张
    refreshDefectThumbs(cam);
}

// 序列下拉条目文本：「序列 2/4 · NG（2 缺陷）」
QString MainInterface::seqItemText(int camera, int index) const
{
    const CameraView &view = m_camViews[qBound(0, camera, 1)];
    if (index < 0 || index >= view.seqs.size())
        return QStringLiteral("序列 --");
    const SeqView &seq = view.seqs.at(index);
    QString text = QStringLiteral("序列 %1/%2 · %3")
                       .arg(index + 1).arg(view.seqs.size()).arg(seq.verdict);
    if (seq.unreliable)
        text += QStringLiteral(" · 检测异常");
    else
        text += QStringLiteral("（%1 缺陷）").arg(seq.boxes.size());
    return text;
}

// 重建序列下拉：每次展示/切换都按当前相机的序列刷新条目与选中项
void MainInterface::rebuildSeqCombo(int camera)
{
    if (!m_seqCombo)
        return;
    const int cam = qBound(0, camera, 1);
    const CameraView &view = m_camViews[cam];

    m_seqSyncing = true;
    {
        QSignalBlocker blocker(m_seqCombo);
        m_seqCombo->clear();
        if (view.seqs.isEmpty()) {
            m_seqCombo->addItem(QStringLiteral("序列 --"));
            m_seqCombo->setCurrentIndex(0);
            m_seqCombo->setEnabled(false);
        } else {
            for (int i = 0; i < view.seqs.size(); ++i) {
                m_seqCombo->addItem(seqItemText(cam, i));
                // NG / 检测异常条目用橙色字，便于在下拉里一眼找到不良片
                const SeqView &seq = view.seqs.at(i);
                if (seq.unreliable || seq.verdict != QStringLiteral("OK"))
                    m_seqCombo->setItemData(i, QColor("#F76900"), Qt::ForegroundRole);
                m_seqCombo->setItemData(
                    i, QStringLiteral("切换到该序列：显示它的拼接大图与缺陷列表"),
                    Qt::ToolTipRole);
            }
            m_seqCombo->setCurrentIndex(qBound(0, view.cur, view.seqs.size() - 1));
            m_seqCombo->setEnabled(true);
        }
    }
    m_seqSyncing = false;
}

// 默认展示：第一片有缺陷的（NG）优先；全 OK 时显示最新一片
int MainInterface::defaultSequenceToShow(int camera) const
{
    const CameraView &view = m_camViews[qBound(0, camera, 1)];
    if (view.seqs.isEmpty())
        return 0;
    for (int i = 0; i < view.seqs.size(); ++i) {
        const SeqView &seq = view.seqs.at(i);
        if (seq.unreliable || seq.verdict != QStringLiteral("OK"))
            return i;
    }
    return view.seqs.size() - 1;
}

// 把某个序列载入当前展示：图像、缺陷框、缺陷列表、缺陷小图、序列标签一起换
void MainInterface::applySequence(int camera, int index)
{
    const int cam = qBound(0, camera, 1);
    CameraView &view = m_camViews[cam];
    if (!view.seqs.isEmpty()) {
        const int idx = qBound(0, index, view.seqs.size() - 1);
        const bool switched = (idx != view.cur);
        view.cur = idx;
        const SeqView &seq = view.seqs.at(idx);
        view.image        = seq.image;
        view.display      = seq.display;
        view.stitchedPath = seq.stitchedPath;
        view.boxes        = seq.boxes;
        view.names        = seq.names;
        view.verdict      = seq.verdict;
        view.unreliable   = seq.unreliable;
        view.issue        = seq.issue;
        view.elapsedMs    = seq.elapsedMs;
        m_thumbOffset[cam] = 0;   // 新序列从第 1 条缺陷开始展示
        if (switched) {
            // 手工切换序列留痕：日志里能对上「刚才看的是哪一片、这片有几个缺陷」
            const int catCount = seq.names.isEmpty()
                                     ? 0
                                     : QSet<QString>(seq.names.begin(), seq.names.end()).size();
            appendLog(catCount == 0
                          ? QStringLiteral("切换序列：序列 %1/%2（%3，无缺陷）")
                                .arg(idx + 1).arg(view.seqs.size()).arg(seq.verdict)
                          : QStringLiteral("切换序列：序列 %1/%2（%3，缺陷 %4 个，%5 类）")
                                .arg(idx + 1).arg(view.seqs.size()).arg(seq.verdict)
                                .arg(seq.boxes.size()).arg(catCount),
                      QStringLiteral("信息"));
        }
    }
    showCameraView(cam);
}

void MainInterface::stepSequence(int direction)
{
    const int cam = qBound(0, m_cameraTabs ? m_cameraTabs->currentIndex() : 0, 1);
    const CameraView &view = m_camViews[cam];
    if (view.seqs.size() <= 1)
        return;
    const int target = qBound(0, view.cur + direction, view.seqs.size() - 1);
    if (target == view.cur)
        return;
    applySequence(cam, target);
}

// 重绘缺陷小图 3 格：窗口起点随滑动/选中行移动，缺陷多于 3 条时可左右滑动翻看
void MainInterface::refreshDefectThumbs(int camera)
{
    const int cam = qBound(0, camera, 1);
    const CameraView &view = m_camViews[cam];
    const int cells = m_thumbs.size();
    const int total = view.boxes.size();

    int &off = m_thumbOffset[cam];
    off = qBound(0, off, qMax(0, total - cells));

    int selected = m_defectTable ? m_defectTable->currentRow() : -1;
    if (selected >= total)
        selected = -1;   // 旧选中行已超出本轮缺陷数，不保留高亮
    for (int i = 0; i < cells; ++i) {        DefectThumb *thumb = m_thumbs.at(i);
        const int idx = off + i;
        if (idx < total && !view.image.isNull()) {
            const QRectF &b = view.boxes.at(idx);
            // 裁剪范围：沿缺陷横向留 40% 余量、纵向给到 5 倍缺陷高，
            // 让「焊带偏移 / 焊带缺失」这类细长缺陷在小图里也能看清断点位置
            const int w = qBound(160, qRound(b.width() * 1.4), 1600);
            const int h = qBound(120, qRound(b.height() * 5.0), 1200);
            const QRect crop(qRound(b.center().x()) - w / 2,
                             qRound(b.center().y()) - h / 2, w, h);
            const QImage sub = view.image.copy(crop.intersected(view.image.rect()));
            thumb->setThumb(QPixmap::fromImage(sub));
            thumb->setCoverFit(true);
            thumb->setTitle(view.names.value(idx));
            thumb->setCamera(QStringLiteral("CAM %1").arg(cam + 1));
            thumb->setHint(QString());
            thumb->setChecked(idx == selected);
        } else {
            thumb->setThumb(QPixmap());
            thumb->setTitle(QString());
            // 该序列一条缺陷都没有时，直接在格子里说明，而不是留三块黑色空地
            thumb->setHint(total == 0
                               ? (i == 0 ? QStringLiteral("本序列无缺陷（%1）").arg(view.verdict)
                                         : QStringLiteral("—"))
                               : QString());
            thumb->setChecked(false);
        }
    }
}

// 缺陷小图左右滑动：切到上一条/下一条缺陷，必要时滚动 3 格窗口
void MainInterface::stepDefectThumb(int direction)
{
    const int cam = qBound(0, m_cameraTabs ? m_cameraTabs->currentIndex() : 0, 1);
    const int total = m_camViews[cam].boxes.size();
    if (total <= 1 || !m_defectTable)
        return;

    int row = m_defectTable->currentRow();
    if (row < 0 || row >= total)
        row = qBound(0, m_thumbOffset[cam], total - 1);
    const int target = qBound(0, row + direction, total - 1);
    if (target == row)
        return;

    int &off = m_thumbOffset[cam];
    if (target < off)
        off = target;
    else if (target >= off + m_thumbs.size())
        off = target - m_thumbs.size() + 1;
    off = qBound(0, off, qMax(0, total - m_thumbs.size()));

    m_defectTable->selectRow(target);
    refreshDefectThumbs(cam);
    if (m_canvas)
        m_canvas->setActiveMarker(target);
}

// 清空某台相机的结果缓存（模式切换 / 清空图像时调用）
void MainInterface::clearCameraView(int camera)
{
    const int cam = qBound(0, camera, 1);
    m_camViews[cam] = CameraView();
    m_thumbOffset[cam] = 0;
    if (!m_cameraTabs || m_cameraTabs->currentIndex() == cam)
        showCameraView(cam);
}

// 拼接大图点击：命中缺陷框时定位到缺陷表行与对应缺陷小图
void MainInterface::onCanvasClicked(const QPointF &pos, int defectIndex)
{
    if (defectIndex < 0 || !m_defectTable)
        return;
    // 缺陷框索引与缺陷表行一一对应；仅在有效数据行范围内定位
    if (defectIndex >= m_defectTable->rowCount())
        return;
    m_defectTable->selectRow(defectIndex);
    m_defectTable->scrollToItem(m_defectTable->item(defectIndex, 0));
    m_canvas->setActiveMarker(defectIndex);
    const QTableWidgetItem *nameItem = m_defectTable->item(defectIndex, 0);
    const QString name = nameItem ? nameItem->text() : QStringLiteral("缺陷");
    appendLog(QStringLiteral("定位缺陷 #%1 %2（图像坐标 %3,%4）")
                  .arg(defectIndex + 1).arg(name)
                  .arg(qRound(pos.x())).arg(qRound(pos.y())));
    // 同步选中对应的缺陷小图（3 格窗口，点到的缺陷不在窗口内时窗口跟随）
    const int cam = qBound(0, m_cameraTabs ? m_cameraTabs->currentIndex() : 0, 1);
    int &off = m_thumbOffset[cam];
    if (defectIndex < off)
        off = defectIndex;
    else if (defectIndex >= off + m_thumbs.size())
        off = defectIndex - m_thumbs.size() + 1;
    refreshDefectThumbs(cam);
}
