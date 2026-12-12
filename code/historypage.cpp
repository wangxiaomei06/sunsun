#include "historypage.h"

#include "appsettings.h"
#include "defectnames.h"
#include "dialogs.h"
#include "widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace {

QTableWidgetItem *makeItem(const QString &text, const QColor &color = QColor(),
                           int align = Qt::AlignCenter)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(align);
    if (color.isValid())
        item->setForeground(color);
    return item;
}

// 历史查询筛选条：保持原有四类与顺序，统计口径见 defectnames.h
// （焊带偏移（前）/（后）归为焊带偏移；「异物」只检测，不进入统计）
const QStringList kDefectNames{
    QStringLiteral("焊带滑移"),
    QStringLiteral("焊带偏移"),
    QStringLiteral("焊带缺失"),
    QStringLiteral("破片"),
};

// 拼接图可达 2 万像素宽，QImage 默认 256MB 分配上限会拒读；
// 统一用 QImageReader 关掉上限，避免历史页把「能读」的图判成文件不存在。
QImage loadStitched(const QString &path)
{
    if (path.isEmpty())
        return QImage();
    QImageReader reader(path);
    reader.setAllocationLimit(0);
    reader.setDecideFormatFromContent(true);
    return reader.read();
}

QString defectFullName(const QString &shortName)
{
    return canonicalDefectName(shortName);
}

// 记录里是否包含指定缺陷类别
bool recordHasDefect(const HistoryRecord &r, const QString &name)
{
    for (const HistoryDefect &d : r.defects) {
        if (defectFullName(d.name) == name)
            return true;
    }
    return false;
}

// 异物仅检测不统计：缺陷总数仍按真实框数显示，但缺陷类型统计里不计异物
bool recordHasCountedDefect(const HistoryRecord &r)
{
    for (const HistoryDefect &d : r.defects) {
        if (defectCountedInStats(d.name))
            return true;
    }
    return false;
}

} // namespace

HistoryPage::HistoryPage(QWidget *parent)
    : QWidget(parent)
{
    // 进阶版布局：顶部查询条（左筛选 + 右相机页签） / 左记录表 / 右拼接图 + 缺陷列表 + 缺陷图像
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 5, 0, 0);
    root->setSpacing(0);

    root->addWidget(buildQueryBar());

    // ---------------- 主体：左记录表 / 右详情 ----------------
    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 12, 6);
    body->setSpacing(8);
    body->addWidget(buildLeftPanel(), 48);
    body->addWidget(buildRightPanel(), 52);
    root->addLayout(body, 1);

    // 首屏按默认范围（最近一周）加载一次
    applyQuery();
}

// ------------------------------------------------------------------ 查询条

