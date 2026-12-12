#ifndef DEFECTNAMES_H
#define DEFECTNAMES_H

#include <QString>
#include <QStringList>

/**
 * @brief 缺陷名归一（全工程统一口径）
 *
 * 新模型（V4）标签可能是「焊带偏移（前）/（后）」「焊带滑移（前）/（后）」
 * 「碎片」「溜焊」等，入库与统计前统一到这里定义的四类：
 *   破片 / 焊带缺失 / 焊带滑移 / 焊带偏移
 * 「异物」只检测、展示，不进入筛选统计（见 countedDefectNames）。
 */
inline QString canonicalDefectName(const QString &raw)
{
    const QString s = raw.trimmed();
    if (s.isEmpty())
        return QStringLiteral("未知缺陷");
    if (s.contains(QStringLiteral("碎")) || s.contains(QStringLiteral("破")))
        return QStringLiteral("破片");
    if (s.contains(QStringLiteral("缺")))
        return QStringLiteral("焊带缺失");
    // 先判「滑/溜」，否则「滑移」里的「移」会被偏移分支抢走
    if (s.contains(QStringLiteral("滑")) || s.contains(QStringLiteral("溜")))
        return QStringLiteral("焊带滑移");
    if (s.contains(QStringLiteral("偏")))
        return QStringLiteral("焊带偏移");
    if (s.contains(QStringLiteral("异")))
        return QStringLiteral("异物");
    return s;   // 其它标签原样保留
}

// 参与筛选/统计的四类；「异物」不在此列（仅检测）
inline QStringList countedDefectNames()
{
    return {QStringLiteral("破片"), QStringLiteral("焊带缺失"),
            QStringLiteral("焊带滑移"), QStringLiteral("焊带偏移")};
}

inline bool defectCountedInStats(const QString &name)
{
    return countedDefectNames().contains(canonicalDefectName(name));
}

#endif // DEFECTNAMES_H
