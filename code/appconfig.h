#ifndef APPCONFIG_H
#define APPCONFIG_H

#include <QCoreApplication>
#include <QDir>
#include <QMutex>
#include <QSettings>
#include <QString>

// 绿色部署统一配置入口。
// 不使用 QSettings 默认构造：IniFormat 会按 organization/application 拼出
// <exe目录>/SunSun/光伏组件外观检测系统.ini 之类的子目录，导致交付包里出现
// 多个配置文件、SunSun.ini 却从未被读写。这里固定为 exe 同目录的 SunSun.ini。
inline QString appConfigPath()
{
    return QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("SunSun.ini"));
}

// QSettings 不可拷贝，统一用单例指针访问
inline QSettings *appSettings()
{
    static QSettings *instance = new QSettings(appConfigPath(), QSettings::IniFormat);
    return instance;
}

// 检测线程与主线程会同时读同一份 SunSun.ini（存图/阈值等运行期参数），
// 而 QSettings 只在「不同对象」之间可重入，同一个对象必须自己加锁。
// 所有对 appSettings() 的读写都要套这个互斥（cfg::detail 已统一处理）。
inline QMutex &appConfigMutex()
{
    static QMutex mutex;
    return mutex;
}

#endif // APPCONFIG_H