QWidget *HistoryPage::buildQueryBar()
{
    auto *queryBar = new QWidget(this);
    queryBar->setObjectName("queryBar");
    queryBar->setFixedHeight(46);
    auto *qh = new QHBoxLayout(queryBar);
    qh->setContentsMargins(16, 0, 14, 0);
    qh->setSpacing(10);

    qh->addWidget(new QLabel(QStringLiteral("时间范围"), queryBar));

    auto *rangeCombo = new LightCombo(queryBar);
    rangeCombo->setObjectName(QStringLiteral("rangeCombo"));
    rangeCombo->addItems({QStringLiteral("今天"), QStringLiteral("最近一周"),
                          QStringLiteral("最近一个月"), QStringLiteral("最近一季"),
                          QStringLiteral("自定义")});
    rangeCombo->setCurrentIndex(4);   // 设计稿默认展示「自定义」+ 起止时间
    rangeCombo->setArrowColor(QColor("#B4BCC8"));   // QSS 清空原生箭头后自绘小三角
    rangeCombo->setFixedSize(92, 28);
    qh->addWidget(rangeCombo);
    m_range = rangeCombo;

    // 起止时间装在一个盒子里，视觉上是一整个控件；仅「自定义」时出现
    auto *rangeBox = new QFrame(queryBar);
    rangeBox->setObjectName("rangeBox");
    rangeBox->setFixedHeight(28);
    auto *rh = new QHBoxLayout(rangeBox);
    rh->setContentsMargins(8, 0, 8, 0);
    rh->setSpacing(6);

    auto *calIcon = new QLabel(rangeBox);
    calIcon->setPixmap(makeToolIcon(ToolIcon::Calendar, 15, QColor("#AEB5C0")).pixmap(15, 15));
    QFont timeFont(QStringLiteral("Consolas"));
    timeFont.setPixelSize(11);
    timeFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);

    m_startEdit = new QDateTimeEdit(QDateTime::currentDateTime().addDays(-7), rangeBox);
    m_startEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_startEdit->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_startEdit->setFrame(false);
    m_startEdit->setFont(timeFont);
    m_startEdit->setFixedWidth(142);
    auto *dash = new QLabel(QStringLiteral("-"), rangeBox);
    m_endEdit = new QDateTimeEdit(QDateTime::currentDateTime(), rangeBox);
    m_endEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_endEdit->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_endEdit->setFrame(false);
    m_endEdit->setFont(timeFont);
    m_endEdit->setFixedWidth(142);

    rh->addWidget(calIcon);
    rh->addWidget(m_startEdit);
    rh->addWidget(dash);
    rh->addWidget(m_endEdit);
    qh->addWidget(rangeBox);
    // 设计稿默认即显示起止时间输入框
    m_rangeBox = rangeBox;
    m_autoEnd = m_endEdit->dateTime();   // 记住自动结束时间，刷新时可随当前时间推进

    // 关键字：Glass ID / 结果 / 缺陷名，回车或点「搜索」生效
    m_keyword = new QLineEdit(queryBar);
    m_keyword->setObjectName(QStringLiteral("histKeyword"));
    m_keyword->setPlaceholderText(QStringLiteral("Glass ID / 结果 / 缺陷名"));
    m_keyword->setClearButtonEnabled(true);
    m_keyword->setFixedSize(176, 28);
    m_keyword->setToolTip(QStringLiteral("输入关键字后回车或点「搜索」；留空表示不限"));
    qh->addWidget(m_keyword);
    connect(m_keyword, &QLineEdit::returnPressed, this, [this]() { reload(); });

    // 设计稿：时间区间 → 搜索 → 数据导出 → 相机页签 依次相邻，右侧留白
    qh->addSpacing(10);

    m_searchBtn = new QPushButton(queryBar);
    m_searchBtn->setObjectName("imgSearchBtn");
    m_searchBtn->setFixedSize(80, 32);
    m_searchBtn->setCursor(Qt::PointingHandCursor);
    m_searchBtn->setToolTip(QStringLiteral("搜索"));
    qh->addWidget(m_searchBtn);

    m_exportBtn = new QPushButton(queryBar);
    m_exportBtn->setObjectName("imgExportBtn");
    m_exportBtn->setFixedSize(100, 32);
    m_exportBtn->setCursor(Qt::PointingHandCursor);
    m_exportBtn->setToolTip(QStringLiteral("数据导出"));
    qh->addWidget(m_exportBtn);

    // 设计稿：相机页签位于查询条最右侧（分段切图）
    m_cameraTabs = new QTabBar(queryBar);
    m_cameraTabs->setObjectName("cameraTabs");
    m_cameraTabs->addTab(QStringLiteral("相机1"));
    m_cameraTabs->addTab(QStringLiteral("相机2"));
    m_cameraTabs->setDrawBase(false);
    m_cameraTabs->setExpanding(false);
    m_cameraTabs->setUsesScrollButtons(false);
    m_cameraTabs->setFixedSize(160, 32);
    qh->addWidget(m_cameraTabs);
    qh->addStretch();

    // ---- 交互 ----
    // 设计稿：选择「自定义」后，右侧才出现时间范围选择框
    connect(m_range, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                if (m_rangeBox)
                    m_rangeBox->setVisible(index == 4);
                if (index != 4)
                    applyQuery();   // 预设范围即时生效
            });
    connect(m_searchBtn, &QPushButton::clicked, this, [this]() {
        reload();
    });
    connect(m_exportBtn, &QPushButton::clicked, this, [this]() {
        const QVector<HistoryRecord> rows = filtered();
        if (rows.isEmpty()) {
            NoticeDialog::showNotice(this, QStringLiteral("数据导出"),
                                     QStringLiteral("当前筛选条件下没有检测记录，"
                                                    "请调整时间范围或筛选条件后重试。"));
            return;
        }
        const QString suggested = QStringLiteral("检测记录_%1.csv")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
        // 导出目录：系统配置「CSV文件目录」优先，留空则用历史数据所在目录
        QString exportDir = cfg::csvDir();
        if (!exportDir.isEmpty()) {
            if (!QFileInfo(exportDir).isAbsolute())
                exportDir = QDir(QCoreApplication::applicationDirPath()).filePath(exportDir);
            QDir().mkpath(exportDir);
        } else {
            exportDir = QFileInfo(HistoryStore::instance().filePath()).absolutePath();
        }
        const QString file = QFileDialog::getSaveFileName(
            this, QStringLiteral("导出检测记录"),
            exportDir + QLatin1Char('/') + suggested,
            QStringLiteral("CSV 文件 (*.csv)"));
        if (file.isEmpty())
            return;
        QString err;
        if (!HistoryStore::exportCsv(rows, file, &err)) {
            NoticeDialog::showNotice(this, QStringLiteral("导出失败"),
                                     QStringLiteral("无法写入文件：%1").arg(err));
            return;
        }
        // 同目录再导出一份缺陷明细，便于直接用 Excel 做缺陷类型统计
        QString detailPath = file;
        detailPath.replace(QStringLiteral(".csv"), QStringLiteral("_缺陷明细.csv"));
        QString detailErr;
        int defectRows = 0;
        for (const HistoryRecord &r : rows)
            defectRows += r.defects.size();
        QString detailNote;
        if (defectRows > 0 && HistoryStore::exportDefectsCsv(rows, detailPath, &detailErr)) {
            detailNote = QStringLiteral("\n缺陷明细 %1 条：\n%2")
                             .arg(defectRows).arg(QDir::toNativeSeparators(detailPath));
        } else if (defectRows > 0) {
            detailNote = QStringLiteral("\n（缺陷明细导出失败：%1）").arg(detailErr);
        }
        NoticeDialog::showNotice(this, QStringLiteral("导出完成"),
                                 QStringLiteral("已导出 %1 条检测记录到：\n%2%3")
                                     .arg(rows.size())
                                     .arg(QDir::toNativeSeparators(file))
                                     .arg(detailNote));
    });
    connect(m_cameraTabs, &QTabBar::currentChanged, this, [this](int) {
        if (m_currentRow >= 0 && m_currentRow < m_rows.size())
            showRecord(m_rows.at(m_currentRow));
    });

    return queryBar;
}

