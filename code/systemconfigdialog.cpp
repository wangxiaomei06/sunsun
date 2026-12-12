#include "systemconfigdialog.h"
#include "appconfig.h"
#include "appsettings.h"
#include "dialogframe.h"
#include "theme.h"
#include "userstore.h"
#include "widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

constexpr int kLabelWidth = 108;
constexpr int kFieldWidth = 200;

QWidget *fieldRow(const QString &text, QWidget *field, int labelWidth = kLabelWidth)
{
    auto *row = new QWidget;
    // 统一行高：下拉框/数值框/路径行高度不同时，标签基线与行距会跟着抖，
    // 固定 34px 行高后所有标签左对齐、垂直居中，行距也统一。
    row->setFixedHeight(34);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(12);

    auto *label = new QLabel(text);
    label->setObjectName("formLabel");
    label->setFixedWidth(labelWidth);
    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    label->setWordWrap(false);

    h->addWidget(label, 0, Qt::AlignVCenter);
    h->addWidget(field, 0, Qt::AlignVCenter);
    h->addStretch();
    return row;
}

QLabel *sectionTitle(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName("groupTitle");
    return label;
}

QWidget *pathRow(const QString &defaultPath, int fieldWidth = kFieldWidth)
{
    auto *holder = new QWidget;
    auto *h = new QHBoxLayout(holder);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(8);

    auto *edit = new QLineEdit(defaultPath);
    edit->setFixedWidth(fieldWidth);
    edit->setToolTip(defaultPath);
    auto *pick = new QPushButton;
    pick->setObjectName(QStringLiteral("imgPickBtn"));
    pick->setFixedSize(80, 32);
    pick->setToolTip(QStringLiteral("选取"));
    pick->setCursor(Qt::PointingHandCursor);

    h->addWidget(edit);
    h->addWidget(pick);
    h->addStretch();
    return holder;
}

// 目录选择行：文本框 + 「选取」按钮（真正打开目录选择框）。
// placeholder 用来说明「留空时的默认目录」，选中的路径回填到 outEdit。
QWidget *dirPathRow(const QString &value, QLineEdit **outEdit,
                    const QString &caption, const QString &placeholder,
                    int fieldWidth = kFieldWidth)
{
    auto *holder = new QWidget;
    auto *h = new QHBoxLayout(holder);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(8);

    auto *edit = new QLineEdit(value);
    edit->setFixedWidth(fieldWidth);
    edit->setToolTip(value.isEmpty() ? placeholder : value);
    edit->setPlaceholderText(placeholder);
    auto *pick = new QPushButton;
    pick->setObjectName(QStringLiteral("imgPickBtn"));
    pick->setFixedSize(80, 32);
    pick->setToolTip(QStringLiteral("选取"));
    pick->setCursor(Qt::PointingHandCursor);

    QObject::connect(pick, &QPushButton::clicked, holder, [edit, caption]() {
        QString startDir = QDir::fromNativeSeparators(edit->text().trimmed());
        if (!startDir.isEmpty()) {
            const QFileInfo fi(startDir);
            if (!fi.isAbsolute())
                startDir = QDir(QCoreApplication::applicationDirPath()).filePath(startDir);
        }
        if (startDir.isEmpty() || !QFileInfo(startDir).isDir())
            startDir = QCoreApplication::applicationDirPath();
        const QString dir = QFileDialog::getExistingDirectory(nullptr, caption, startDir);
        if (!dir.isEmpty()) {
            edit->setText(QDir::toNativeSeparators(dir));
            edit->setToolTip(edit->text());
        }
    });

    h->addWidget(edit);
    h->addWidget(pick);
    h->addStretch();
    if (outEdit)
        *outEdit = edit;
    return holder;
}

// 选中文件后回填的路径行（图像源方案文件 / DL模型文件用）
QWidget *filePathRow(const QString &value, QLineEdit **outEdit,
                     const QString &caption, const QString &filter,
                     int fieldWidth = kFieldWidth,
                     const QString &placeholder = QStringLiteral("留空则不启用图像源"))
{
    auto *holder = new QWidget;
    auto *h = new QHBoxLayout(holder);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(8);

    auto *edit = new QLineEdit(value);
    edit->setFixedWidth(fieldWidth);
    edit->setToolTip(value);
    edit->setPlaceholderText(placeholder);
    auto *pick = new QPushButton;
    pick->setObjectName(QStringLiteral("imgPickBtn"));
    pick->setFixedSize(80, 32);
    pick->setToolTip(QStringLiteral("选取"));
    pick->setCursor(Qt::PointingHandCursor);

    QObject::connect(pick, &QPushButton::clicked, holder, [edit, caption, filter]() {
        // 起始目录：已有合法路径取所在目录，否则退回 exe 同目录
        QString startDir = QFileInfo(edit->text()).absolutePath();
        if (startDir.isEmpty() || !QFileInfo::exists(startDir))
            startDir = QCoreApplication::applicationDirPath();
        const QString file = QFileDialog::getOpenFileName(
            nullptr, caption, startDir, filter);
        if (!file.isEmpty())
            edit->setText(QDir::toNativeSeparators(file));
    });

    h->addWidget(edit);
    h->addWidget(pick);
    h->addStretch();
    if (outEdit)
        *outEdit = edit;
    return holder;
}

