#include "mainwindow.h"

#include "appsettings.h"
#include "commchannel.h"
#include "detectioncontroller.h"
#include "dialogs.h"
#include "historypage.h"
#include "historystore.h"
#include "maininterface.h"
#include "appconfig.h"
#include "systemconfigdialog.h"
#include "userstore.h"
#include "widgets.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStorageInfo>
#include <QThread>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#endif

namespace {

// 递归删除 dir 下修改时间早于 cutoff 的文件，返回删除数量
int deleteFilesOlderThan(const QString &dir, const QDateTime &cutoff)
{
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        return 0;
    int removed = 0;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        if (fi.lastModified() < cutoff) {
            if (QFile::remove(path))
                ++removed;
        }
    }
    return removed;
}

// 收集 dir 下所有文件（按修改时间升序），用于按磁盘空间清理
void collectFiles(const QString &dir, QList<QFileInfo> *out)
{
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        return;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        out->append(QFileInfo(path));
    }
}

qint64 availableGb(const QString &path)
{
    QStorageInfo info(path);
    if (!info.isValid())
        return -1;
    return info.bytesAvailable() / (1024LL * 1024 * 1024);
}

// 顶栏窗口控制按钮：按设计稿尺寸自绘「− □ ×」，
// 不再用文字字形，避免不同字体下大小不一致。
class WinGlyphButton : public QPushButton
{
public:
    enum Glyph { MinGlyph, MaxGlyph, CloseGlyph };

    WinGlyphButton(Glyph glyph, QWidget *parent = nullptr)
        : QPushButton(parent), m_glyph(glyph)
    {
        setObjectName(glyph == CloseGlyph ? QStringLiteral("winCloseButton")
                                          : QStringLiteral("winControlButton"));
        setCursor(Qt::PointingHandCursor);
        // 设计稿：窗口控制热区 45×45（顶栏 56 高，垂直居中）
        setFixedSize(45, 45);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPushButton::paintEvent(event);   // 先由样式表绘制悬停/按下背景

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor color = isEnabled() ? QColor(0xD8, 0xD8, 0xD8)
                                         : QColor(0x6B, 0x70, 0x78);
        QPen pen(color);
        const QPointF c = QRectF(rect()).center();

        if (m_glyph == MinGlyph) {
            // 设计稿：最小化为 18.3×4.2 的粗圆头横线
            pen.setWidthF(4.2);
            pen.setCapStyle(Qt::RoundCap);
            p.setPen(pen);
            p.drawLine(QPointF(c.x() - 9.1, c.y()), QPointF(c.x() + 9.1, c.y()));
            return;
        }

        pen.setWidthF(1.7);
        p.setPen(pen);
        if (m_glyph == MaxGlyph)
            p.drawRect(QRectF(c.x() - 8.45, c.y() - 8.45, 16.9, 16.9));
        else {
            p.drawLine(QPointF(c.x() - 8.45, c.y() - 8.45), QPointF(c.x() + 8.45, c.y() + 8.45));
            p.drawLine(QPointF(c.x() + 8.45, c.y() - 8.45), QPointF(c.x() - 8.45, c.y() + 8.45));
        }
    }

private:
    Glyph m_glyph;
};

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName("mainWindow");
    setWindowTitle(QStringLiteral("光伏组件外观检测系统"));
    // 无边框：系统蓝色标题栏/边框移除，窗口控制按钮移到自绘顶栏内
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);

    auto *central = new QWidget(this);
    central->setObjectName("centralRoot");

    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // 窗口最顶端 2px 橙色渐隐条（UI 稿的签名元素）
    auto *accent = new QLabel(central);
    accent->setObjectName("accentBar");
    accent->setFixedHeight(2);
    v->addWidget(accent);

    v->addWidget(buildTopBar());

    m_stack = new QStackedWidget(central);
    m_main = new MainInterface(m_stack);
    m_history = new HistoryPage(m_stack);
    m_stack->addWidget(m_main);
    m_stack->addWidget(m_history);
    v->addWidget(m_stack, 1);

    setCentralWidget(central);

    buildStatusBar();

    connect(m_main, &MainInterface::productionRequested,
            this, &MainWindow::openProduction);
    // 在线/离线模式切换：同步状态栏（设计稿时序图的模式差异）
    connect(m_main, &MainInterface::runModeChanged, this, [this](bool offline) {
        if (offline) {
            setCameraStatusLabel(QStringLiteral("未使用（离线）"), false);
        } else {
            setCameraStatusLabel(QStringLiteral("待采集"), false);
        }
    });

    setMinimumSize(1280, 760);

    initDetection();
    initComm();

    // 历史查询数据源：与检测结果落盘同根目录，检测完成即刷新
    {
        HistoryStore &hs = HistoryStore::instance();
        hs.setRoot(m_detection ? m_detection->resRoot() : QString());
        connect(&hs, &HistoryStore::changed, this, [this]() {
            if (m_history)
                m_history->reload();
        });
        if (m_history)
            m_history->reload();
    }

    // 用户权限：加载账户并按当前登录用户刷新可编辑范围
    UserStore &store = UserStore::instance();
    store.load();
    if (store.currentUserName().isEmpty() && !store.users().isEmpty())
        store.setCurrentUser(store.users().first().name);
    connect(&store, &UserStore::currentUserChanged, this, &MainWindow::applyPermissions);
    connect(&store, &UserStore::usersChanged, this, &MainWindow::applyPermissions);
    applyPermissions();

    // 系统配置里保存过的界面设置（标题/最大化）先套上，再按保留策略做一次启动清理
    applyUiSettings();
    runStartupCleanup();
}