// ------------------------------------------------------------ 左：记录表

QWidget *HistoryPage::buildLeftPanel()
{
    auto *left = new QWidget(this);
    auto *lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);

    // 设计稿筛选条：蓝色细边框容器 +「筛选选项」+ 5 个复选框（切图勾选框）
    auto *chipsBar = new QWidget(left);
    chipsBar->setObjectName("histFilterBar");
    chipsBar->setFixedHeight(44);
    auto *cb = new QHBoxLayout(chipsBar);
    cb->setContentsMargins(14, 0, 10, 0);
    cb->setSpacing(22);
    auto *chipsCaption = new QLabel(QStringLiteral("筛选选项"), chipsBar);
    chipsCaption->setObjectName("sectionCaption");
    cb->addWidget(chipsCaption);
    cb->addSpacing(2);

    for (int i = 0; i < kDefectNames.size(); ++i) {
        auto *chip = new QCheckBox(QStringLiteral("%1(0)").arg(kDefectNames.at(i)), chipsBar);
        chip->setObjectName("histFilterChip");
        chip->setChecked(false);   // 默认不勾选 = 全部类别
        chip->setCursor(Qt::PointingHandCursor);
        chip->setToolTip(QStringLiteral("勾选筛选「%1」，可多选；全部不选表示不限类别")
                             .arg(defectFullName(kDefectNames.at(i))));
        connect(chip, &QCheckBox::toggled, this, [this](bool) { applyQuery(); });
        cb->addWidget(chip);
        m_chips.append(chip);
    }
    cb->addStretch();
    lv->addWidget(chipsBar);

    m_table = new QTableWidget(0, 6, left);
    m_table->setObjectName("historyTable");
    m_table->setHorizontalHeaderLabels({QStringLiteral("序列"), QStringLiteral("检测时间"),
                                        QStringLiteral("Glass ID"), QStringLiteral("结果"),
                                        QStringLiteral("缺陷总数"), QStringLiteral("操作")});
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(35);
    m_table->horizontalHeader()->setFixedHeight(32);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(true);
    m_table->setFocusPolicy(Qt::NoFocus);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    for (int c : {0, 1, 3, 4, 5})
        m_table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

    // 设计稿：点击搜索出的检测记录 → 呈现选中态，右侧展示该记录的具体信息
    connect(m_table, &QTableWidget::cellClicked, this, [this](int row, int col) {
        if (row < 0 || row >= m_rows.size())
            return;
        m_currentRow = row;
        m_table->selectRow(row);
        showRecord(m_rows.at(row));
        // 「操作」列的「查看详情」：直接把拼接大图放大查看
        if (col == 5)
            openStitchedPreview(m_rows.at(row));
    });

    lv->addWidget(m_table, 1);
    return left;
}