// 数值框 + 框外单位（设计稿口径：单位单独一列，不用 suffix 挤在框里）
QWidget *unitField(QSpinBox *spin, const QString &unit)
{
    auto *holder = new QWidget;
    auto *h = new QHBoxLayout(holder);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);

    spin->setFixedWidth(kFieldWidth);
    auto *unitLabel = new QLabel(unit);
    unitLabel->setObjectName("unitLabel");

    h->addWidget(spin, 0, Qt::AlignVCenter);
    h->addWidget(unitLabel, 0, Qt::AlignVCenter);
    h->addStretch();
    return holder;
}

} // namespace

SystemConfigDialog::SystemConfigDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("系统配置"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(840, 600);
    setStyleSheet(theme::light());

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---------- 标题栏（与设计稿一致：2px 橙线 + 浅灰标题行） ----------
    root->addWidget(new DialogTitleBar(this, QStringLiteral("系统配置")));

    // ---------- 主体：左侧竖排页签 + 内容 ----------
    auto *body = new QWidget(this);
    body->setObjectName("configBody");
    auto *bh = new QHBoxLayout(body);
    bh->setContentsMargins(0, 0, 0, 0);
    bh->setSpacing(0);

    m_nav = new QListWidget(body);
    m_nav->setObjectName("configNav");
    m_nav->setFixedWidth(96);
    m_nav->addItems({QStringLiteral("系统"), QStringLiteral("存图"),
                     QStringLiteral("日志"), QStringLiteral("方案"),
                     QStringLiteral("通讯")});
    m_nav->setCurrentRow(0);

    m_stack = new QStackedWidget(body);
    m_stack->setObjectName("configStack");
    m_stack->addWidget(pageSystem());
    m_stack->addWidget(pageSaveImage());
    m_stack->addWidget(pageLog());
    m_stack->addWidget(pageScheme());
    m_stack->addWidget(pageComm());

    connect(m_nav, &QListWidget::currentRowChanged,
            m_stack, &QStackedWidget::setCurrentIndex);

    bh->addWidget(m_nav);
    bh->addWidget(m_stack, 1);
    root->addWidget(body, 1);

    // ---------- 底部按钮 ----------
    auto *footer = new QWidget(this);
    footer->setObjectName("dlgFooter");
    footer->setFixedHeight(36);
    auto *fhl = new QHBoxLayout(footer);
    fhl->setContentsMargins(12, 4, 12, 4);
    fhl->setSpacing(8);

    auto *ok = new QPushButton(footer);
    auto *cancel = new QPushButton(footer);
    ok->setObjectName(QStringLiteral("imgOkBtn"));
    cancel->setObjectName(QStringLiteral("imgCancelBtn"));
    ok->setToolTip(QStringLiteral("确定"));
    cancel->setToolTip(QStringLiteral("取消"));
    ok->setFixedSize(118, 32);
    cancel->setFixedSize(118, 32);
    ok->setCursor(Qt::PointingHandCursor);
    cancel->setCursor(Qt::PointingHandCursor);
    m_okBtn = ok;
    m_cancelBtn = cancel;

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(ok, &QPushButton::clicked, this, [this]() {
        if (m_readOnly) {   // 只读模式不落盘
            reject();
            return;
        }
        // 模型文件存在性检查：相对路径以 exe 目录为基准
        if (m_modelEdit) {
            const QString raw = m_modelEdit->text().trimmed();
            if (!raw.isEmpty()) {
                const QString abs = QFileInfo(raw).isAbsolute()
                    ? raw
                    : QDir(QCoreApplication::applicationDirPath()).filePath(raw);
                if (!QFile::exists(abs)) {
                    const auto ret = QMessageBox::question(
                        this, QStringLiteral("模型文件"),
                        QStringLiteral("模型文件不存在：\n%1\n\n是否仍保存该路径？")
                            .arg(QDir::toNativeSeparators(abs)),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                    if (ret != QMessageBox::Yes)
                        return;
                }
            }
        }
        saveVmSettings();
        saveCommSettings();
        saveSystemSettings();
        saveSaveImageSettings();
        saveLogSettings();
        saveVisionSettings();
        accept();
    });

    fhl->addStretch();
    fhl->addWidget(ok);
    fhl->addWidget(cancel);
    root->addWidget(footer);
}

void SystemConfigDialog::setVisionParams(const VisionParams &params)
{
    if (m_edgeSpin)
        m_edgeSpin->setValue(qBound(0, params.edgeThreshold, 255));
    if (m_filterSpin)
        m_filterSpin->setValue(qBound(1, params.filterSize, 31));
    if (m_thresholdCombo)
        m_thresholdCombo->setCurrentIndex(qBound(0, params.thresholdMode, 2));
    if (m_polarityCombo)
        m_polarityCombo->setCurrentIndex(qBound(0, params.polarity, 1));
    if (m_lowSpin)
        m_lowSpin->setValue(qBound(0, params.lowThreshold, 255));
}

void SystemConfigDialog::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    if (!readOnly || !m_stack)
        return;

    // 内容区所有可编辑控件置灰，页签仍可切换查看
    // 注意：自绘开关 ToggleSwitch 继承自 QAbstractButton，需按基类判断才能禁用
    for (QWidget *w : m_stack->findChildren<QWidget *>()) {
        bool disable = false;
        if (qobject_cast<QLineEdit *>(w) || qobject_cast<QComboBox *>(w)
            || qobject_cast<QSpinBox *>(w))
            disable = true;
        else if (qobject_cast<QAbstractButton *>(w))
            disable = true;

        if (!disable)
            continue;
        w->setEnabled(false);
        // 控件内联样式优先于弹窗级样式表，这里直接压灰文字
        if (qobject_cast<ToggleSwitch *>(w))
            continue;   // 自绘控件在 paintEvent 内处理禁用配色
        w->setStyleSheet(QStringLiteral("color:#9A9A9A;"));
    }

    // 禁用态配色（QSS 的 color 会覆盖 palette，需显式声明）
    setStyleSheet(theme::light() + QStringLiteral(
        "QLineEdit:disabled{color:#9A9A9A;background:#F7F7F7;border-color:#E3E3E3;}"
        "QComboBox:disabled{color:#9A9A9A;background:#F7F7F7;border-color:#E3E3E3;}"
        "QSpinBox:disabled{color:#9A9A9A;background:#F7F7F7;border-color:#E3E3E3;}"
        "QPushButton:disabled{color:#B9B9B9;background:#F4F4F4;border-color:#E5E5E5;}"
        "QCheckBox:disabled{color:#9A9A9A;}"));

    // 页脚：确定 → 关闭，取消隐藏，并提示当前权限
    if (m_okBtn) {
        disconnect(m_okBtn, nullptr, this, nullptr);
        m_okBtn->setText(QStringLiteral("关闭"));
        m_okBtn->setObjectName(QString());
        m_okBtn->setFixedSize(80, 26);
        m_okBtn->style()->unpolish(m_okBtn);
        m_okBtn->style()->polish(m_okBtn);
        connect(m_okBtn, &QPushButton::clicked, this, &QDialog::reject);
    }
    if (m_cancelBtn)
        m_cancelBtn->setVisible(false);

    if (m_okBtn) {
        if (auto *footer = m_okBtn->parentWidget()) {
            if (auto *layout = qobject_cast<QHBoxLayout *>(footer->layout())) {
                auto *hint = new QLabel(
                    QStringLiteral("当前用户权限（%1）仅可查看配置参数，无法修改")
                        .arg(userRoleKey(UserStore::instance().currentRole())),
                    footer);
                hint->setStyleSheet(QStringLiteral("color:#B0711A;font-size:11px;"));
                layout->insertWidget(0, hint);
            }
        }
    }
}

