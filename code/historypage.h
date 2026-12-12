#ifndef HISTORYPAGE_H
#define HISTORYPAGE_H

#include <QDateTime>
#include <QImage>
#include <QVector>
#include <QWidget>

#include "historystore.h"

class CanvasWidget;
class DefectThumb;
class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QTabBar;
class QTableWidget;

// 历史查询：时间范围 + 缺陷筛选 + 记录表 + 缺陷详情
class HistoryPage : public QWidget
{
    Q_OBJECT

public:
    explicit HistoryPage(QWidget *parent = nullptr);

    // Operator 权限：查询可看，导出等写操作禁用
    void setUiReadOnly(bool readOnly);

    // 重新从 HistoryStore 拉取记录并按当前条件过滤
    void reload();

    // 当前表格展示的记录条数（自测用）
    int rowCount() const { return m_rows.size(); }

private:
    QWidget *buildQueryBar();
    QWidget *buildLeftPanel();
    QWidget *buildRightPanel();

    void applyQuery();                       // 按时间范围 + 缺陷类别过滤并刷新表格
    void showRecord(const HistoryRecord &record);
    void clearDetail();
    void openStitchedPreview(const HistoryRecord &record);
    // 缺陷小图：按当前窗口起点重绘 3 格 / 左右滑动切换
    void refreshThumbs();
    void stepThumb(int direction);
    QVector<HistoryRecord> filtered() const;
    QDateTime rangeStart() const;
    QDateTime rangeEnd() const;
    int chipSelectedCount() const;
    void refreshChipCounts();

    // 查询条
    QComboBox *m_range = nullptr;
    QWidget *m_rangeBox = nullptr;
    QDateTimeEdit *m_startEdit = nullptr;
    QDateTimeEdit *m_endEdit = nullptr;
    QPushButton *m_searchBtn = nullptr;
    QPushButton *m_exportBtn = nullptr;
    QLineEdit *m_keyword = nullptr;   // 关键字（Glass ID / 结果 / 缺陷名）
    // 结束时间的「自动值」：等于它说明用户没改过，可随刷新推进到当前时间
    QDateTime m_autoEnd;
    QTableWidget *m_table = nullptr;
    QTabBar *m_cameraTabs = nullptr;
    QVector<QCheckBox *> m_chips;

    // 右侧详情
    CanvasWidget *m_canvas = nullptr;
    QLabel *m_listTitle = nullptr;
    QTableWidget *m_defectTable = nullptr;
    QVector<DefectThumb *> m_thumbs;

    // 当前记录下按相机筛出的缺陷、拼接图，以及缺陷小图窗口起点
    QVector<HistoryDefect> m_shownDefects;
    QImage m_stitchedImage;
    int m_thumbOffset = 0;

    QVector<HistoryRecord> m_rows;   // 当前表格展示的记录（与行号一一对应）
    int m_currentRow = -1;           // 当前选中的记录行
    bool m_readOnly = false;
};

#endif // HISTORYPAGE_H
