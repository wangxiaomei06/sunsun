#ifndef WIDGETS_H
#define WIDGETS_H

#include <QAbstractButton>
#include <QComboBox>
#include <QDialog>
#include <QEnterEvent>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QProxyStyle>
#include <QVector>
#include <QWidget>

class QMouseEvent;
class QWheelEvent;

// UI 资源切图（内嵌 qrc，:/ui/...）
inline QPixmap uiPixmap(const QString &name)
{
    return QPixmap(QStringLiteral(":/ui/") + name);
}
inline QIcon uiIcon(const QString &name)
{
    return QIcon(uiPixmap(name));
}

// 生成左上角橙色 Logo（太阳能板风格）
QPixmap makeLogoTile(int size);

// 线性工具图标（本地图像条 / 画布工具行 / 弹窗）
enum class ToolIcon { AddCircle, FolderPlus, Export, Clear,
                      ZoomIn, ZoomOut, OneToOne, Fit, Maximize,
                      Close, Eye, EyeOff, User, Lock, Search,
                      Edit, Trash, Chart, Calendar, Plus, Minus,
                      Bell, ChevronDown };

// 生成描边风格小图标，含正常/禁用两种状态
// pen：线宽（按 16×16 设计基准），画布工具条按设计稿用 1.2 细线
QIcon makeToolIcon(ToolIcon icon, int size = 18,
                   const QColor &color = QColor("#BDBDBD"), qreal pen = 1.4);

// 深色点阵画布（拼接大图 / 图像预览）
// 鼠标交互：滚轮以光标为中心缩放、左键拖拽平移、单击缺陷框定位、双击适应窗口、
//           hover 显示十字线与图像坐标（对照 UI 稿"拼接大图"工具行的放大/缩小/1:1/适应）。
class CanvasWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CanvasWidget(QWidget *parent = nullptr);

    // 缺陷标注：矩形在"原始图像像素坐标系"中给出
    struct DefectMarker {
        QRectF box;
        QString name;
        QColor color = QColor("#F76900");
    };
    void setPixmap(const QPixmap &pixmap);
    // 直接以原图绘制：放大/1:1 时只取可见区域，像素级清晰且不占整幅 QPixmap 内存
    void setImage(const QImage &image);
    void setPlaceholderText(const QString &text);
    void setGridVisible(bool visible);

    // 缩放：0 表示「适应窗口」，>0 为固定倍率
    void setZoom(qreal zoom);
    qreal zoom() const { return m_zoom; }
    void zoomIn();
    void zoomOut();
    void fitToWindow();
    void actualSize();

    // 缺陷框标注与选中（供主界面点击定位联动）
    void setDefectMarkers(const QVector<DefectMarker> &markers);
    void setActiveMarker(int index);
    int activeMarker() const { return m_activeMarker; }
    void clearDefectMarkers();

    // 供最大化浮层复制当前画面
    QPixmap pixmap() const { return m_pixmap; }
    QImage sourceImage() const { return m_image; }
    QVector<DefectMarker> defectMarkers() const { return m_markers; }

signals:
    // pos 为图像像素坐标；defectIndex >= 0 表示命中缺陷框，否则为 -1
    void imageClicked(const QPointF &pos, int defectIndex);
    void hoverPosChanged(const QPointF &pos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    qreal fitScale() const;
    QRectF imageRect() const;                 // 图像在控件中的绘制矩形（含平移）
    QPointF widgetToImage(const QPointF &p) const;
    int hitTest(const QPointF &imagePos) const;
    QSize sourceSize() const;                 // 当前图像尺寸（原图优先）
    // 显示用缩放（逐级降采样 + 按目标尺寸缓存），避免一次大幅缩小把细节抹平
    QImage scaledForDisplay(const QSize &target);

    QPixmap m_pixmap;
    QImage m_image;                           // 原图（拼接大图走这条，缩放时按区域取样）
    QString m_placeholder;
    bool m_grid = true;
    qreal m_zoom = 0.0;

    // 显示缩放缓存：m_scaledKey 记录源图 cacheKey，换图或换尺寸时重算
    QImage m_scaledCache;
    QSize m_scaledTarget;
    qint64 m_scaledKey = 0;
    // 逐级降采样后的基准图（2 的幂宽度），拖窗口时只重算最后一步
    QImage m_baseCache;
    int m_baseWidth = 0;
    qint64 m_baseKey = 0;

    // 鼠标交互状态
    QPointF m_panOffset;                       // 平移偏移（控件像素）
    bool m_panning = false;
    QPointF m_lastMouse;
    QPointF m_hover;                           // hover 的控件坐标
    bool m_hovering = false;
    QVector<DefectMarker> m_markers;
    int m_activeMarker = -1;
};

// 拼接大图「窗口最大化」浮层：全屏显示同一张图（含缺陷框），Esc / 双击退出，
// 缩放与平移沿用 CanvasWidget 的鼠标交互。
class CanvasMaxDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CanvasMaxDialog(const CanvasWidget *source, QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    CanvasWidget *m_canvas = nullptr;
};