QWidget *SystemConfigDialog::pageSystem()
{
    auto *page = new QWidget;
    page->setObjectName("configPage");

    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(28, 20, 28, 20);
    v->setSpacing(6);

    auto *titleEdit = new QLineEdit(cfg::uiTitle());
    titleEdit->setFixedWidth(kFieldWidth);
    titleEdit->setMaxLength(24);
    titleEdit->setToolTip(QStringLiteral("顶栏左侧显示的软件标题，确定后立即生效"));
    m_titleEdit = titleEdit;
    v->addWidget(sectionTitle(QStringLiteral("基本设置")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("左上角软件标题"), titleEdit));
    v->addSpacing(16);

    // CSV 目录：历史查询「数据导出」的默认输出目录；留空 = res 根目录
    auto *csvRow = dirPathRow(cfg::csvDir(), &m_csvDirEdit,
                              QStringLiteral("选择 CSV 导出目录"),
                              QStringLiteral("留空 = 结果目录（res）"));
    m_csvDirEdit->setToolTip(QStringLiteral("历史查询「数据导出」默认打开这个目录"));
    v->addWidget(sectionTitle(QStringLiteral("目录设置")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("CSV文件目录"), csvRow));
    v->addSpacing(16);

    auto *maximize = new QCheckBox(QStringLiteral("最大化"));
    maximize->setChecked(cfg::startMaximized());
    maximize->setToolTip(QStringLiteral("勾选后下次启动直接最大化显示"));
    m_maximizeCheck = maximize;
    v->addWidget(sectionTitle(QStringLiteral("显示设置")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("界面初始大小"), maximize));
    v->addSpacing(16);

    auto *autoStart = new ToggleSwitch;
    autoStart->setChecked(cfg::autoStart());
    autoStart->setToolTip(QStringLiteral("写入注册表 HKCU\\...\\Run，开机自动启动本程序"));
    m_autoStartSwitch = autoStart;
    v->addWidget(sectionTitle(QStringLiteral("软件启动设置")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("自启动"), autoStart));
    v->addSpacing(16);

    auto *dbClean = new ToggleSwitch;
    dbClean->setChecked(cfg::dbAutoClean());
    dbClean->setToolTip(QStringLiteral("启动时按「存图 → 清理条件」的保留天数清理历史记录与拼接图"));
    m_dbCleanSwitch = dbClean;
    v->addWidget(sectionTitle(QStringLiteral("数据库删除设置")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("启用"), dbClean));


    v->addStretch();
    return page;
}