// ------------------------------------------------------- 右：拼接图 + 缺陷

QWidget *HistoryPage::buildRightPanel()
{
    auto *right = new QWidget(this);
    auto *rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(8);

    m_canvas = new CanvasWidget(right);
    m_canvas->setGridVisible(false);
    m_canvas->setPlaceholderText(QStringLiteral("选择左侧记录查看拼接大图"));
    rv->addWidget(m_canvas, 40);

    // 缺陷列表
    auto *listFrame = new QWidget(right);
    listFrame->setObjectName("sectionFrame");
    auto *lf = new QVBoxLayout(listFrame);
    lf->setContentsMargins(0, 0, 0, 0);
    lf->setSpacing(0);

    auto *listHead = new QWidget(listFrame);
    listHead->setObjectName("bandHeader");
    listHead->setFixedHeight(30);
    auto *lh = new QHBoxLayout(listHead);
    lh->setContentsMargins(14, 0, 14, 0);
    m_listTitle = new QLabel(QStringLiteral("缺陷列表 (<span style='color:#F76900'>0</span>)"),
                             listHead);
    m_listTitle->setObjectName("sectionTitle");
    m_listTitle->setTextFormat(Qt::RichText);
    lh->addWidget(m_listTitle);
    lh->addStretch();
    lf->addWidget(listHead);

    m_defectTable = new QTableWidget(0, 10, listFrame);
    m_defectTable->setObjectName("defectTable");
    m_defectTable->setHorizontalHeaderLabels({
        QStringLiteral("缺陷名"), QStringLiteral("相机"),
        QStringLiteral("像素X"), QStringLiteral("像素Y"),
        QStringLiteral("像素宽"), QStringLiteral("像素高"),
        QStringLiteral("物理X(mm)"), QStringLiteral("物理Y(mm)"),
        QStringLiteral("物理宽(mm)"), QStringLiteral("物理高(mm)")});
    m_defectTable->verticalHeader()->setVisible(false);
    m_defectTable->verticalHeader()->setDefaultSectionSize(30);
    m_defectTable->horizontalHeader()->setFixedHeight(28);
    m_defectTable->horizontalHeader()->setHighlightSections(false);
    m_defectTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_defectTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_defectTable->setAlternatingRowColors(true);
    m_defectTable->setShowGrid(true);
    m_defectTable->setFocusPolicy(Qt::NoFocus);
    m_defectTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_defectTable->setSelectionMode(QAbstractItemView::SingleSelection);
    // 缺陷列表 ↔ 缺陷图像 双向高亮
    connect(m_defectTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (row < 0 || row >= m_shownDefects.size())
            return;
        // 点到的缺陷不在当前 3 格窗口内时，窗口跟着滑过去
        if (row < m_thumbOffset)
            m_thumbOffset = row;
        else if (row >= m_thumbOffset + m_thumbs.size())
            m_thumbOffset = row - m_thumbs.size() + 1;
        refreshThumbs();
        if (m_canvas)
            m_canvas->setActiveMarker(row);
    });
    lf->addWidget(m_defectTable, 1);
    rv->addWidget(listFrame, 35);

    // 缺陷图像
    auto *imagesFrame = new QWidget(right);
    imagesFrame->setObjectName("sectionFrame");
    auto *ifv = new QVBoxLayout(imagesFrame);
    ifv->setContentsMargins(0, 0, 0, 0);
    ifv->setSpacing(0);

    // 设计稿：卡片直接贴面板，无「缺陷图像」标题带
    auto *cells = new QWidget(imagesFrame);
    auto *ch = new QHBoxLayout(cells);
    ch->setContentsMargins(14, 12, 14, 12);
    ch->setSpacing(4);
    for (int i = 0; i < 3; ++i) {
        auto *thumb = new DefectThumb(cells);
        thumb->setAutoExclusive(true);
        thumb->setVisible(false);
        connect(thumb, &DefectThumb::clicked, this, [this, i]() {
            const int row = m_thumbOffset + i;
            if (row < m_defectTable->rowCount())
                m_defectTable->selectRow(row);
            if (m_canvas)
                m_canvas->setActiveMarker(row);
        });
        // 左右滑动切换缺陷图片（触屏 / 鼠标拖拽均可）
        connect(thumb, &DefectThumb::swiped, this, &HistoryPage::stepThumb);
        ch->addWidget(thumb, 1);
        m_thumbs.append(thumb);
    }
    ifv->addWidget(cells, 1);
    rv->addWidget(imagesFrame, 25);

    return right;
}

