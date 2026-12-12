#ifndef HISTORYSTORE_H
#define HISTORYSTORE_H

#include <QDateTime>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

// 历史记录里的单条缺陷（用于历史查询右侧缺陷列表 + 缺陷图像）
struct HistoryDefect
{
    QString name;        // 缺陷名（按 PDF 四类：破片 / 焊带缺失 / 焊带滑移 / 焊带偏移）
    QString camera;      // 相机1 / 相机2
    QRectF  box;         // 拼接大图上的像素框
    double  physX = 0.0; // 物理坐标（mm）
    double  physY = 0.0;
    double  physW = 0.0;
    double  physH = 0.0;
    double  score = 0.0; // 置信度
};

// 一条完整的检测记录（一次检测 = 一条）
struct HistoryRecord
{
    QString  id;           // 记录唯一键（入库时间 + 序号，用于覆盖同一条）
    int      seq = 0;      // 批次内序列号（1 起；一次拼接 = 一个序列）
    QDateTime time;        // 检测时间
    QString  glassId;      // Glass ID
    QString  verdict;      // OK / NG
    int      defectCount = 0;
    QString  stitchedPath; // 拼接大图路径（相对 res 根目录，便于整包迁移）
    double   elapsedMs = 0.0;
    QString  trigger;      // 触发源（TRIG / 手动 / 离线）
    bool     unreliable = false;  // 检测异常（模块执行失败），结果不可信
    QString  issue;              // 异常原因
    QVector<HistoryDefect> defects;
};

/**
 * @brief 历史记录存储（落盘 JSON，供「历史查询」页面检索）
 *
 * 文件位置：<结果根目录>/history/history.json。
 * 检测完成时由主界面 append()，历史查询页 reload() 后按时间范围/缺陷类别过滤。
 */
class HistoryStore : public QObject
{
    Q_OBJECT

public:
    static HistoryStore &instance();

    void setRoot(const QString &resRoot);   // 传入 res 根目录
    QString filePath() const;

    void append(const HistoryRecord &record);
    void reload();
    const QVector<HistoryRecord> &records() const { return m_records; }   // 时间倒序
    void clearAll();

    // 删除早于 cutoff 的记录（同时删除其拼接图文件），返回删除条数
    int pruneOlderThan(const QDateTime &cutoff, bool deleteImages = true);

    // 缺陷类别清单（固定四类，用于筛选条）
    static QStringList defectNames();

    // 拼接图路径在「res 根目录内」时存相对路径，换机器/换盘符后仍能定位
    QString toStorablePath(const QString &absPath) const;
    QString resolvePath(const QString &storedPath) const;

    // 导出 CSV（UTF-8 BOM，Excel 可直接打开）
    static bool exportCsv(const QVector<HistoryRecord> &rows, const QString &file,
                          QString *error = nullptr);
    // 导出缺陷明细 CSV（一条缺陷一行，含像素/物理坐标与置信度）
    static bool exportDefectsCsv(const QVector<HistoryRecord> &rows, const QString &file,
                                 QString *error = nullptr);

signals:
    void changed();

private:
    HistoryStore() = default;
    void save() const;
    int  indexOf(const QString &id) const;

    QString m_root;
    QVector<HistoryRecord> m_records;
};

#endif // HISTORYSTORE_H