QWidget *SystemConfigDialog::pageSaveImage()
{
    auto *content = new QWidget;
    content->setObjectName("configPage");

    auto *v = new QVBoxLayout(content);
    v->setContentsMargins(28, 14, 22, 12);
    v->setSpacing(2);

    // ---- 存图设置：一行一个开关（设计稿不并排，靠纵向滚动容纳）----
    v->addWidget(sectionTitle(QStringLiteral("存图设置")));
    v->addSpacing(2);

    auto switchRow = [](const QString &text, bool on, ToggleSwitch **out, const QString &tip) {
        auto *sw = new ToggleSwitch;
        sw->setChecked(on);
        sw->setToolTip(tip);
        if (out)
            *out = sw;
        return fieldRow(text, sw);
    };
    v->addWidget(switchRow(QStringLiteral("OK原图"), cfg::saveOkOrigin(), &m_saveOkOrigin,
                           QStringLiteral("合格片是否保存拼接原图")));
    v->addWidget(switchRow(QStringLiteral("NG原图"), cfg::saveNgOrigin(), &m_saveNgOrigin,
                           QStringLiteral("不合格片是否按缺陷类别保存拼接原图")));
    v->addWidget(switchRow(QStringLiteral("OK渲染图"), cfg::saveOkRender(), &m_saveOkRender,
                           QStringLiteral("合格片是否另存一份带框渲染图")));
    v->addWidget(switchRow(QStringLiteral("NG渲染图"), cfg::saveNgRender(), &m_saveNgRender,
                           QStringLiteral("不合格片是否另存一份带框渲染图")));
    v->addSpacing(8);

    auto *originRatio = new QSpinBox;
    originRatio->setRange(1, 100);
    originRatio->setValue(cfg::originQuality());
    originRatio->setToolTip(QStringLiteral("原图 JPEG 质量（越大越清晰、体积越大）"));
    m_originQuality = originRatio;
    v->addWidget(fieldRow(QStringLiteral("原图压缩比"),
                          unitField(originRatio, QStringLiteral("%"))));

    auto *renderRatio = new QSpinBox;
    renderRatio->setRange(1, 100);
    renderRatio->setValue(cfg::renderQuality());
    renderRatio->setToolTip(QStringLiteral("渲染图 JPEG 质量"));
    m_renderQuality = renderRatio;
    v->addWidget(fieldRow(QStringLiteral("渲染图压缩比"),
                          unitField(renderRatio, QStringLiteral("%"))));
    v->addSpacing(10);

    // ---- 保存路径：留空 = res 下默认子目录；填绝对路径则存到指定目录 ----
    v->addWidget(sectionTitle(QStringLiteral("保存路径")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("OK原图"),
                          dirPathRow(cfg::saveDir("save/okOriginDir", QString()),
                                     &m_okOriginDir, QStringLiteral("选择 OK 原图目录"),
                                     QStringLiteral("默认 res/OK"))));
    v->addWidget(fieldRow(QStringLiteral("NG原图"),
                          dirPathRow(cfg::saveDir("save/ngOriginDir", QString()),
                                     &m_ngOriginDir, QStringLiteral("选择 NG 原图目录"),
                                     QStringLiteral("默认 res/NG/<缺陷类别>"))));
    v->addWidget(fieldRow(QStringLiteral("OK渲染图"),
                          dirPathRow(cfg::saveDir("save/okRenderDir", QString()),
                                     &m_okRenderDir, QStringLiteral("选择 OK 渲染图目录"),
                                     QStringLiteral("默认 res/OK/渲染"))));
    v->addWidget(fieldRow(QStringLiteral("NG渲染图"),
                          dirPathRow(cfg::saveDir("save/ngRenderDir", QString()),
                                     &m_ngRenderDir, QStringLiteral("选择 NG 渲染图目录"),
                                     QStringLiteral("默认 res/NG/渲染"))));
    v->addSpacing(10);

    // ---- 存图清除条件设置：严格按设计稿，单列、单位在框外、无说明小字 ----
    v->addWidget(sectionTitle(QStringLiteral("存图清除条件设置")));
    v->addSpacing(2);

    auto *cleanEnable = new ToggleSwitch;
    cleanEnable->setChecked(cfg::cleanEnabled());
    cleanEnable->setToolTip(QStringLiteral("启动时按下面的保留天数 / 磁盘剩余空间删除旧结果图"));
    m_cleanEnable = cleanEnable;
    v->addWidget(fieldRow(QStringLiteral("启用"), cleanEnable));

    auto makeSpin = [](int lo, int hi, int value, const QString &tip) {
        auto *spin = new QSpinBox;
        spin->setRange(lo, hi);
        spin->setValue(value);
        spin->setToolTip(tip);
        return spin;
    };

    m_okKeepDays = makeSpin(1, 3650, cfg::okKeepDays(),
                            QStringLiteral("超过该天数的 OK 原图在启动时删除"));
    v->addWidget(fieldRow(QStringLiteral("OK原图保留"),
                          unitField(m_okKeepDays, QStringLiteral("天"))));

    m_ngKeepDays = makeSpin(1, 3650, cfg::ngKeepDays(),
                            QStringLiteral("超过该天数的 NG 原图在启动时删除"));
    v->addWidget(fieldRow(QStringLiteral("NG原图保留"),
                          unitField(m_ngKeepDays, QStringLiteral("天"))));

    m_okRenderKeepDays = makeSpin(1, 3650, cfg::okRenderKeepDays(),
                                  QStringLiteral("超过该天数的 OK 渲染图在启动时删除"));
    v->addWidget(fieldRow(QStringLiteral("OK渲染图保留"),
                          unitField(m_okRenderKeepDays, QStringLiteral("天"))));

    m_ngRenderKeepDays = makeSpin(1, 3650, cfg::ngRenderKeepDays(),
                                  QStringLiteral("超过该天数的 NG 渲染图在启动时删除"));
    v->addWidget(fieldRow(QStringLiteral("NG渲染图保留"),
                          unitField(m_ngRenderKeepDays, QStringLiteral("天"))));

    m_diskFree = makeSpin(0, 10000, cfg::cleanDiskFreeGb(),
                          QStringLiteral("结果盘剩余空间低于该值时，从最旧的结果图开始删"));
    v->addWidget(fieldRow(QStringLiteral("硬盘保留"),
                          unitField(m_diskFree, QStringLiteral("GB"))));

    v->addStretch();

    // 内容高于可视区，统一用纵向滚动条（不再靠并排控件压缩高度）
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);
    return scroll;
}