// ------------------------------------------------------------------ 查询

QDateTime HistoryPage::rangeStart() const
{
    if (!m_range)
        return QDateTime::currentDateTime().addDays(-7);

    const QDateTime now = QDateTime::currentDateTime();
    switch (m_range->currentIndex()) {
    case 0: {   // 今天
        QDateTime today = now;
        today.setTime(QTime(0, 0, 0));
        return today;
    }
    case 1:
        return now.addDays(-7);
    case 2:
        return now.addMonths(-1);
    case 3:
        return now.addMonths(-3);
    default:
        return m_startEdit ? m_startEdit->dateTime() : now.addDays(-7);
    }
}

QDateTime HistoryPage::rangeEnd() const
{
    if (!m_range)
        return QDateTime::currentDateTime();
    if (m_range->currentIndex() == 4)
        return m_endEdit ? m_endEdit->dateTime() : QDateTime::currentDateTime();
    return QDateTime::currentDateTime();
}

int HistoryPage::chipSelectedCount() const
{
    int n = 0;
    for (QCheckBox *chip : m_chips) {
        if (chip && chip->isChecked())
            ++n;
    }
    return n;
}

QVector<HistoryRecord> HistoryPage::filtered() const
{
    QVector<HistoryRecord> out;
    const QDateTime from = rangeStart();
    const QDateTime to = rangeEnd();
    const bool anyChip = chipSelectedCount() > 0;
    const QString key = m_keyword ? m_keyword->text().trimmed() : QString();

    for (const HistoryRecord &r : HistoryStore::instance().records()) {
        if (r.time < from || r.time > to)
            continue;
        // 关键字：Glass ID / 结果 / 缺陷名 任一命中即可
        if (!key.isEmpty()) {
            bool hit = r.glassId.contains(key, Qt::CaseInsensitive)
                || r.verdict.contains(key, Qt::CaseInsensitive)
                || r.trigger.contains(key, Qt::CaseInsensitive);
            for (const HistoryDefect &d : r.defects) {
                if (defectFullName(d.name).contains(key, Qt::CaseInsensitive)) {
                    hit = true;
                    break;
                }
            }
            if (!hit)
                continue;
        }
        if (anyChip) {
            bool hit = false;
            for (int i = 0; i < m_chips.size(); ++i) {
                if (m_chips.at(i)->isChecked() && recordHasDefect(r, kDefectNames.at(i))) {
                    hit = true;
                    break;
                }
            }
            if (!hit)
                continue;
        }
        out.append(r);
    }
    return out;
}