// 顶栏标题等界面级设置：配置改动后立即生效，不必重启
void MainWindow::applyUiSettings()
{
    const QString title = cfg::uiTitle();
    if (m_titleLabel)
        m_titleLabel->setText(title);
    setWindowTitle(title);
#ifdef Q_OS_WIN
    // 自启动项按配置对齐一次，避免用户手动删除注册表后界面仍显示「开」
    if (cfg::autoStart()) {
        QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                      QSettings::NativeFormat);
        const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        if (run.value(QStringLiteral("SunSun")).toString() != QStringLiteral("\"%1\"").arg(exe))
            run.setValue(QStringLiteral("SunSun"), QStringLiteral("\"%1\"").arg(exe));
    }
#endif
}

// 启动清理：历史库（数据库删除开关）+ 结果图（存图清理条件）+ 日志（日志清理条件）
void MainWindow::runStartupCleanup()
{
    const QString resRoot = m_detection
        ? m_detection->resRoot()
        : QCoreApplication::applicationDirPath() + QStringLiteral("/res");

    auto resolveUnderRes = [&](const QString &p) {
        if (p.isEmpty())
            return QString();
        return QFileInfo(p).isAbsolute() ? QDir::cleanPath(p)
                                         : QDir::cleanPath(resRoot + QLatin1Char('/') + p);
    };

    const QDateTime now = QDateTime::currentDateTime();
    QStringList done;

    // 1) 历史记录 + 拼接图：超过保留天数的整条删除
    if (cfg::dbAutoClean()) {
        const int keepDays = qMin(cfg::okKeepDays(), cfg::ngKeepDays());
        const int n = HistoryStore::instance().pruneOlderThan(now.addDays(-keepDays));
        if (n > 0)
            done << QStringLiteral("历史记录 %1 条").arg(n);
    }

    // 2) 结果图：按 OK / NG 各自的保留天数删（原图与渲染图分别按自己的天数），
    //    再按磁盘剩余空间从最旧的删
    if (cfg::cleanEnabled()) {
        int removed = 0;
        removed += deleteFilesOlderThan(resolveUnderRes(cfg::okOriginDir()), now.addDays(-cfg::okKeepDays()));
        removed += deleteFilesOlderThan(resolveUnderRes(cfg::ngOriginDir()), now.addDays(-cfg::ngKeepDays()));
        removed += deleteFilesOlderThan(resolveUnderRes(cfg::okRenderDir()), now.addDays(-cfg::okRenderKeepDays()));
        removed += deleteFilesOlderThan(resolveUnderRes(cfg::ngRenderDir()), now.addDays(-cfg::ngRenderKeepDays()));
        if (removed > 0)
            done << QStringLiteral("结果图 %1 张").arg(removed);

        const qint64 freeGb = availableGb(resRoot);
        const int needGb = cfg::cleanDiskFreeGb();
        if (freeGb >= 0 && needGb > 0 && freeGb < needGb) {
            QList<QFileInfo> files;
            collectFiles(resolveUnderRes(cfg::okOriginDir()), &files);
            collectFiles(resolveUnderRes(cfg::ngOriginDir()), &files);
            collectFiles(resolveUnderRes(cfg::okRenderDir()), &files);
            collectFiles(resolveUnderRes(cfg::ngRenderDir()), &files);
            std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
                return a.lastModified() < b.lastModified();
            });
            int extra = 0;
            for (const QFileInfo &fi : files) {
                if (availableGb(resRoot) >= needGb)
                    break;
                if (QFile::remove(fi.absoluteFilePath()))
                    ++extra;
            }
            if (extra > 0)
                done << QStringLiteral("磁盘不足，追加删图 %1 张").arg(extra);
        }
    }

    // 3) 日志文件：按保留天数 / 磁盘剩余清理
    if (cfg::logCleanEnabled()) {
        const QString logPath = resolveUnderRes(cfg::logDir());
        int removed = deleteFilesOlderThan(logPath, now.addDays(-cfg::logKeepDays()));
        const int needGb = cfg::logDiskFreeGb();
        if (needGb > 0 && availableGb(logPath) >= 0 && availableGb(logPath) < needGb) {
            QList<QFileInfo> files;
            collectFiles(logPath, &files);
            std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
                return a.lastModified() < b.lastModified();
            });
            for (const QFileInfo &fi : files) {
                if (availableGb(logPath) >= needGb)
                    break;
                if (QFile::remove(fi.absoluteFilePath()))
                    ++removed;
            }
        }
        if (removed > 0)
            done << QStringLiteral("日志 %1 个").arg(removed);
    }

    if (!done.isEmpty() && m_main)
        m_main->appendStartupNotice(QStringLiteral("启动清理：%1").arg(done.join(QStringLiteral("，"))));
}