QWidget *SystemConfigDialog::pageLog()
{
    auto *page = new QWidget;
    page->setObjectName("configPage");

    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(28, 20, 28, 20);
    v->setSpacing(6);

    v->addWidget(sectionTitle(QStringLiteral("记录类型")));
    v->addSpacing(2);

    auto *typeRow = new QWidget;
    auto *th = new QHBoxLayout(typeRow);
    th->setContentsMargins(0, 0, 0, 0);
    th->setSpacing(22);
    const QVector<QPair<QString, bool>> logTypes = {
        {QStringLiteral("Info"),  cfg::logLevelEnabled(QStringLiteral("信息"))},
        {QStringLiteral("Error"), cfg::logLevelEnabled(QStringLiteral("错误"))},
        {QStringLiteral("Debug"), cfg::logLevelEnabled(QStringLiteral("调试"))},
        {QStringLiteral("Warn"),  cfg::logLevelEnabled(QStringLiteral("警告"))}
    };
    m_logChecks.clear();
    for (const auto &type : logTypes) {
        auto *check = new QCheckBox(type.first);
        check->setChecked(type.second);
        check->setToolTip(QStringLiteral("勾选后该级别的日志写入日志文件"));
        th->addWidget(check);
        m_logChecks.append(check);
    }
    th->addStretch();
    v->addWidget(fieldRow(QStringLiteral("日志类型"), typeRow));
    v->addSpacing(16);

    v->addWidget(sectionTitle(QStringLiteral("存储路径")));
    v->addSpacing(2);
    v->addWidget(fieldRow(QStringLiteral("日志文件目录"),
                          dirPathRow(cfg::logDirRaw(), &m_logDirEdit,
                                     QStringLiteral("选择日志目录"),
                                     QStringLiteral("默认 res/log"))));
    v->addSpacing(16);

    v->addWidget(sectionTitle(QStringLiteral("清理条件")));
    v->addSpacing(2);
    auto *cleanEnable = new ToggleSwitch;
    cleanEnable->setChecked(cfg::cleanEnabled());
    cleanEnable->setToolTip(QStringLiteral("启动时按保留天数清理日志文件"));
    m_logCleanEnable = cleanEnable;
    v->addWidget(fieldRow(QStringLiteral("启用"), cleanEnable));

    auto *keepDays = new QSpinBox;
    keepDays->setRange(1, 365);
    keepDays->setValue(cfg::logKeepDays());
    m_logKeepDays = keepDays;
    v->addWidget(fieldRow(QStringLiteral("日志保留"),
                          unitField(keepDays, QStringLiteral("天"))));

    auto *logDiskFree = new QSpinBox;
    logDiskFree->setRange(0, 10000);
    logDiskFree->setValue(cfg::logDiskFreeGb());
    m_logDiskFree = logDiskFree;
    v->addWidget(fieldRow(QStringLiteral("硬盘保留"),
                          unitField(logDiskFree, QStringLiteral("GB"))));


    v->addStretch();
    return page;
}

