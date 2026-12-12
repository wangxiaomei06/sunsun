#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include "appconfig.h"
#include "vmtypes.h"

#include <QDir>
#include <QSettings>
#include <QString>

/**
 * @brief 系统配置界面所有可编辑项的统一读写入口
 *
 * 约定：界面只通过这里读写，运行期也只从这里取，键名集中在本文件，
 * 避免「界面存 A 键、运行期读 B 键」这类各写一份字符串的失效绑定。
 * 所有函数都带默认值，未保存过时返回与界面初始值一致的结果。
 */
namespace cfg {

namespace detail {
// 检测线程也会读这些键（存图目录、编码质量、视觉参数），必须串行化
inline QString str(const char *key, const QString &def = QString())
{
    QMutexLocker locker(&appConfigMutex());
    return appSettings()->value(QString::fromLatin1(key), def).toString();
}
inline bool flag(const char *key, bool def)
{
    QMutexLocker locker(&appConfigMutex());
    return appSettings()->value(QString::fromLatin1(key), def).toBool();
}
inline int num(const char *key, int def)
{
    QMutexLocker locker(&appConfigMutex());
    return appSettings()->value(QString::fromLatin1(key), def).toInt();
}
inline void put(const char *key, const QVariant &value)
{
    QMutexLocker locker(&appConfigMutex());
    appSettings()->setValue(QString::fromLatin1(key), value);
}
} // namespace detail

// ------------------------------------------------------------------ 系统
inline QString uiTitle()          { return detail::str("ui/title", QStringLiteral("光伏组件外观检测系统")); }
inline bool    startMaximized()   { return detail::flag("ui/startMaximized", false); }
inline QString csvDir()           { return detail::str("paths/csvDir"); }
// 开机自启动（写 HKCU Run）
inline bool    autoStart()        { return detail::flag("startup/autoStart", false); }
// 启动时清理历史库（history.json + 拼接图）：按存图页的保留天数
inline bool    dbAutoClean()      { return detail::flag("db/autoClean", true); }

// ------------------------------------------------------------------ 存图
inline bool saveOkOrigin()        { return detail::flag("save/okOrigin", true); }
inline bool saveOkRender()        { return detail::flag("save/okRender", true); }
inline bool saveNgOrigin()        { return detail::flag("save/ngOrigin", true); }
inline bool saveNgRender()        { return detail::flag("save/ngRender", true); }
inline int  originQuality()       { return qBound(1, detail::num("save/originQuality", 80), 100); }
inline int  renderQuality()       { return qBound(1, detail::num("save/renderQuality", 90), 100); }
// 四个保存目录：空 = 用 res 下的默认子目录；相对路径相对 res 根目录
inline QString saveDir(const char *key, const QString &defSub)
{
    const QString v = detail::str(key);
    return v.isEmpty() ? defSub : v;
}
inline QString okOriginDir()      { return saveDir("save/okOriginDir", QStringLiteral("OK")); }
inline QString ngOriginDir()      { return saveDir("save/ngOriginDir", QStringLiteral("NG")); }
inline QString okRenderDir()      { return saveDir("save/okRenderDir", QStringLiteral("OK/渲染")); }
inline QString ngRenderDir()      { return saveDir("save/ngRenderDir", QStringLiteral("NG/渲染")); }

// 存图清理条件（启动时按天数 / 磁盘剩余空间删图）
inline bool cleanEnabled()        { return detail::flag("clean/enabled", true); }
inline int  okKeepDays()          { return qBound(1, detail::num("clean/okDays", 30), 3650); }
inline int  ngKeepDays()          { return qBound(1, detail::num("clean/ngDays", 60), 3650); }
// 渲染图单独给保留天数（设计稿四行：OK/NG 原图 + OK/NG 渲染图）
inline int  okRenderKeepDays()    { return qBound(1, detail::num("clean/okRenderDays", 30), 3650); }
inline int  ngRenderKeepDays()    { return qBound(1, detail::num("clean/ngRenderDays", 60), 3650); }
inline int  cleanDiskFreeGb()     { return qBound(0, detail::num("clean/diskFreeGb", 20), 10000); }

// ------------------------------------------------------------------ 日志
inline bool logLevelEnabled(const QString &level)
{
    const QString key = QStringLiteral("log/") + level.toLower();
    if (level == QStringLiteral("信息")) return detail::flag("log/info", true);
    if (level == QStringLiteral("警告")) return detail::flag("log/warn", true);
    if (level == QStringLiteral("错误")) return detail::flag("log/error", true);
    if (level == QStringLiteral("调试")) return detail::flag("log/debug", false);
    return detail::flag("log/info", true);
}
// 日志目录：留空 = res 根目录下的 log（界面显示用原始值，运行期用 logDir）
inline QString logDirRaw()        { return detail::str("log/dir"); }
inline QString logDir()
{
    const QString v = logDirRaw();
    return v.isEmpty() ? QStringLiteral("log") : v;   // 空 = res 根目录下的 log
}
inline int  logKeepDays()         { return qBound(1, detail::num("log/keepDays", 30), 3650); }
inline int  logDiskFreeGb()       { return qBound(0, detail::num("log/diskFreeGb", 10), 10000); }
inline bool logCleanEnabled()     { return detail::flag("log/cleanEnabled", true); }

// ------------------------------------------------------------------ 视觉参数
inline int  visionEdge()          { return qBound(0, detail::num("vision/edgeThreshold", 60), 255); }
inline int  visionFilterSize()    { return qBound(1, detail::num("vision/filterSize", 5), 31); }
inline int  visionThresholdMode() { return qBound(0, detail::num("vision/thresholdMode", 0), 2); }
inline int  visionPolarity()      { return qBound(0, detail::num("vision/polarity", 0), 1); }
inline int  visionLowThreshold()  { return qBound(0, detail::num("vision/lowThreshold", 30), 255); }
// 是否已把界面参数写回过（false = 尚未同步过，运行期不覆盖方案内的原值）
inline bool visionSynced()        { return detail::flag("vision/synced", false); }

inline VisionParams visionParams()
{
    VisionParams p;
    p.edgeThreshold = visionEdge();
    p.filterSize    = visionFilterSize();
    p.thresholdMode = visionThresholdMode();
    p.polarity      = visionPolarity();
    p.lowThreshold  = visionLowThreshold();
    return p;
}

inline void setVisionParams(const VisionParams &p)
{
    detail::put("vision/edgeThreshold", p.edgeThreshold);
    detail::put("vision/filterSize", p.filterSize);
    detail::put("vision/thresholdMode", p.thresholdMode);
    detail::put("vision/polarity", p.polarity);
    detail::put("vision/lowThreshold", p.lowThreshold);
    detail::put("vision/synced", true);
    appSettings()->sync();
}

// 首次启动时把方案里「真实生效的值」缓存到配置（不置 synced，避免反向覆盖方案）
inline void cacheVisionParams(const VisionParams &p)
{
    detail::put("vision/edgeThreshold", p.edgeThreshold);
    detail::put("vision/filterSize", p.filterSize);
    detail::put("vision/thresholdMode", p.thresholdMode);
    detail::put("vision/polarity", p.polarity);
    detail::put("vision/lowThreshold", p.lowThreshold);
    appSettings()->sync();
}

} // namespace cfg

#endif // APPSETTINGS_H