MainWindow::~MainWindow()
{
    // 正常关闭时 main() 走 shutdownAndExit()：先等当前片跑完再直接结束进程，
    // 不会执行到这里（详见 main.cpp 里 shutdownAndExit 的说明）。
    // 这里只保留最小收尾：万一有人手动 delete 窗口，至少别让检测继续跑。
    if (m_detection)
        m_detection->cancelAsync();
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    // 顶栏空白处可拖动窗口；子控件（导航/用户/窗口按钮）不拦截
    if (obj == m_topBar) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragging = true;
                m_dragPos = me->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        }
        if (event->type() == QEvent::MouseMove && m_dragging) {
            auto *me = static_cast<QMouseEvent *>(event);
            move(me->globalPosition().toPoint() - m_dragPos);
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease && m_dragging) {
            m_dragging = false;
            return true;
        }
        if (event->type() == QEvent::MouseButtonDblClick) {
            if (isMaximized())
                showNormal();
            else
                showMaximized();
            return true;
        }
    }
    return QMainWindow::eventFilter(obj, event);
}

#ifdef Q_OS_WIN
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    // 无边框后保留边缘拖拽缩放
    if (eventType == "windows_generic_MSG" && message && result && !isMaximized()) {
        auto *msg = static_cast<MSG *>(message);
        if (msg->message == WM_NCHITTEST) {
            const LONG x = GET_X_LPARAM(msg->lParam);
            const LONG y = GET_Y_LPARAM(msg->lParam);
            const QRect rect = frameGeometry();
            constexpr int margin = 8;
            const bool left = x < rect.left() + margin;
            const bool right = x > rect.right() - margin;
            const bool top = y < rect.top() + margin;
            const bool bottom = y > rect.bottom() - margin;

            if (left && top) { *result = HTTOPLEFT; return true; }
            if (right && top) { *result = HTTOPRIGHT; return true; }
            if (left && bottom) { *result = HTBOTTOMLEFT; return true; }
            if (right && bottom) { *result = HTBOTTOMRIGHT; return true; }
            if (left) { *result = HTLEFT; return true; }
            if (right) { *result = HTRIGHT; return true; }
            if (top) { *result = HTTOP; return true; }
            if (bottom) { *result = HTBOTTOM; return true; }
        }
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}
#endif

