#include "detectioncontroller.h"
#include "appsettings.h"
#include "dialogs.h"
#include "historypage.h"
#include "imagebrowser.h"
#include "maininterface.h"
#include "mainwindow.h"
#include "systemconfigdialog.h"
#include "theme.h"
#include "userstore.h"
#include "widgets.h"

#include <QAbstractButton>
#include <QApplication>
#include <QIcon>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QLineEdit>
#include <QSettings>
#include <QSpinBox>
#include <QTabBar>
#include <QThread>
#include <QHoverEvent>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QToolButton>
#include <QTimer>

#include <cstdio>
#include <cstdlib>

#ifdef Q_OS_WIN
#include <windows.h>
#endif
// 开发辅助：传入 --shots=<目录> 时，自动截图各界面后退出，便于比对 UI 稿。
static void captureScreens(MainWindow &window, const QString &dir)
{
    QDir().mkpath(dir);
    QStringList camLog;   // 相机分路自测记录（稍后并入 _selftest.log）

    auto snap = [](QWidget *widget, const QString &path) {
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        widget->grab().save(path);
    };

    window.navigateTo(0);
    snap(&window, dir + QStringLiteral("/01_main_online.png"));

    // 画布「窗口最大化」浮层（设计稿工具栏第四项）：此刻主界面画布已上屏检测结果
    CanvasWidget *mainCanvas = nullptr;
    if (auto *mi = window.findChild<MainInterface *>())
        mainCanvas = mi->findChild<CanvasWidget *>();
    if (mainCanvas) {
        CanvasMaxDialog dlg(mainCanvas, &window);
        dlg.show();
        QCoreApplication::processEvents();
        snap(&dlg, dir + QStringLiteral("/17_canvas_max.png"));
        dlg.close();
    }

    // 本地图像条只在离线模式出现：先切到离线再抓相关截图
    auto *mode = window.findChild<QComboBox *>(QStringLiteral("modeCombo"));
    if (mode)
        mode->setCurrentIndex(1);
    QCoreApplication::processEvents();
    snap(&window, dir + QStringLiteral("/13_main_offline.png"));

    // 本地图像条放大 2x 留存，便于核对控件细节
    auto grabBar = [&window, &dir](const QString &name) {
        if (auto *bar = window.findChild<QWidget *>(QStringLiteral("localImagePanel"))) {
            QPixmap pm(bar->size() * 2);
            pm.setDevicePixelRatio(2.0);
            bar->render(&pm);
            pm.save(dir + QLatin1Char('/') + name);
        }
    };
    grabBar(QStringLiteral("09_local_image_bar.png"));

    // 翻页联动：向后翻两张后再次留档，用于核对索引/选中态/画布
    if (auto *browser = window.findChild<LocalImageBrowser *>()) {
        QMetaObject::invokeMethod(browser, "goNext");
        QMetaObject::invokeMethod(browser, "goNext");
        QCoreApplication::processEvents();
        grabBar(QStringLiteral("10_local_image_bar_paged.png"));
        snap(&window, dir + QStringLiteral("/11_main_paged.png"));
    }

    // 展开日志区，核对导入/翻页日志
    if (auto *toggle = window.findChild<QAbstractButton *>(QStringLiteral("logToggle"))) {
        toggle->click();
        QCoreApplication::processEvents();
        snap(&window, dir + QStringLiteral("/12_main_log.png"));
        toggle->click();
    }

    // 缩略图 hover 态（查看/删除小按钮）+「查看」放大浮层
    if (auto *browser = window.findChild<LocalImageBrowser *>()) {
        if (!browser->isEmpty()) {
            if (auto *strip = browser->findChild<QListWidget *>(QStringLiteral("filmstrip"))) {
                if (strip->count() > 1) {
                    // 模拟鼠标停在第 2 张缩略图上，让 hover 控件出现
                    const QRect r = strip->visualItemRect(strip->item(1));
                    const QPoint pos = r.center();
                    QMouseEvent move(QEvent::MouseMove, QPointF(pos),
                                     QPointF(strip->viewport()->mapToGlobal(pos)),
                                     Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                    QApplication::sendEvent(strip->viewport(), &move);
                    QHoverEvent hover(QEvent::HoverMove, QPointF(pos), QPointF(pos));
                    QApplication::sendEvent(strip->viewport(), &hover);
                    QCoreApplication::processEvents();
                    snap(&window, dir + QStringLiteral("/15_thumb_hover.png"));
                }
            }

            ImagePreviewDialog dlg(browser, &window);
            dlg.show();
            QCoreApplication::processEvents();
            snap(&dlg, dir + QStringLiteral("/16_preview.png"));
            dlg.close();
        }
    }

    // 相机分路（设计稿：不同相机下单独导入对应图像；相机1/相机2 页签切换拼接大图）
    if (mode) {
        mode->setCurrentIndex(1);
        QCoreApplication::processEvents();
        // 注意：历史查询页也有同名 cameraTabs，这里必须限定在主界面内查找
        auto *mi = window.findChild<MainInterface *>();
        if (auto *tabs = mi ? mi->findChild<QTabBar *>(QStringLiteral("cameraTabs")) : nullptr) {
            if (auto *browser = mi->findChild<LocalImageBrowser *>()) {
                if (browser->countOfCamera(1) > 0) {
                    tabs->setCurrentIndex(1);   // 切到相机2：图像条与拼接图都应换成相机2 的
                    QCoreApplication::processEvents();
                    camLog << QStringLiteral("tab=%1 browser_cam=%2 cam1=%3 cam2=%4")
                                  .arg(tabs->currentIndex())
                                  .arg(browser->camera())
                                  .arg(browser->countOfCamera(0))
                                  .arg(browser->countOfCamera(1));
                    grabBar(QStringLiteral("14_local_bar_cam2.png"));
                    snap(&window, dir + QStringLiteral("/14_defect_cells.png"));
                    tabs->setCurrentIndex(0);
                    QCoreApplication::processEvents();
                }
            }
        }
        mode->setCurrentIndex(0);
    }

    window.navigateTo(1);
    snap(&window, dir + QStringLiteral("/02_history.png"));

    // 设计稿「时间范围=自定义」态：起止时间框出现，查询按钮组靠右
    if (auto *range = window.findChild<QComboBox *>(QStringLiteral("rangeCombo"))) {
        range->setCurrentIndex(4);
        QCoreApplication::processEvents();
        snap(&window, dir + QStringLiteral("/02b_history_custom.png"));
        range->setCurrentIndex(1);
        QCoreApplication::processEvents();
    }

    // 二次确认弹窗（清空图像 / 删除用户共用同一套样式）
    {
        ConfirmDialog dlg(QStringLiteral("清空确认"),
                          QStringLiteral("此操作将清空已导入的所有图像，确定清空吗？"),
                          QStringLiteral("确定"), &window);
        dlg.show();
        QCoreApplication::processEvents();
        snap(&dlg, dir + QStringLiteral("/18_confirm_clear.png"));
        dlg.close();
    }

    // 提示弹窗（导出完成等）：与二次确认同一套消息体，仅一个“确定”
    {
        NoticeDialog dlg(QStringLiteral("导出完成"),
                         QStringLiteral("已导出 2 条检测记录到：\n"
                                        "D:/Users/LEGION/Desktop/res/history/检测记录_20261117.csv"),
                         &window);
        dlg.show();
        QCoreApplication::processEvents();
        snap(&dlg, dir + QStringLiteral("/18b_notice.png"));
        dlg.close();
    }

    window.navigateTo(0);
    QCoreApplication::processEvents();

    {
        SystemConfigDialog dialog(&window);
        dialog.show();
        snap(&dialog, dir + QStringLiteral("/03_config.png"));
        // 方案页：图像源接入配置
        if (auto *nav = dialog.findChild<QListWidget *>(QStringLiteral("configNav"))) {
            nav->setCurrentRow(3);
            QCoreApplication::processEvents();
            snap(&dialog, dir + QStringLiteral("/03b_config_scheme.png"));

            // 通讯页：通讯模式/端口/触发指令 + 在线图像源（对应在线模式时序图第 2 步）
            nav->setCurrentRow(4);
            QCoreApplication::processEvents();
            snap(&dialog, dir + QStringLiteral("/03c_config_comm.png"));

            // 服务端模式：应出现「仅本机」，隐藏「远端 IP」
            if (auto *cmode = dialog.findChild<QComboBox *>(QStringLiteral("commModeCombo"))) {
                cmode->setCurrentIndex(1);
                QCoreApplication::processEvents();
                snap(&dialog, dir + QStringLiteral("/03d_config_comm_server.png"));
                cmode->setCurrentIndex(0);
            }

            // 存图 / 日志页：清理条件（保留天数 + 硬盘剩余，二者为「或」关系）
            nav->setCurrentRow(1);
            QCoreApplication::processEvents();
            snap(&dialog, dir + QStringLiteral("/03e_config_store.png"));
            nav->setCurrentRow(2);
            QCoreApplication::processEvents();
            snap(&dialog, dir + QStringLiteral("/03f_config_log.png"));
            nav->setCurrentRow(0);
        }
        dialog.close();
    }
    {
        LoginDialog dialog(&window);
        dialog.show();
        snap(&dialog, dir + QStringLiteral("/04_login.png"));
        dialog.close();
    }
    {
        ChangePwdDialog dialog(&window);
        dialog.show();
        snap(&dialog, dir + QStringLiteral("/05_change_pwd.png"));
        dialog.close();
    }
    {
        UserConfigDialog dialog(&window);
        dialog.show();
        QCoreApplication::processEvents();
        snap(&dialog, dir + QStringLiteral("/06_user_config.png"));

        // 行内编辑态：点击首行「编辑」→ 用户名/密码/权限可改，操作列变保存/取消
        for (auto *btn : dialog.findChildren<QToolButton *>()) {
            if (btn->toolTip() == QStringLiteral("编辑")) {
                btn->click();
                break;
            }
        }
        QCoreApplication::processEvents();
        snap(&dialog, dir + QStringLiteral("/06b_user_edit.png"));
        dialog.close();
    }
    {
        AddUserDialog dialog(&window);
        dialog.show();
        QCoreApplication::processEvents();
        snap(&dialog, dir + QStringLiteral("/06c_add_user.png"));
        dialog.close();
    }
    {
        AboutDialog dialog(&window);
        dialog.show();
        snap(&dialog, dir + QStringLiteral("/07_about.png"));
        dialog.close();
    }
    {
        ProductionDialog dialog(&window);
        dialog.show();
        snap(&dialog, dir + QStringLiteral("/08_production.png"));
        dialog.close();
    }

    // 权限联动：Operator 仅可查看（主界面操作禁用 + 系统配置只读）
    {
        UserStore::instance().setCurrentUser(QStringLiteral("Operator01"));
        QCoreApplication::processEvents();
        snap(&window, dir + QStringLiteral("/19_operator_readonly.png"));

        SystemConfigDialog cfg(&window);
        cfg.setReadOnly(true);
        cfg.show();
        QCoreApplication::processEvents();
        snap(&cfg, dir + QStringLiteral("/20_config_readonly.png"));
        cfg.close();

        UserStore::instance().setCurrentUser(QStringLiteral("SuperAdmin"));
        QCoreApplication::processEvents();
    }

    // 用户权限自测（--shots 模式）：验证「行内编辑 → 保存」与增删链路真实生效
    {
        UserStore &store = UserStore::instance();
        QStringList log;

        auto editButtons = [](QWidget *root) {
            QList<QToolButton *> list;
            for (auto *btn : root->findChildren<QToolButton *>())
                if (btn->toolTip() == QStringLiteral("编辑"))
                    list << btn;
            return list;
        };
        auto findSaveBtn = [](QWidget *root) -> QPushButton * {
            for (auto *btn : root->findChildren<QPushButton *>())
                if (btn->text() == QStringLiteral("保存"))
                    return btn;
            return nullptr;
        };

        UserConfigDialog dlg(&window);
        dlg.show();
        QCoreApplication::processEvents();

        // Engineer01：Engineer → Operator 并保存
        auto btns = editButtons(&dlg);
        if (btns.size() >= 2) {
            btns.at(1)->click();
            QCoreApplication::processEvents();
            if (auto *combo = dlg.findChild<QComboBox *>(QStringLiteral("userRoleCombo"))) {
                const int idx = combo->findText(QStringLiteral("Operator"));
                if (idx >= 0)
                    combo->setCurrentIndex(idx);
            }
            if (auto *save = findSaveBtn(&dlg))
                save->click();
            QCoreApplication::processEvents();
        }
        const UserAccount *u = store.find(QStringLiteral("Engineer01"));
        log << QStringLiteral("edit_save=%1")
                   .arg(u ? userRoleKey(u->role) : QStringLiteral("notfound"));

        // 再改回 Engineer
        btns = editButtons(&dlg);
        if (btns.size() >= 2) {
            btns.at(1)->click();
            QCoreApplication::processEvents();
            if (auto *combo = dlg.findChild<QComboBox *>(QStringLiteral("userRoleCombo"))) {
                const int idx = combo->findText(QStringLiteral("Engineer"));
                if (idx >= 0)
                    combo->setCurrentIndex(idx);
            }
            if (auto *save = findSaveBtn(&dlg))
                save->click();
            QCoreApplication::processEvents();
        }
        const UserAccount *u2 = store.find(QStringLiteral("Engineer01"));
        log << QStringLiteral("edit_revert=%1")
                   .arg(u2 ? userRoleKey(u2->role) : QStringLiteral("notfound"));

        // 最后一个 ALL 用户降级必须被拒绝
        if (const UserAccount *admin = store.find(QStringLiteral("SuperAdmin"))) {
            UserAccount tmp = *admin;
            tmp.role = UserRole::Operator;
            QString err;
            log << QStringLiteral("protect_last_all=%1")
                       .arg(store.updateUser(tmp.name, tmp, &err) ? 0 : 1);
        }
        dlg.close();

        // 增 / 删
        QString err;
        UserAccount t;
        t.name = QStringLiteral("TestUser");
        t.password = QStringLiteral("pwd123");
        t.role = UserRole::Engineer;
        log << QStringLiteral("add=%1 count=%2")
                   .arg(store.addUser(t, &err) ? 1 : 0)
                   .arg(store.users().size());
        log << QStringLiteral("remove=%1 count=%2")
                   .arg(store.removeUser(QStringLiteral("TestUser"), &err) ? 1 : 0)
                   .arg(store.users().size());

        // 设计稿对齐项自测：在线模式开始检测置灰 / 历史查询可用记录 / 通讯参数可配置
        if (auto *start = window.findChild<QAbstractButton *>(QStringLiteral("startButton")))
            log << QStringLiteral("start_btn_online_enabled=%1").arg(start->isEnabled() ? 1 : 0);
        if (auto *page = window.findChild<HistoryPage *>())
            log << QStringLiteral("history_rows=%1").arg(page->rowCount());
        if (auto *browser = window.findChild<LocalImageBrowser *>())
            log << QStringLiteral("cam_images=%1/%2")
                       .arg(browser->countOfCamera(0))
                       .arg(browser->countOfCamera(1));
        {
            SystemConfigDialog cfg(&window);
            if (auto *cmode = cfg.findChild<QComboBox *>(QStringLiteral("commModeCombo")))
                log << QStringLiteral("comm_mode=%1").arg(cmode->currentIndex());
            if (auto *cport = cfg.findChild<QSpinBox *>(QStringLiteral("commPortSpin")))
                log << QStringLiteral("comm_port=%1").arg(cport->value());
            if (auto *ctrig = cfg.findChild<QLineEdit *>(QStringLiteral("commTriggerEdit")))
                log << QStringLiteral("comm_trigger=%1").arg(ctrig->text());
        }

        // DL 模型：自检输出当前方案实际生效的模型文件（排查「选的模型是否生效」）
        if (auto *mi = window.findChild<MainInterface *>()) {
            if (auto *dc = mi->detectionController())
                log << QStringLiteral("detect_model=%1").arg(dc->modelPath());
        }

        QFile f(dir + QStringLiteral("/_selftest.log"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(log.join(QStringLiteral("\n")).toUtf8());
        if (!camLog.isEmpty() && f.isOpen()) {
            f.write("\n");
            f.write(camLog.join(QStringLiteral("\n")).toUtf8());
        }
    }

    QCoreApplication::quit();
}

// 退出收尾：等检测线程把当前这一片跑完，再直接结束进程。
//
// 为什么不用正常析构：VM SDK 的模块/日志线程是在检测线程里创建的，进程退出时 SDK 的
// 退出清理会访问已经结束的线程上下文，生成崩溃转储（bin/sunSun.exe-*.dmp，实测必现；
// 把检测放回主线程则不复现）。所以这里只保证「当前片收尾」，跳过所有析构与 atexit
// —— 日志、历史记录、结果图都是逐条即时写盘的，不会因此丢数据。
static void shutdownAndExit(MainWindow &window, int code)
{
    if (auto *mi = window.findChild<MainInterface *>()) {
        if (DetectionController *dc = mi->detectionController()) {
            dc->cancelAsync();
            QElapsedTimer timer;
            timer.start();
            while (dc->isBusy() && timer.elapsed() < 8000)
                QThread::msleep(50);
        }
    }
    std::fflush(nullptr);
#ifdef Q_OS_WIN
    // 必须用 TerminateProcess（而不是 _Exit/ExitProcess）：后者会走一遍所有 DLL 的
    // DllMain(PROCESS_DETACH)，VM SDK 的 GPU 库在 DLL 分离时释放 CUDA 显存池，
    // 而 CUDA 上下文属于检测线程 —— 那一步会触发访问违例（崩溃转储里的
    // MVDCommon!FreePoolCudaMemory）。直接终止进程可完全跳过这段清理。
    ::TerminateProcess(::GetCurrentProcess(), static_cast<UINT>(code));
#else
    std::_Exit(code);
#endif
    std::_Exit(code);   // 兜底：TerminateProcess 正常时不会返回
}

int main(int argc, char *argv[])
{
    // 绿色部署：将 exe 同目录的 extra/ 注册为 DLL 搜索路径，
    // 使第三方依赖库（VisionMaster SDK 等）可从 extra 目录加载。
    // 必须在 QApplication 构造前完成，Qt 插件亦从此路径解析。
    {
        const QString appDir = QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath();
        const QString extraDir = appDir + QStringLiteral("/extra");
        if (QFileInfo::exists(extraDir)) {
            const QByteArray native = QDir::toNativeSeparators(extraDir).toLocal8Bit();
            const QByteArray current = qgetenv("PATH");
            qputenv("PATH", current + ";" + native);
        }
    }

    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("SunSun"));
    QApplication::setApplicationName(QStringLiteral("SunSun"));
    // 配置读写统一走 appconfig.h 的 appSettings()（固定 exe 同目录 SunSun.ini），
    // 不再依赖 QSettings 默认构造按 organization 拼出的子目录。

    // 绿色免安装：所有配置（含用户账户）统一走 appconfig.h 指向的
    // exe 同目录 SunSun.ini；此处仅设定默认格式，避免任何默认构造落到注册表。
    QSettings::setDefaultFormat(QSettings::IniFormat);

    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPointSize(9);
    app.setFont(font);
    app.setStyleSheet(theme::dark());
    // 窗口/任务栏图标：RC_ICONS 只决定 exe 文件图标，运行期图标要显式设置
    app.setWindowIcon(QIcon(QStringLiteral(":/ui/app.png")));

    MainWindow window;
    window.resize(1600, 900);
    // 系统配置「显示设置 → 最大化」：启动即最大化显示
    if (cfg::startMaximized())
        window.showMaximized();
    else
        window.show();

    QString shotsDir;
    QString imagesDir;   // 开发辅助：--images=<目录> 预载本地图像，便于演示/截图
    QString probeDir;    // 开发辅助：--probe=<目录> 只导相机1并跑一次检测，结果写 probe.log
    bool autoDetect = false;  // --detect：导入图像后自动执行一次检测
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg.startsWith(QStringLiteral("--shots=")))
            shotsDir = arg.mid(8);
        else if (arg.startsWith(QStringLiteral("--images=")))
            imagesDir = arg.mid(9);
        else if (arg.startsWith(QStringLiteral("--probe=")))
            probeDir = arg.mid(8);
        else if (arg == QStringLiteral("--detect"))
            autoDetect = true;
    }

    if (!probeDir.isEmpty()) {
        // 无人值守自测：只走相机1（避免自检把同一批帧重复导入两台相机），
        // 跑完整流程检测后把日志与结果落盘，便于核对「流程 + 模型」是否真的检出缺陷。
        window.addLocalImages({probeDir});
        auto *mi = window.findChild<MainInterface *>();
        auto *logs = new QStringList;
        if (mi && mi->detectionController()) {
            QObject::connect(mi->detectionController(), &DetectionController::logMessage,
                             mi, [logs](const QString &text, int level) {
                                 logs->append(QStringLiteral("[%1] %2")
                                                  .arg(level).arg(text));
                             });
        }
        const QString out = QCoreApplication::applicationDirPath()
            + QStringLiteral("/probe.log");
        QTimer::singleShot(900, &window, [mi, logs, out, probeDir]() {
            // 检测已改到后台线程执行：这里等 detectionFinished 再落盘，
            // 否则会在结果回来之前就退出（另有超时兜底，避免永远等下去）
            auto *state = new bool(false);
            auto writeOut = [mi, logs, out, probeDir, state]() {
                if (*state)
                    return;
                *state = true;
                QStringList body;
                body << QStringLiteral("probe_dir=%1").arg(probeDir);
                body << logs->join(QLatin1Char('\n'));
                if (mi)
                    body << mi->sequenceSelfTest();
                QFile f(out);
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    f.write(body.join(QLatin1Char('\n')).toUtf8());
                QCoreApplication::quit();
                delete state;
            };
            if (!mi) {
                writeOut();
                return;
            }
            QObject::connect(mi, &MainInterface::detectionFinished, mi, writeOut,
                             Qt::QueuedConnection);
            QTimer::singleShot(600000, mi, writeOut);   // 10 分钟兜底
            mi->performDetection();
        });
        shutdownAndExit(window, app.exec());
    }

    if (!imagesDir.isEmpty()) {
        window.addLocalImages({imagesDir});
        // 自测：同一批帧再导入到相机2，验证「不同相机单独导入 + 页签切换拼接图」
        if (auto *browser = window.findChild<LocalImageBrowser *>()) {
            browser->setCamera(1);
            browser->addPaths({imagesDir});
            browser->setCamera(0);
        }
    }

    if (autoDetect) {
        // 切到离线模式（本地图像条可见）后触发检测
        QTimer::singleShot(600, &window, [&window]() {
            window.triggerDetectionFromComm(QStringLiteral("CLI"));
        });
    }
    if (!shotsDir.isEmpty())
        // 检测（尤其双相机）耗时较长，截图延时相应拉长，避免拍到中间态
        QTimer::singleShot(autoDetect ? 6000 : 900, &window, [&window, shotsDir]() {
            captureScreens(window, shotsDir);
        });

    // --exit-after：检测/截图完成后自动退出，便于无人值守自测
    bool exitAfter = false;
    for (int i = 1; i < argc; ++i)
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--exit-after"))
            exitAfter = true;
    if (exitAfter)
        QTimer::singleShot((autoDetect && !shotsDir.isEmpty()) ? 30000 : 6000,
                           &window, []() { QCoreApplication::quit(); });

    shutdownAndExit(window, app.exec());
}