QWidget *SystemConfigDialog::pageScheme()
{
    auto *page = new QWidget;
    page->setObjectName("configPage");

    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(28, 18, 28, 18);
    v->setSpacing(2);

    // 设计稿：整页只有「模型参数」一块，一行一个参数，行末带链式按钮
    v->addWidget(sectionTitle(QStringLiteral("模型参数")));
    v->addSpacing(4);

    QWidget *modelRow = filePathRow(
        appSettings()->value(QStringLiteral("detect/modelPath")).toString(),
        &m_modelEdit,
        QStringLiteral("选择缺陷检测模型文件"),
        QStringLiteral("VM DL 模型 (*.mvbonnx *.mdl *.onnx *.engine *.bin);;所有文件 (*)"),
        kFieldWidth,
        QStringLiteral("留空则用方案自带模型"));
    m_modelEdit->setToolTip(m_modelEdit->text());
    connect(m_modelEdit, &QLineEdit::textChanged, m_modelEdit, [this](const QString &text) {
        m_modelEdit->setToolTip(text);
    });
    v->addWidget(fieldRow(QStringLiteral("模型文件"), modelRow));

    // 参数行：标签 + 输入控件 + 链式按钮（链图标 = 回读方案内该组参数的真值）
    auto paramRow = [this](const QString &text, QWidget *field) {
        auto *row = new QWidget;
        row->setFixedHeight(36);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(8);

        auto *label = new QLabel(text);
        label->setObjectName("formLabel");
        label->setFixedWidth(kLabelWidth);
        label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

        auto *link = new QToolButton(row);
        link->setObjectName("visionLink");
        link->setFixedSize(26, 26);
        link->setIcon(QIcon(uiPixmap(QStringLiteral("link_toggle.png"))));
        link->setIconSize(QSize(26, 26));
        link->setCursor(Qt::PointingHandCursor);
        link->setToolTip(QStringLiteral("按方案内当前值重新读取这一组参数"));
        connect(link, &QToolButton::clicked, this,
                [this]() { Q_EMIT visionReloadRequested(); });

        h->addWidget(label, 0, Qt::AlignVCenter);
        h->addWidget(field, 0, Qt::AlignVCenter);
        h->addWidget(link, 0, Qt::AlignVCenter);
        h->addStretch();
        return row;
    };

    const VisionParams vp = cfg::visionParams();

    auto *edge = new QSpinBox;
    edge->setRange(0, 255);
    edge->setValue(vp.edgeThreshold);
    edge->setFixedWidth(kFieldWidth);
    edge->setToolTip(QStringLiteral("写入方案内「矩形检测」的边缘阈值，点确定即生效"));
    m_edgeSpin = edge;
    v->addWidget(paramRow(QStringLiteral("边缘阈值"), edge));

    auto *filter = new QSpinBox;
    filter->setRange(1, 31);
    filter->setValue(vp.filterSize);
    filter->setFixedWidth(kFieldWidth);
    filter->setToolTip(QStringLiteral("写入方案内「图像滤波」的核尺寸（宽高同值）"));
    m_filterSpin = filter;
    v->addWidget(paramRow(QStringLiteral("滤波尺寸"), filter));

    auto *thresholdMode = new LightCombo;
    thresholdMode->addItems({QStringLiteral("固定阈值"), QStringLiteral("自动阈值"),
                             QStringLiteral("相对阈值")});
    thresholdMode->setCurrentIndex(qBound(0, vp.thresholdMode, 2));
    thresholdMode->setFixedWidth(kFieldWidth);
    thresholdMode->setArrowPixmap(uiPixmap(QStringLiteral("combo_corner.png")));
    thresholdMode->setToolTip(QStringLiteral("固定 = 硬阈值；自动 = OTSU；相对 = 均值"));
    m_thresholdCombo = thresholdMode;
    v->addWidget(paramRow(QStringLiteral("阈值方式"), thresholdMode));

    auto *polarity = new LightCombo;
    polarity->addItems({QStringLiteral("由白到黑"), QStringLiteral("由黑到白")});
    polarity->setCurrentIndex(qBound(0, vp.polarity, 1));
    polarity->setFixedWidth(kFieldWidth);
    polarity->setArrowPixmap(uiPixmap(QStringLiteral("combo_corner.png")));
    polarity->setToolTip(QStringLiteral("由白到黑 = 目标比背景暗；由黑到白 = 目标比背景亮"));
    m_polarityCombo = polarity;
    v->addWidget(paramRow(QStringLiteral("极性"), polarity));

    auto *lowThreshold = new QSpinBox;
    lowThreshold->setRange(0, 255);
    lowThreshold->setValue(vp.lowThreshold);
    lowThreshold->setFixedWidth(kFieldWidth);
    lowThreshold->setToolTip(QStringLiteral("写入方案内「图像二值化」的低阈值"));
    m_lowSpin = lowThreshold;
    v->addWidget(paramRow(QStringLiteral("低阈值"), lowThreshold));

    v->addStretch();
    return page;
}

QWidget *SystemConfigDialog::pageComm()
{
    // 对应设计稿「三、通讯设置」+ 在线模式时序图：
    //   上位机与 PLC/MES 通过 TCP 交换触发信号，触发后由本软件跑 VM 方案并回传结果。
    auto *page = new QWidget;
    page->setObjectName("configPage");

    auto *content = new QWidget;
    auto *v = new QVBoxLayout(content);
    v->setContentsMargins(28, 20, 28, 20);
    v->setSpacing(8);

    v->addWidget(sectionTitle(QStringLiteral("通讯方式")));
    v->addSpacing(2);

    m_commMode = new LightCombo;
    m_commMode->setObjectName(QStringLiteral("commModeCombo"));
    m_commMode->addItems({QStringLiteral("关闭"), QStringLiteral("服务端（等 PLC 接入）"),
                          QStringLiteral("客户端（主动连 PLC）")});
    m_commMode->setFixedWidth(kFieldWidth);
    m_commMode->setCurrentIndex(0);
    v->addWidget(fieldRow(QStringLiteral("通讯模式"), m_commMode));

    m_commPort = new QSpinBox;
    m_commPort->setObjectName(QStringLiteral("commPortSpin"));
    m_commPort->setRange(1, 65535);
    m_commPort->setValue(8000);
    m_commPort->setFixedWidth(140);
    v->addWidget(fieldRow(QStringLiteral("端口"), m_commPort));

    m_commHost = new QLineEdit(QStringLiteral("127.0.0.1"));
    m_commHost->setObjectName(QStringLiteral("commHostEdit"));
    m_commHost->setFixedWidth(kFieldWidth);
    m_commHost->setPlaceholderText(QStringLiteral("PLC / 网关 IP"));
    m_hostRow = fieldRow(QStringLiteral("远端 IP"), m_commHost);
    v->addWidget(m_hostRow);

    m_commLocalOnly = new ToggleSwitch;
    m_commLocalOnly->setChecked(true);
    m_localRow = fieldRow(QStringLiteral("仅本机"), m_commLocalOnly);
    v->addWidget(m_localRow);

    m_commTrigger = new QLineEdit(QStringLiteral("TRIG"));
    m_commTrigger->setObjectName(QStringLiteral("commTriggerEdit"));
    m_commTrigger->setFixedWidth(kFieldWidth);
    m_commTrigger->setPlaceholderText(QStringLiteral("留空表示任意报文都触发"));
    v->addWidget(fieldRow(QStringLiteral("触发指令"), m_commTrigger));

    v->addSpacing(14);

    // 在线模式的图像来源：相机采集帧落地目录（通讯触发时从这里取帧送检测）
    v->addWidget(sectionTitle(QStringLiteral("在线图像源")));
    v->addSpacing(2);

    auto *capRow = new QWidget;
    auto *ch = new QHBoxLayout(capRow);
    ch->setContentsMargins(0, 0, 0, 0);
    ch->setSpacing(8);
    m_captureDirEdit = new QLineEdit(appSettings()
                                         ->value(QStringLiteral("online/captureDir"))
                                         .toString());
    m_captureDirEdit->setObjectName(QStringLiteral("captureDirEdit"));
    m_captureDirEdit->setFixedWidth(280);
    m_captureDirEdit->setPlaceholderText(QStringLiteral("相机采集帧落地目录，留空则取本地列表"));
    auto *capPick = new QPushButton;
    capPick->setObjectName(QStringLiteral("imgPickBtn"));
    capPick->setFixedSize(80, 32);
    capPick->setToolTip(QStringLiteral("选取"));
    capPick->setCursor(Qt::PointingHandCursor);
    QObject::connect(capPick, &QPushButton::clicked, capRow, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            nullptr, QStringLiteral("选择相机采集帧目录"),
            m_captureDirEdit->text().isEmpty() ? QString()
                                               : m_captureDirEdit->text());
        if (!dir.isEmpty())
            m_captureDirEdit->setText(QDir::toNativeSeparators(dir));
    });
    ch->addWidget(m_captureDirEdit);
    ch->addWidget(capPick);
    ch->addStretch();
    v->addWidget(fieldRow(QStringLiteral("采集帧目录"), capRow));

    v->addStretch();

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);

    // 读取已保存的配置回填界面
    QSettings *cfg = appSettings();
    m_commMode->setCurrentIndex(qBound(0, cfg->value(QStringLiteral("comm/mode"), 0).toInt(), 2));
    m_commPort->setValue(cfg->value(QStringLiteral("comm/port"), 8000).toInt());
    m_commHost->setText(cfg->value(QStringLiteral("comm/host"), QStringLiteral("127.0.0.1")).toString());
    m_commTrigger->setText(cfg->value(QStringLiteral("comm/triggerCommand"), QStringLiteral("TRIG")).toString());
    m_commLocalOnly->setChecked(cfg->value(QStringLiteral("comm/localOnly"), true).toBool());

    connect(m_commMode, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { syncCommRows(); });
    syncCommRows();

    return scroll;
}