QWidget *MainWindow::buildTopBar()
{
    auto *bar = new QWidget(this);
    bar->setObjectName("topBar");
    bar->setFixedHeight(56);
    m_topBar = bar;
    bar->installEventFilter(this);

    auto *h = new QHBoxLayout(bar);
    h->setContentsMargins(8, 0, 0, 0);
    h->setSpacing(0);

    auto *logo = new QLabel(bar);
    // 设计稿：logo 54×54
    logo->setPixmap(makeLogoTile(54));
    logo->setFixedSize(54, 54);

    auto *title = new QLabel(cfg::uiTitle(), bar);
    title->setObjectName("appTitle");
    m_titleLabel = title;

    // 设计稿导航项之间无竖分隔线（像素扫描仅见选中高亮块），此处不再插入分隔线

    h->addWidget(logo);
    h->addSpacing(8);
    h->addWidget(title);
    h->addSpacing(20);

    auto *navGroup = new QButtonGroup(this);
    navGroup->setExclusive(true);
    m_navGroup = navGroup;

    auto *mainBtn = new QPushButton(QStringLiteral("主界面"), bar);
    mainBtn->setObjectName("navButton");
    mainBtn->setCheckable(true);
    mainBtn->setChecked(true);
    mainBtn->setFixedSize(137, 56);
    mainBtn->setCursor(Qt::PointingHandCursor);

    auto *historyBtn = new QPushButton(QStringLiteral("历史查询"), bar);
    historyBtn->setObjectName("navButton");
    historyBtn->setCheckable(true);
    historyBtn->setFixedSize(137, 56);
    historyBtn->setCursor(Qt::PointingHandCursor);

    navGroup->addButton(mainBtn, 0);
    navGroup->addButton(historyBtn, 1);
    connect(navGroup, &QButtonGroup::idClicked, this, [this](int id) {
        navigateTo(id);
    });

    auto *configBtn = new QPushButton(QStringLiteral("系统配置"), bar);
    configBtn->setObjectName("navButton");
    configBtn->setFixedSize(137, 56);
    configBtn->setCursor(Qt::PointingHandCursor);
    connect(configBtn, &QPushButton::clicked, this, &MainWindow::openSystemConfig);

    auto *aboutBtn = new QPushButton(QStringLiteral("关于"), bar);
    aboutBtn->setObjectName("navButton");
    aboutBtn->setFixedSize(137, 56);
    aboutBtn->setCursor(Qt::PointingHandCursor);
    connect(aboutBtn, &QPushButton::clicked, this, &MainWindow::openAbout);

    h->addWidget(mainBtn);
    h->addWidget(historyBtn);
    h->addWidget(configBtn);
    h->addWidget(aboutBtn);
    h->addStretch();

    // 管理员菜单：设计稿为「人形+齿轮 + 管理员」整块切图（89×45，按原始尺寸绘制）
    auto *adminBtn = new QToolButton(bar);
    adminBtn->setObjectName("adminImageButton");
    adminBtn->setIcon(uiIcon("top_admin.png"));
    adminBtn->setIconSize(QSize(89, 45));
    adminBtn->setFixedSize(104, 55);
    adminBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    adminBtn->setPopupMode(QToolButton::InstantPopup);
    adminBtn->setCursor(Qt::PointingHandCursor);
    m_userBtn = adminBtn;

    // 当前用户权限徽标（ALL / Engineer / Operator）：设计稿顶栏无该徽标，默认隐藏且不占位
    m_roleLabel = new QLabel(bar);
    m_roleLabel->setFixedHeight(20);
    m_roleLabel->setVisible(false);
    m_roleLabel->setStyleSheet(QStringLiteral(
        "QLabel{color:#E8B07A;border:1px solid #5A4636;border-radius:2px;"
        "padding:0 6px;font-size:11px;}"));

    auto *menu = new QMenu(adminBtn);
    menu->setObjectName(QStringLiteral("adminMenu"));
    // 设计稿（图3）：菜单只有四项，无用户信息行、无分隔线
    QAction *logoutAction = menu->addAction(QStringLiteral("退出用户"));
    QAction *switchAction = menu->addAction(QStringLiteral("切换用户"));
    m_pwdAction = menu->addAction(QStringLiteral("修改密码"));
    m_userAction = menu->addAction(QStringLiteral("用户配置"));
    m_userInfoAction = nullptr;   // 设计稿菜单无「当前用户·权限」行
    adminBtn->setMenu(menu);

    connect(logoutAction, &QAction::triggered, this, &MainWindow::openLogin);
    connect(switchAction, &QAction::triggered, this, &MainWindow::openLogin);
    connect(m_pwdAction, &QAction::triggered, this, &MainWindow::openChangePwd);
    connect(m_userAction, &QAction::triggered, this, &MainWindow::openUserConfig);

    // 设计稿：管理员右侧为圆形仪表盘状态图标（来自图片资源）
    auto *bellBtn = new QToolButton(bar);
    bellBtn->setObjectName("topIconButton");
    bellBtn->setIcon(uiIcon("nav_state_normal.png"));
    bellBtn->setIconSize(QSize(45, 45));   // 图片资源原始尺寸，可见表盘约 27px
    bellBtn->setFixedSize(45, 45);
    bellBtn->setCursor(Qt::PointingHandCursor);
    bellBtn->setToolTip(QStringLiteral("系统状态"));

    h->addWidget(adminBtn);
    h->addSpacing(10);
    h->addWidget(bellBtn);

    // 设计稿：仪表盘与窗口控制之间有一根竖向细线
    auto *topDivider = new QWidget(bar);
    topDivider->setObjectName("topDivider");
    topDivider->setFixedSize(1, 24);
    h->addSpacing(8);
    h->addWidget(topDivider);
    h->addSpacing(8);

    // 自绘窗口控制按钮：替代系统蓝色标题栏上的最小化/最大化/关闭
    auto *minBtn = new WinGlyphButton(WinGlyphButton::MinGlyph, bar);
    minBtn->setToolTip(QStringLiteral("最小化"));
    connect(minBtn, &QPushButton::clicked, this, [this]() { showMinimized(); });

    auto *maxBtn = new WinGlyphButton(WinGlyphButton::MaxGlyph, bar);
    maxBtn->setToolTip(QStringLiteral("最大化 / 还原"));
    connect(maxBtn, &QPushButton::clicked, this, [this]() {
        if (isMaximized())
            showNormal();
        else
            showMaximized();
    });

    auto *closeBtn = new WinGlyphButton(WinGlyphButton::CloseGlyph, bar);
    closeBtn->setToolTip(QStringLiteral("关闭"));
    connect(closeBtn, &QPushButton::clicked, this, [this]() { close(); });

    h->addWidget(minBtn);
    h->addWidget(maxBtn);
    h->addWidget(closeBtn);
    // 设计稿：关闭按钮距窗口右边缘留 12px
    h->addSpacing(12);

    return bar;
}