void HistoryPage::refreshChipCounts()
{
    const QDateTime from = rangeStart();
    const QDateTime to = rangeEnd();
    const QVector<HistoryRecord> &all = HistoryStore::instance().records();

    for (int i = 0; i < m_chips.size(); ++i) {
        int count = 0;
        for (const HistoryRecord &r : all) {
            if (r.time < from || r.time > to)
                continue;
            if (recordHasDefect(r, kDefectNames.at(i)))
                ++count;
        }
        m_chips.at(i)->setText(QStringLiteral("%1(%2)").arg(kDefectNames.at(i)).arg(count));
    }
}

void HistoryPage::applyQuery()
{
    m_rows = filtered();
    m_currentRow = -1;

    if (m_table) {
        m_table->setRowCount(0);
        for (int i = 0; i < m_rows.size(); ++i) {
            const HistoryRecord &r = m_rows.at(i);
            m_table->insertRow(i);
            m_table->setItem(i, 0, makeItem(QStringLiteral("%1").arg(
                r.seq > 0 ? r.seq : i + 1, 2, 10, QLatin1Char('0'))));
            m_table->setItem(i, 1, makeItem(r.time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
            m_table->setItem(i, 2, makeItem(r.glassId, QColor(), Qt::AlignLeft | Qt::AlignVCenter));
            const bool ng = r.verdict == QStringLiteral("NG");
            m_table->setItem(i, 3, makeItem(r.verdict, ng ? QColor("#E0603F") : QColor("#3AA76D")));
            m_table->setItem(i, 4, makeItem(QString::number(r.defectCount)));
            m_table->setItem(i, 5, makeItem(QStringLiteral("查看详情"), QColor("#F0A05A")));
        }
    }

    refreshChipCounts();

    if (m_rows.isEmpty()) {
        clearDetail();
        return;
    }
    // 默认选中第一条，右侧直接给出该记录详情
    m_currentRow = 0;
    if (m_table)
        m_table->selectRow(0);
    showRecord(m_rows.first());
}

void HistoryPage::reload()
{
    // 结束时间仍是自动值（用户没改过）时推进到当前，
    // 否则刚好在检测完成后打开历史页，新记录会落在查询范围右边界之外而看不到。
    if (m_endEdit) {
        const QDateTime now = QDateTime::currentDateTime();
        if (!m_autoEnd.isValid() || m_endEdit->dateTime() == m_autoEnd) {
            m_endEdit->setDateTime(now);
            m_autoEnd = now;
        }
    }
    applyQuery();
}

void HistoryPage::clearDetail()
{
    m_shownDefects.clear();
    m_stitchedImage = QImage();
    m_thumbOffset = 0;
    if (m_listTitle)
        m_listTitle->setText(QStringLiteral("缺陷列表 (<span style='color:#F76900'>0</span>)"));
    if (m_defectTable)
        m_defectTable->setRowCount(0);
    if (m_canvas) {
        m_canvas->clearDefectMarkers();
        m_canvas->setPixmap(QPixmap());
        m_canvas->setPlaceholderText(QStringLiteral("选择左侧记录查看拼接大图"));
    }
    for (DefectThumb *t : m_thumbs) {
        t->setThumb(QPixmap());
        t->setTitle(QString());
        t->setChecked(false);
        t->setVisible(false);
    }
}

void HistoryPage::showRecord(const HistoryRecord &record)
{
    // 相机页签：只展示该相机下的缺陷（拼接图为整片，不受影响）
    QString camera = (m_cameraTabs && m_cameraTabs->currentIndex() == 1)
        ? QStringLiteral("CAM 2")
        : QStringLiteral("CAM 1");

    // 当前页签没有该记录的缺陷时，自动切到有缺陷的那台相机（一条记录只属于一台相机），
    // 否则「缺陷列表(0)」会让人以为记录没有缺陷。
    auto countFor = [&record](const QString &cam) {
        int n = 0;
        for (const HistoryDefect &d : record.defects) {
            if (d.camera.isEmpty() || d.camera == cam)
                ++n;
        }
        return n;
    };
    if (countFor(camera) == 0 && !record.defects.isEmpty()) {
        for (const HistoryDefect &d : record.defects) {
            const QString other = d.camera.isEmpty() ? QStringLiteral("CAM 1") : d.camera;
            if (other != camera && countFor(other) > 0) {
                camera = other;
                if (m_cameraTabs) {
                    const int idx = (other == QStringLiteral("CAM 2")) ? 1 : 0;
                    if (m_cameraTabs->currentIndex() != idx) {
                        const QSignalBlocker blocker(m_cameraTabs);
                        m_cameraTabs->setCurrentIndex(idx);
                    }
                }
                break;
            }
        }
    }

    // ---- 拼接大图 ----
    QImage stitched;
    const QString stitchedFile = HistoryStore::instance().resolvePath(record.stitchedPath);
    stitched = loadStitched(stitchedFile);
    if (m_canvas) {
        if (stitched.isNull()) {
            m_canvas->setPixmap(QPixmap());
            m_canvas->setPlaceholderText(QStringLiteral("该记录的拼接大图文件已不存在"));
            m_canvas->clearDefectMarkers();
        } else {
            m_canvas->setPixmap(QPixmap::fromImage(stitched));
            QVector<CanvasWidget::DefectMarker> markers;
            for (const HistoryDefect &d : record.defects) {
                CanvasWidget::DefectMarker mk;
                mk.box = d.box;
                mk.name = defectFullName(d.name);
                mk.color = QColor("#F76900");
                markers.append(mk);
            }
            m_canvas->setDefectMarkers(markers);
            m_canvas->setActiveMarker(-1);
            m_canvas->fitToWindow();
        }
    }

    // ---- 缺陷列表 ----
    QVector<HistoryDefect> shown;
    for (const HistoryDefect &d : record.defects) {
        if (camera.isEmpty() || d.camera.isEmpty() || d.camera == camera)
            shown.append(d);
    }
    if (m_listTitle) {
        m_listTitle->setText(
            record.unreliable && shown.isEmpty()
                ? QStringLiteral("缺陷列表 (<span style='color:#F76900'>0</span>)"
                                 "<span style='color:#F76900'> · 检测异常</span>")
                : QStringLiteral("缺陷列表 (<span style='color:#F76900'>%1</span>)").arg(shown.size()));
    }
    if (m_defectTable) {
        m_defectTable->setRowCount(0);
        for (int i = 0; i < shown.size(); ++i) {
            const HistoryDefect &d = shown.at(i);
            m_defectTable->insertRow(i);
            auto cell = [this, i](int col, const QString &v) {
                m_defectTable->setItem(i, col, new QTableWidgetItem(v));
            };
            cell(0, defectFullName(d.name));
            cell(1, d.camera.isEmpty() ? QStringLiteral("CAM 1") : d.camera);
            cell(2, QString::number(d.box.x(), 'f', 0));
            cell(3, QString::number(d.box.y(), 'f', 0));
            cell(4, QString::number(d.box.width(), 'f', 0));
            cell(5, QString::number(d.box.height(), 'f', 0));
            cell(6, QString::number(d.physX, 'f', 2));
            cell(7, QString::number(d.physY, 'f', 2));
            cell(8, QString::number(d.physW, 'f', 2));
            cell(9, QString::number(d.physH, 'f', 2));
        }
        // NG 但没有任何缺陷框：说明是检测异常，不能让人误以为「有缺陷但列表没显示」
        if (shown.isEmpty() && record.unreliable) {
            m_defectTable->insertRow(0);
            m_defectTable->setItem(0, 0,
                new QTableWidgetItem(QStringLiteral("检测异常（结果不可信）")));
            m_defectTable->setItem(0, 1, new QTableWidgetItem(camera));
            const QString reason = record.issue.isEmpty()
                                       ? QStringLiteral("流程模块执行失败，详见日志") : record.issue;
            for (int col = 2; col < m_defectTable->columnCount(); ++col)
                m_defectTable->setItem(0, col, new QTableWidgetItem(col == 2 ? reason : QString()));
        }
    }

    // ---- 缺陷图像：从拼接图按缺陷框裁切，最多 3 张 ----
    m_shownDefects = shown;
    m_stitchedImage = stitched;
    m_thumbOffset = 0;
    refreshThumbs();
}

void HistoryPage::openStitchedPreview(const HistoryRecord &record)
{
    const QString file = HistoryStore::instance().resolvePath(record.stitchedPath);
    const QImage image = loadStitched(file);
    if (image.isNull()) {
        NoticeDialog::showNotice(this, QStringLiteral("查看详情"),
                                 QStringLiteral("该记录的拼接大图文件已不存在：\n%1")
                                     .arg(QDir::toNativeSeparators(file)));
        return;
    }
    PicturePreviewDialog dlg(QStringLiteral("%1 · %2 · 缺陷 %3")
                                 .arg(record.time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                                      record.glassId)
                                 .arg(record.defectCount),
                             image, this);
    dlg.exec();
}

// 重绘缺陷小图 3 格：窗口起点随滑动/选中行移动，缺陷多于 3 条时可左右滑动翻看
void HistoryPage::refreshThumbs()
{
    const int cells = m_thumbs.size();
    const int total = m_shownDefects.size();
    m_thumbOffset = qBound(0, m_thumbOffset, qMax(0, total - cells));

    int selected = m_defectTable ? m_defectTable->currentRow() : -1;
    if (selected < 0 && total > 0)
        selected = 0;
    if (selected >= total)
        selected = total > 0 ? 0 : -1;

    for (int i = 0; i < cells; ++i) {
        DefectThumb *thumb = m_thumbs.at(i);
        const int idx = m_thumbOffset + i;
        if (idx < total) {
            const HistoryDefect &d = m_shownDefects.at(idx);
            if (!m_stitchedImage.isNull()) {
                const int cx = static_cast<int>(d.box.center().x());
                const int cy = static_cast<int>(d.box.center().y());
                const int w = qMax(60, static_cast<int>(d.box.width()) * 3);
                const int h = qMax(60, static_cast<int>(d.box.height()) * 3);
                const QRect crop(cx - w / 2, cy - h / 2, w, h);
                const QImage sub = m_stitchedImage.copy(crop.intersected(m_stitchedImage.rect()));
                thumb->setThumb(QPixmap::fromImage(sub));
            } else {
                // 拼接图丢失时退化显示缺陷名
                thumb->setThumb(QPixmap());
            }
            thumb->setTitle(defectFullName(d.name));
            thumb->setCamera(d.camera.isEmpty() ? QStringLiteral("CAM 1") : d.camera);
            thumb->setChecked(idx == selected);
            thumb->setVisible(true);
        } else {
            thumb->setThumb(QPixmap());
            thumb->setTitle(QString());
            thumb->setChecked(false);
            thumb->setVisible(false);
        }
    }
}

// 缺陷小图左右滑动：切到上一条/下一条缺陷，必要时滚动 3 格窗口
void HistoryPage::stepThumb(int direction)
{
    const int total = m_shownDefects.size();
    if (total <= 1 || !m_defectTable)
        return;

    int row = m_defectTable->currentRow();
    if (row < 0 || row >= total)
        row = qBound(0, m_thumbOffset, total - 1);
    const int target = qBound(0, row + direction, total - 1);
    if (target == row)
        return;

    if (target < m_thumbOffset)
        m_thumbOffset = target;
    else if (target >= m_thumbOffset + m_thumbs.size())
        m_thumbOffset = target - m_thumbs.size() + 1;

    m_defectTable->selectRow(target);
    refreshThumbs();
    if (m_canvas)
        m_canvas->setActiveMarker(target);
}

void HistoryPage::setUiReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    // 查询/查看不受限；导出会写文件，Operator 权限下禁用
    if (m_exportBtn) {
        m_exportBtn->setEnabled(!readOnly);
        m_exportBtn->setToolTip(readOnly
                                    ? QStringLiteral("当前权限仅可查看，无法导出数据")
                                    : QString());
    }
}