// 服务端模式看「仅本机」，客户端模式看「远端 IP」，关闭时两组都灰掉
void SystemConfigDialog::syncCommRows()
{
    if (!m_commMode)
        return;
    const int mode = m_commMode->currentIndex();
    const bool on = mode != 0;
    const bool server = mode == 1;

    if (m_hostRow)
        m_hostRow->setVisible(mode == 2);   // 仅客户端模式需要远端 IP
    if (m_localRow)
        m_localRow->setVisible(mode == 1);  // 仅服务端模式需要「仅本机」
    if (m_commPort)
        m_commPort->setEnabled(on);
    if (m_commHost)
        m_commHost->setEnabled(mode == 2);
    if (m_commLocalOnly)
        m_commLocalOnly->setEnabled(server);
    if (m_commTrigger)
        m_commTrigger->setEnabled(on);
    if (m_captureDirEdit)
        m_captureDirEdit->setEnabled(on);
}

void SystemConfigDialog::saveCommSettings()
{
    if (!m_commMode)
        return;

    QSettings *cfg = appSettings();
    cfg->setValue(QStringLiteral("comm/mode"), m_commMode->currentIndex());
    cfg->setValue(QStringLiteral("comm/port"), m_commPort->value());
    cfg->setValue(QStringLiteral("comm/host"), m_commHost->text().trimmed());
    cfg->setValue(QStringLiteral("comm/triggerCommand"), m_commTrigger->text());
    cfg->setValue(QStringLiteral("comm/localOnly"), m_commLocalOnly->isChecked());
    cfg->setValue(QStringLiteral("online/captureDir"),
                  QDir::fromNativeSeparators(m_captureDirEdit->text().trimmed()));
    cfg->sync();

    emit commSettingsChanged();
}

// ---------------------------------------------------------------------------
// 保存图像源配置（QSettings: SunSun/vm/*）；图像源模块本身已移除，
// 这里仅保留表单的存取，供后续自有实现读取。
// ---------------------------------------------------------------------------
void SystemConfigDialog::saveVmSettings()
{
    // 方案页按设计稿只保留「模型参数」：方案文件 / 图像源模块已从界面移除，
    // 这里不再覆盖 vm/solutionPath 等历史键，只写模型路径。
    if (!m_modelEdit)
        return;
    // DL目标检测模型文件：统一存正斜杠；相对路径在运行期以 exe 目录为基准解析
    const QString model = QDir::fromNativeSeparators(m_modelEdit->text().trimmed());
    appSettings()->setValue(QStringLiteral("detect/modelPath"), model);
    appSettings()->sync();
    Q_EMIT modelPathChanged(model);
}