void MainWindow::buildStatusBar()
{
    auto *bar = statusBar();
    bar->setSizeGripEnabled(false);
    // 设计稿：底栏高 45（1920 画板）→ 1600 窗口下约 38
    bar->setFixedHeight(38);

    auto addItem = [bar](const QString &html) {
        auto *label = new QLabel(html);
        label->setTextFormat(Qt::RichText);
        bar->addWidget(label);

        auto *sep = new QLabel(QStringLiteral("|"));
        sep->setObjectName("statusSep");
        bar->addWidget(sep);
    };

    // 相机/通讯状态做成成员，便于在线模式时序联动实时刷新（设计稿底栏）
    m_cameraStatusLabel = new QLabel;
    m_cameraStatusLabel->setTextFormat(Qt::RichText);
    m_cameraStatusLabel->setText(
        QStringLiteral("相机状态：<span style='color:#E05A4C'>●</span> 未连接"));
    bar->addWidget(m_cameraStatusLabel);
    auto *camSep = new QLabel(QStringLiteral("|"));
    camSep->setObjectName("statusSep");
    bar->addWidget(camSep);

    m_commStatusLabel = new QLabel;
    m_commStatusLabel->setTextFormat(Qt::RichText);
    m_commStatusLabel->setText(
        QStringLiteral("通讯状态：<span style='color:#E05A4C'>●</span> 未连接"));
    bar->addWidget(m_commStatusLabel);
    auto *commSep = new QLabel(QStringLiteral("|"));
    commSep->setObjectName("statusSep");
    bar->addWidget(commSep);

    // 图像源（方案加载）状态：仅保留状态栏布局，图像源模块已移除，等自有图像源接入后驱动
    m_vmStatusLabel = new QLabel;
    m_vmStatusLabel->setTextFormat(Qt::RichText);
    m_vmStatusLabel->setText(
        QStringLiteral("方案加载状态：<span style='color:#8E8E8E'>●</span> 未接入图像源"));
    bar->addWidget(m_vmStatusLabel);

    auto *vmSep = new QLabel(QStringLiteral("|"));
    vmSep->setObjectName("statusSep");
    bar->addWidget(vmSep);

    m_runtimeLabel = new QLabel(QStringLiteral("软件运行时间: 00:00:00"));
    m_runtimeLabel->setTextFormat(Qt::RichText);
    bar->addPermanentWidget(m_runtimeLabel);

    m_uptime = new QTimer(this);
    m_uptime->setInterval(1000);
    connect(m_uptime, &QTimer::timeout, this, [this]() {
        ++m_seconds;
        m_runtimeLabel->setText(QStringLiteral("软件运行时间: %1")
                                    .arg(QTime(0, 0).addSecs(m_seconds).toString("hh:mm:ss")));
    });
    m_uptime->start();
}

void MainWindow::setCameraStatusLabel(const QString &text, bool connected)
{
    if (!m_cameraStatusLabel)
        return;
    m_cameraStatusLabel->setText(
        QStringLiteral("相机状态：<span style='color:%1'>●</span> %2")
            .arg(connected ? QStringLiteral("#0ABF3D") : QStringLiteral("#E05A4C"), text));
    if (m_main)
        m_main->setCameraStatus(text, connected);
}

void MainWindow::setCommStatusLabel(const QString &text, bool connected)
{
    if (!m_commStatusLabel)
        return;
    m_commStatusLabel->setText(
        QStringLiteral("通讯状态：<span style='color:%1'>●</span> %2")
            .arg(connected ? QStringLiteral("#0ABF3D") : QStringLiteral("#E05A4C"), text));
}