// 缺陷小图缩略块：顶部「缺陷名 + 相机」标题条 + 图像区
// 选中态：整块 2px 橙边 + 标题条变橙（与进阶版 UI 稿一致）
class DefectThumb : public QAbstractButton
{
    Q_OBJECT

public:
    explicit DefectThumb(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setCamera(const QString &camera);
    void setThumb(const QPixmap &pixmap);
    // 无缩略图时的居中提示（如「本序列无缺陷」），有图时不显示
    void setHint(const QString &hint);
    // 填充裁切：按格子的宽高比放大后居中裁掉多余部分（缺陷细节更清楚），
    // 默认 false = 完整缩略图（KeepAspectRatio 留白）
    void setCoverFit(bool cover);
    QString title() const { return m_title; }

signals:
    // 左右滑动切换：-1 = 上一张，+1 = 下一张（轻微点击仍走 clicked）
    void swiped(int direction);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void enterEvent(QEnterEvent *event) override { QAbstractButton::enterEvent(event); update(); }
    void leaveEvent(QEvent *event) override { QAbstractButton::leaveEvent(event); update(); }

private:
    QString m_title;
    QString m_camera;
    QString m_hint;      // 无缩略图时的居中提示文字
    bool m_cover = false; // 缩略图是否按格子填充裁切
    QPixmap m_thumb;
    QPoint m_pressPos;
    bool m_swiping = false;   // 本次按下是否已判定为滑动手势
    int m_wheelAcc = 0;       // 滚轮累计量，够一格（120）才切换，避免触控板误连翻
};

// 统计栏单元：上数值 + 下标题
class StatCell : public QWidget
{
public:
    explicit StatCell(const QString &caption,
                      const QString &value = QStringLiteral("0"),
                      QWidget *parent = nullptr);

    void setValue(const QString &value);
    void setCaption(const QString &caption);
    // 首格（当前检测状态）用浅色渐隐底，突出它
    void setAccent(bool accent);

private:
    QLabel *m_valueLabel = nullptr;
    QLabel *m_captionLabel = nullptr;
};

// 主操作按钮：橙色渐变 + 圆形图标 + 文字（纵向排列）
class StartButton : public QAbstractButton
{
public:
    explicit StartButton(QWidget *parent = nullptr);

    void setRunning(bool running);

protected:
    void paintEvent(QPaintEvent *event) override;
    // 悬停态靠 underMouse() 选图，必须重绘才能在离开时复位为 normal
    void enterEvent(QEnterEvent *event) override { QAbstractButton::enterEvent(event); update(); }
    void leaveEvent(QEvent *event) override { QAbstractButton::leaveEvent(event); update(); }

private:
    bool m_running = false;
};

// 浅色弹窗下拉框：QSS 去掉了原生箭头，这里补一个自绘小三角，避免与输入框混淆
class LightCombo : public QComboBox
{
    Q_OBJECT
public:
    explicit LightCombo(QWidget *parent = nullptr) : QComboBox(parent) {}

    // 箭头颜色可调：浅色弹窗用深灰，深色查询条用浅灰
    void setArrowColor(const QColor &color) { m_arrow = color; update(); }
    // 箭头换成切图（设计稿里下拉框右下角的米色角标），传空图则回到自绘三角
    void setArrowPixmap(const QPixmap &pm) { m_arrowPix = pm; update(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor m_arrow = QColor("#7A7A7A");
    QPixmap m_arrowPix;
};

// 密码框掩码字符统一为「X」（设计稿口径）：只作用于挂上它的输入框，不动全局风格
class PasswordMaskStyle : public QProxyStyle
{
public:
    PasswordMaskStyle() : QProxyStyle() {}

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        if (hint == SH_LineEdit_PasswordCharacter)
            return 'X';
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};

// 橙色开关（浅色弹窗内使用）
class ToggleSwitch : public QAbstractButton
{
    Q_OBJECT

public:
    explicit ToggleSwitch(QWidget *parent = nullptr);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override { QAbstractButton::enterEvent(event); update(); }
    void leaveEvent(QEvent *event) override { QAbstractButton::leaveEvent(event); update(); }
};

// 生产走势双 Y 轴折线图（数据由 ProductionDialog 按历史记录汇总后灌入）
class ProductionChart : public QWidget
{
    Q_OBJECT

public:
    struct Sample
    {
        QString label;    // 横轴标签（如 09:00）
        int     output = 0;   // 该小时检测片数（产量）
        double  yield = 0.0;  // 该小时良率（%），无检测时按 0
    };

    explicit ProductionChart(QWidget *parent = nullptr);

    void setSamples(const QVector<Sample> &samples);
    void clearSamples();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF plotRect() const; // 绘制与 hover 命中共用，避免气泡偏移
    int    niceMax() const;  // 左轴取整后的上限

    QVector<Sample> m_samples;
    int m_hover = -1;
};

#endif // WIDGETS_H