// ---------------------------------------------------------------------------
// 系统页：标题 / CSV 目录 / 最大化 / 自启动 / 数据库清理
// ---------------------------------------------------------------------------
void SystemConfigDialog::saveSystemSettings()
{
    QSettings *s = appSettings();
    if (m_titleEdit) {
        const QString title = m_titleEdit->text().trimmed();
        s->setValue(QStringLiteral("ui/title"),
                    title.isEmpty() ? QStringLiteral("光伏组件外观检测系统") : title);
    }
    if (m_csvDirEdit)
        s->setValue(QStringLiteral("paths/csvDir"),
                    QDir::fromNativeSeparators(m_csvDirEdit->text().trimmed()));
    if (m_maximizeCheck)
        s->setValue(QStringLiteral("ui/startMaximized"), m_maximizeCheck->isChecked());
    if (m_dbCleanSwitch)
        s->setValue(QStringLiteral("db/autoClean"), m_dbCleanSwitch->isChecked());

    if (m_autoStartSwitch) {
        const bool on = m_autoStartSwitch->isChecked();
        s->setValue(QStringLiteral("startup/autoStart"), on);
#ifdef Q_OS_WIN
        // 绿色部署的自启动：只写当前用户的 Run 键，不需要管理员权限
        QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                      QSettings::NativeFormat);
        const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        if (on)
            run.setValue(QStringLiteral("SunSun"), QStringLiteral("\"%1\"").arg(exe));
        else
            run.remove(QStringLiteral("SunSun"));
        run.sync();
#endif
    }
    s->sync();
    Q_EMIT uiSettingsChanged();
}

// ---------------------------------------------------------------------------
// 存图页：四个存图开关 / 两个压缩比 / 四个保存目录 / 清理条件
// ---------------------------------------------------------------------------
void SystemConfigDialog::saveSaveImageSettings()
{
    QSettings *s = appSettings();
    if (m_saveOkOrigin) s->setValue(QStringLiteral("save/okOrigin"), m_saveOkOrigin->isChecked());
    if (m_saveOkRender) s->setValue(QStringLiteral("save/okRender"), m_saveOkRender->isChecked());
    if (m_saveNgOrigin) s->setValue(QStringLiteral("save/ngOrigin"), m_saveNgOrigin->isChecked());
    if (m_saveNgRender) s->setValue(QStringLiteral("save/ngRender"), m_saveNgRender->isChecked());
    if (m_originQuality)
        s->setValue(QStringLiteral("save/originQuality"), m_originQuality->value());
    if (m_renderQuality)
        s->setValue(QStringLiteral("save/renderQuality"), m_renderQuality->value());

    auto storeDir = [s](const char *key, QLineEdit *edit) {
        if (!edit)
            return;
        s->setValue(QString::fromLatin1(key),
                    QDir::fromNativeSeparators(edit->text().trimmed()));
    };
    storeDir("save/okOriginDir", m_okOriginDir);
    storeDir("save/ngOriginDir", m_ngOriginDir);
    storeDir("save/okRenderDir", m_okRenderDir);
    storeDir("save/ngRenderDir", m_ngRenderDir);

    if (m_cleanEnable) s->setValue(QStringLiteral("clean/enabled"), m_cleanEnable->isChecked());
    if (m_okKeepDays)  s->setValue(QStringLiteral("clean/okDays"), m_okKeepDays->value());
    if (m_ngKeepDays)  s->setValue(QStringLiteral("clean/ngDays"), m_ngKeepDays->value());
    if (m_okRenderKeepDays)
        s->setValue(QStringLiteral("clean/okRenderDays"), m_okRenderKeepDays->value());
    if (m_ngRenderKeepDays)
        s->setValue(QStringLiteral("clean/ngRenderDays"), m_ngRenderKeepDays->value());
    if (m_diskFree)    s->setValue(QStringLiteral("clean/diskFreeGb"), m_diskFree->value());
    s->sync();
    Q_EMIT uiSettingsChanged();
}

// ---------------------------------------------------------------------------
// 日志页：级别 / 目录 / 清理条件
// ---------------------------------------------------------------------------
void SystemConfigDialog::saveLogSettings()
{
    QSettings *s = appSettings();
    // m_logChecks 顺序与构造时一致：Info / Error / Debug / Warn
    const char *keys[] = {"log/info", "log/error", "log/debug", "log/warn"};
    for (int i = 0; i < m_logChecks.size() && i < 4; ++i)
        s->setValue(QString::fromLatin1(keys[i]), m_logChecks.at(i)->isChecked());

    if (m_logDirEdit)
        s->setValue(QStringLiteral("log/dir"),
                    QDir::fromNativeSeparators(m_logDirEdit->text().trimmed()));
    if (m_logCleanEnable)
        s->setValue(QStringLiteral("log/cleanEnabled"), m_logCleanEnable->isChecked());
    if (m_logKeepDays)
        s->setValue(QStringLiteral("log/keepDays"), m_logKeepDays->value());
    if (m_logDiskFree)
        s->setValue(QStringLiteral("log/diskFreeGb"), m_logDiskFree->value());
    s->sync();
}

// ---------------------------------------------------------------------------
// 方案页：视觉参数（写配置 + 通知主窗口立刻写进方案模块）
// ---------------------------------------------------------------------------
void SystemConfigDialog::saveVisionSettings()
{
    if (!m_edgeSpin || !m_filterSpin || !m_thresholdCombo || !m_polarityCombo || !m_lowSpin)
        return;
    VisionParams p;
    p.edgeThreshold = m_edgeSpin->value();
    p.filterSize    = m_filterSpin->value();
    p.thresholdMode = m_thresholdCombo->currentIndex();
    p.polarity      = m_polarityCombo->currentIndex();
    p.lowThreshold  = m_lowSpin->value();
    cfg::setVisionParams(p);
    Q_EMIT visionParamsChanged();
}