void MainWindow::navigateTo(int index)
{
    if (m_stack && index >= 0 && index < m_stack->count())
        m_stack->setCurrentIndex(index);
    // 导航项高亮与实际页面保持一致（程序内切页时也要同步，避免内容已切换但高亮停在原项）
    if (m_navGroup) {
        if (QAbstractButton *btn = m_navGroup->button(index))
            btn->setChecked(true);
    }
    // 切到历史查询时按最新记录重查一次
    if (index == 1 && m_history)
        m_history->reload();
}

void MainWindow::addLocalImages(const QStringList &paths)
{
    if (m_main)
        m_main->addLocalImages(paths);
}

void MainWindow::openSystemConfig()
{
    SystemConfigDialog dialog(this);

    // 检测在后台线程跑时，方案类参数（模型/视觉参数）要写进正在使用的 VM 方案，
    // 必须排队等当前片跑完——那会让对话框假死几秒。这种情况改为：配置值照常保存，
    // 参数写入延后（下次检测前生效），并在主界面日志里说明。
    auto busyGuard = [this](const QString &what) {
        if (!m_detection || !m_detection->isBusy())
            return false;
        if (m_main)
            m_main->appendStartupNotice(
                QStringLiteral("%1：检测正在进行，本次改动已保存，将在下次检测生效")
                    .arg(what));
        return true;
    };

    // 「方案」页回填：用户没主动改过视觉参数时，显示方案里的真实取值，
    // 避免方案被外部替换后界面还拿着上一次的缓存值。
    if (!cfg::visionSynced() && m_detection && !m_detection->isBusy()) {
        VisionParams live;
        if (m_detection->readVisionParams(&live))
            dialog.setVisionParams(live);
    }
    // ALL：可编辑；Engineer / Operator：仅可查看配置参数
    const bool readOnly = !UserStore::instance().canEditSystemConfig();
    if (readOnly)
        dialog.setReadOnly(true);
    // 通讯参数改动后按新配置重建通道（对应在线时序图「配置写入方案 → 等待触发」）
    connect(&dialog, &SystemConfigDialog::commSettingsChanged, this, [this]() {
        restartComm();
    });
    // 模型文件改动后立即应用到当前方案，不需要重启程序
    // （成功/失败都会通过 DetectionController::logMessage 写入主界面日志）
    connect(&dialog, &SystemConfigDialog::modelPathChanged, this,
            [this, busyGuard](const QString &path) {
                if (busyGuard(QStringLiteral("切换缺陷检测模型")))
                    return;
                if (m_detection)
                    m_detection->applyModelPath(path, nullptr);
            });
    // 视觉参数（边缘阈值/滤波尺寸/阈值方式/极性/低阈值）→ 立即写进方案内模块
    connect(&dialog, &SystemConfigDialog::visionParamsChanged, this,
            [this, busyGuard]() {
                if (busyGuard(QStringLiteral("视觉参数写入方案")))
                    return;
                if (m_detection)
                    m_detection->applyVisionParams(cfg::visionParams(), nullptr, nullptr);
            });
    // 方案页行末的链式按钮：放弃本页未保存的修改，按方案内真值重新回填
    connect(&dialog, &SystemConfigDialog::visionReloadRequested, this,
            [this, &dialog, busyGuard]() {
                if (!m_detection)
                    return;
                if (busyGuard(QStringLiteral("从方案重新读取视觉参数")))
                    return;
                VisionParams live;
                if (m_detection->readVisionParams(&live))
                    dialog.setVisionParams(live);
            });
    // 界面/清理类设置：标题、最大化、启动清理开关等
    connect(&dialog, &SystemConfigDialog::uiSettingsChanged, this, [this]() {
        applyUiSettings();
    });
    dialog.exec();
}

// 按当前配置重建通讯通道：停掉旧通道再按新参数起一份
void MainWindow::restartComm()
{
    if (m_comm) {
        m_comm->stop();
        m_comm->deleteLater();
        m_comm = nullptr;
    }
    setCommStatusLabel(QStringLiteral("离线"), false);
    if (m_main)
        m_main->setCommStatus(QStringLiteral("离线"), false);

    initComm();
}

void MainWindow::openAbout()
{
    AboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::openLogin()
{
    LoginDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted) {
        applyPermissions();
        const UserStore &store = UserStore::instance();
        if (m_vmStatusLabel) {
            m_vmStatusLabel->setToolTip(
                QStringLiteral("当前用户：%1（%2）")
                    .arg(store.currentUserName(), userRoleKey(store.currentRole())));
        }
    }
}

