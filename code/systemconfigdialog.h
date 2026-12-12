#ifndef SYSTEMCONFIGDIALOG_H
#define SYSTEMCONFIGDIALOG_H

#include <QDialog>
#include <QVector>

#include "vmtypes.h"

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class ToggleSwitch;

// 系统配置（浅色弹窗，左侧竖排页签：系统/存图/日志/方案/通讯）
class SystemConfigDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SystemConfigDialog(QWidget *parent = nullptr);

    // 只读模式：Operator / Engineer 无修改系统配置参数的权限，仅可查看
    void setReadOnly(bool readOnly);
    // 用方案内的实际参数回填「方案」页（方案被外部改动时避免显示旧缓存值）
    void setVisionParams(const VisionParams &params);
    bool isReadOnly() const { return m_readOnly; }

signals:
    // 通讯参数已变更：让主窗口按新配置重启通讯通道（对应时序图「通讯配置写入方案」）
    void commSettingsChanged();
    // DL目标检测模型文件已变更：让主窗口把新模型应用到当前方案
    void modelPathChanged(const QString &path);
    // 视觉参数（边缘阈值/滤波尺寸/阈值方式/极性/低阈值）已变更：立即写入方案内模块
    void visionParamsChanged();
    // 请求把「方案」页的五个参数重新按方案内真值刷新（点行末链式按钮触发）
    void visionReloadRequested();
    // 系统页设置（标题/最大化/CSV 目录/自启动/数据库清理）已变更
    void uiSettingsChanged();

private:
    QWidget *pageSystem();
    QWidget *pageSaveImage();
    QWidget *pageLog();
    QWidget *pageScheme();
    QWidget *pageComm();

    QListWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_okBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    bool m_readOnly = false;

    // 方案页：模型文件（设计稿只剩这一块，方案文件/图像源模块已移除）
    QLineEdit *m_modelEdit = nullptr;   // DL目标检测模型文件（可浏览选取/手填）
    void saveVmSettings();

    // 系统页
    QLineEdit *m_titleEdit = nullptr;
    QLineEdit *m_csvDirEdit = nullptr;
    QCheckBox *m_maximizeCheck = nullptr;
    ToggleSwitch *m_autoStartSwitch = nullptr;
    ToggleSwitch *m_dbCleanSwitch = nullptr;

    // 存图页
    ToggleSwitch *m_saveOkOrigin = nullptr;
    ToggleSwitch *m_saveOkRender = nullptr;
    ToggleSwitch *m_saveNgOrigin = nullptr;
    ToggleSwitch *m_saveNgRender = nullptr;
    QSpinBox *m_originQuality = nullptr;
    QSpinBox *m_renderQuality = nullptr;
    QLineEdit *m_okOriginDir = nullptr;
    QLineEdit *m_ngOriginDir = nullptr;
    QLineEdit *m_okRenderDir = nullptr;
    QLineEdit *m_ngRenderDir = nullptr;
    ToggleSwitch *m_cleanEnable = nullptr;
    QSpinBox *m_okKeepDays = nullptr;
    QSpinBox *m_ngKeepDays = nullptr;
    QSpinBox *m_okRenderKeepDays = nullptr;
    QSpinBox *m_ngRenderKeepDays = nullptr;
    QSpinBox *m_diskFree = nullptr;

    // 日志页
    QVector<QCheckBox *> m_logChecks;   // Info/Error/Debug/Warn 顺序
    QLineEdit *m_logDirEdit = nullptr;
    ToggleSwitch *m_logCleanEnable = nullptr;
    QSpinBox *m_logKeepDays = nullptr;
    QSpinBox *m_logDiskFree = nullptr;

    // 方案页：视觉参数
    QSpinBox *m_edgeSpin = nullptr;
    QSpinBox *m_filterSpin = nullptr;
    QComboBox *m_thresholdCombo = nullptr;
    QComboBox *m_polarityCombo = nullptr;
    QSpinBox *m_lowSpin = nullptr;

    void saveSystemSettings();
    void saveSaveImageSettings();
    void saveLogSettings();
    void saveVisionSettings();

    // 通讯页（确定时写入 QSettings）
    QComboBox *m_commMode = nullptr;
    QSpinBox *m_commPort = nullptr;
    QLineEdit *m_commHost = nullptr;
    QLineEdit *m_commTrigger = nullptr;
    ToggleSwitch *m_commLocalOnly = nullptr;
    QLineEdit *m_captureDirEdit = nullptr;
    QWidget *m_hostRow = nullptr;
    QWidget *m_localRow = nullptr;
    void saveCommSettings();
    void syncCommRows();
};

#endif // SYSTEMCONFIGDIALOG_H