void MainWindow::openChangePwd()
{
    ChangePwdDialog dialog(this);
    dialog.exec();
}

void MainWindow::openUserConfig()
{
    UserStore &store = UserStore::instance();
    if (!store.canManageUsers()) {
        NoticeDialog::showNotice(
            this, QStringLiteral("权限不足"),
            QStringLiteral("当前用户「%1」的权限为 %2，无法进入用户配置。\n\n"
                           "用户配置（增删改用户与权限）仅对 ALL 权限开放。")
                .arg(store.currentUserName(), userRoleKey(store.currentRole())));
        return;
    }
    UserConfigDialog dialog(this);
    dialog.exec();
}

void MainWindow::applyPermissions()
{
    UserStore &store = UserStore::instance();
    const UserRole role = store.currentRole();
    const QString name = store.currentUserName();

    // 设计稿：顶栏是整块切图（图标 + 管理员），文字已烘焙进图片，
    // 这里清空控件文字，避免控件文字与切图文字叠加成重影。
    if (m_userBtn) {
        m_userBtn->setText(QString());
        m_userBtn->setToolTip(name.isEmpty()
                                  ? QStringLiteral("管理员")
                                  : QStringLiteral("管理员：%1").arg(name));
    }
    if (m_userInfoAction) {
        const QString who = name.isEmpty() ? QStringLiteral("未登录") : name;
        m_userInfoAction->setText(QStringLiteral("%1 · %2")
                                      .arg(who, userRoleTitle(role)));
        m_userInfoAction->setToolTip(userRoleDescription(role));
    }

    if (m_roleLabel) {
        m_roleLabel->setVisible(false);   // 设计稿顶栏无权限徽标
        m_roleLabel->setText(userRoleKey(role));
        m_roleLabel->setToolTip(userRoleDescription(role));
        // 权限着色：ALL 橙、Engineer 蓝、Operator 灰
        QString color = QStringLiteral("#9AA3AF");
        QString border = QStringLiteral("#4A5158");
        if (role == UserRole::All) {
            color = QStringLiteral("#E8B07A");
            border = QStringLiteral("#5A4636");
        } else if (role == UserRole::Engineer) {
            color = QStringLiteral("#8FB8E0");
            border = QStringLiteral("#3D4C5C");
        }
        m_roleLabel->setStyleSheet(
            QStringLiteral("QLabel{color:%1;border:1px solid %2;border-radius:2px;"
                           "padding:0 6px;font-size:11px;}")
                .arg(color, border));
    }

    // 用户配置入口：仅 ALL 可用
    if (m_userAction) {
        const bool canManage = store.canManageUsers();
        m_userAction->setEnabled(canManage);
        m_userAction->setToolTip(canManage
                                     ? QString()
                                     : QStringLiteral("仅 ALL 权限可管理用户"));
    }

    // 主界面：Operator 仅可查看
    if (m_main)
        m_main->setUiReadOnly(store.isReadOnly());
    // 历史查询：Operator 可查询，禁用导出
    if (m_history)
        m_history->setUiReadOnly(store.isReadOnly());
}

void MainWindow::openProduction()
{
    ProductionDialog dialog(this);
    dialog.exec();
}

void MainWindow::initDetection()
{
    // 检测线程：VM 方案载入、拼接、DL 推理、结果落盘全部在这条线程里执行。
    // 主线程只投递任务、收结果刷界面，检测期间窗口不卡（原来同步调用会冻结 20s+）。
    //
    // SUNSUN_NO_THREAD=1 时退回主线程执行（保留给排查用：对比「有/无线程」两种行为）
    const bool useThread = qEnvironmentVariableIsEmpty("SUNSUN_NO_THREAD");
    if (useThread) {
        m_detectThread = new QThread;   // 不挂 parent：退出时不随窗口销毁
        m_detectThread->setObjectName(QStringLiteral("detection-worker"));
        m_detectThread->start();

        // 无 parent：moveToThread 只对没有父对象的 QObject 生效；
        // 生命周期由 MainWindow 析构时手动收尾（见 ~MainWindow）
        m_detection = new DetectionController;
        m_detection->moveToThread(m_detectThread);
    } else {
        m_detection = new DetectionController(this);
    }

    // 先接上日志再载入方案：方案加载/视觉参数回写过程中的日志也能进主界面
    if (m_main)
        m_main->setDetectionController(m_detection);
    QString err;
    QSettings *settings = appSettings();
    QString solPath = settings->value(QStringLiteral("vm/solutionPath")).toString();
    const QString appDir = QCoreApplication::applicationDirPath();
    // 绿色部署：相对路径基于 exe 目录解析
    if (!solPath.isEmpty() && !QFileInfo(solPath).isAbsolute())
        solPath = QDir::cleanPath(appDir + QStringLiteral("/") + solPath);

    // 默认方案路径：优先使用配置，其次使用 exe 同目录的 001.sol
    QString defaultSol = solPath;
    if (defaultSol.isEmpty() || !QFile::exists(defaultSol)) {
        QStringList candidates;
        candidates << appDir + QStringLiteral("/001.sol")
                   << appDir + QStringLiteral("/../code/001.sol");
        for (const QString &c : candidates) {
            if (QFile::exists(c)) { defaultSol = c; break; }
        }
    }

    if (defaultSol.isEmpty() || !m_detection->loadSolution(defaultSol, &err)) {
        if (m_vmStatusLabel)
            m_vmStatusLabel->setText(
                QStringLiteral("方案加载状态：<span style='color:#E05A4C'>●</span> 未加载（%1）")
                    .arg(err.isEmpty() ? QStringLiteral("请配置方案路径") : err));
        return;
    }

    // 方案就绪：点亮图像源徽标（日志连接已在载入前接好，这里只更新状态）
    if (m_main)
        m_main->setSolutionStatus(QStringLiteral("已加载"), true);
    if (m_vmStatusLabel)
        m_vmStatusLabel->setText(
            QStringLiteral("方案加载状态：<span style='color:#0ABF3D'>●</span> %1")
                .arg(QFileInfo(defaultSol).fileName()));

    // 在线模式图像源：配置可指定相机采集帧落地目录，供通讯触发时取帧检测
    QSettings *captureCfg = appSettings();
    const QString captureDir = captureCfg->value(QStringLiteral("online/captureDir")).toString();
    if (!captureDir.isEmpty() && QFileInfo(captureDir).isDir()) {
        QStringList frames;
        for (const QFileInfo &fi : QDir(captureDir).entryInfoList(
                 {"*.bmp", "*.png", "*.jpg", "*.jpeg"}, QDir::Files, QDir::Name))
            frames << fi.absoluteFilePath();
        if (!frames.isEmpty())
            m_main->setOnlineImages(frames);
    }
}

void MainWindow::initComm()
{
    QSettings *settings = appSettings();
    const int mode = settings->value(QStringLiteral("comm/mode"), 0).toInt();
    if (mode == 0)
        return;  // 通讯关闭

    m_comm = new CommChannel(this);
    connect(m_comm, &CommChannel::triggerRequested, this,
            [this](const QByteArray &, const QString &peer) {
                triggerDetectionFromComm(peer);
            });
    // 通讯连接状态 → 状态栏（在线模式时序：连接成功后才允许远程触发）
    connect(m_comm, &CommChannel::connectionChanged, this,
            [this](bool connected, const QString &peer) {
                setCommStatusLabel(connected ? QStringLiteral("在线 (%1)").arg(peer)
                                             : QStringLiteral("离线"),
                                   connected);
                if (m_main)
                    m_main->setCommStatus(connected ? QStringLiteral("在线")
                                                    : QStringLiteral("离线"), connected);
            });
    connect(m_comm, &CommChannel::logMessage, this,
            [this](const QString &text, int level) {
                // 通讯日志经状态栏提示；详细日志由检测控制器输出
                if (m_vmStatusLabel && level >= 2)
                    m_vmStatusLabel->setToolTip(text);
            });

    if (mode == 1) {
        const quint16 port = static_cast<quint16>(settings->value(QStringLiteral("comm/port"), 8000).toInt());
        const bool localOnly = settings->value(QStringLiteral("comm/localOnly"), true).toBool();
        QString err;
        if (!m_comm->startServer(port, localOnly, &err)) {
            m_comm->logMessage(QStringLiteral("通讯服务启动失败：%1").arg(err), 2);
        }
    } else if (mode == 2) {
        const QString host = settings->value(QStringLiteral("comm/host")).toString();
        const quint16 port = static_cast<quint16>(settings->value(QStringLiteral("comm/port"), 8000).toInt());
        QString err;
        if (!m_comm->startClient(host, port, &err))
            m_comm->logMessage(QStringLiteral("通讯客户端启动失败：%1").arg(err), 2);
    }
    const QByteArray cmd = settings->value(QStringLiteral("comm/triggerCommand"), QStringLiteral("TRIG"))
                               .toByteArray();
    m_comm->setTriggerCommand(cmd);
}

void MainWindow::triggerDetectionFromComm(const QString &peer)
{
    if (m_main && !m_main->isRunning())
        m_main->performDetection();
    if (m_comm) {
        const QString reply = QStringLiteral("OK,%1").arg(peer);
        m_comm->sendReply(reply);
    }
}
