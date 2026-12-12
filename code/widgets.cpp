#include "widgets.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QScreen>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------- logo

// 品牌图形（对齐 UI 稿）：左上橙色方块 + 橙色右上环弧 + 灰色左下环弧
QPixmap makeLogoTile(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 32.0, size / 32.0);   // 以 32×32 为设计基准

    QLinearGradient orange(0, 0, 32, 32);
    orange.setColorAt(0.0, QColor("#FF9A23"));
    orange.setColorAt(1.0, QColor("#EE5E05"));
    QLinearGradient gray(0, 32, 32, 0);
    gray.setColorAt(0.0, QColor("#7E858E"));
    gray.setColorAt(1.0, QColor("#B6BCC4"));

    // 左上角方块
    p.setPen(Qt::NoPen);
    p.setBrush(orange);
    p.drawRoundedRect(QRectF(2.4, 2.4, 8.4, 8.4), 0.6, 0.6);

    // 环弧：以环中线为椭圆，用粗画笔画出等宽环带
    const QPointF c(16.6, 15.9);
    const qreal midR = 10.4;
    const qreal thick = 7.6;
    const QRectF ring(c.x() - midR, c.y() - midR, midR * 2, midR * 2);

    QPen pen(QBrush(orange), thick, Qt::SolidLine, Qt::FlatCap);
    p.setPen(pen);
    p.drawArc(ring, 96 * 16, -152 * 16);   // 顶部 → 右侧 → 右下

    pen.setBrush(QBrush(gray));
    p.setPen(pen);
    p.drawArc(ring, 176 * 16, 74 * 16);    // 左侧 → 左下

    return pm;
}

// ---------------------------------------------------------------- tool icons

namespace {

void paintToolIcon(QPainter &p, ToolIcon icon, qreal s, const QColor &color,
                   qreal penWidth = 1.4)
{
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, penWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    const qreal k = s / 16.0; // 以 16x16 为设计基准
    p.scale(k, k);

    // 实心图标：先画实心形状，再用 Clear 模式「挖」出加号
    auto punchPlus = [&p](const QPointF &c, qreal arm, qreal width) {
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.setPen(QPen(Qt::black, width, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(c.x() - arm, c.y()), QPointF(c.x() + arm, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - arm), QPointF(c.x(), c.y() + arm));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    };

    switch (icon) {
    case ToolIcon::AddCircle: {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QRectF(1.6, 1.6, 12.8, 12.8));
        punchPlus(QPointF(8, 8), 3.4, 2.0);
        break;
    }
    case ToolIcon::FolderPlus: {
        QPainterPath folder;
        folder.moveTo(1.2, 3.8);
        folder.lineTo(6.0, 3.8);
        folder.lineTo(7.4, 5.6);
        folder.lineTo(14.8, 5.6);
        folder.lineTo(14.8, 13.2);
        folder.lineTo(1.2, 13.2);
        folder.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(folder);
        punchPlus(QPointF(8.6, 9.5), 2.6, 1.7);
        break;
    }
    case ToolIcon::Export: {
        p.drawPolyline(QPolygonF() << QPointF(2.6, 10.4) << QPointF(2.6, 13.4)
                                   << QPointF(13.4, 13.4) << QPointF(13.4, 10.4));
        p.drawLine(QPointF(8.0, 2.6), QPointF(8.0, 10.6));
        p.drawPolyline(QPolygonF() << QPointF(5.2, 7.6) << QPointF(8.0, 10.5)
                                   << QPointF(10.8, 7.6));
        break;
    }
    case ToolIcon::Clear: {
        p.drawLine(QPointF(2.8, 4.7), QPointF(13.2, 4.7));
        p.drawPolyline(QPolygonF() << QPointF(6.4, 4.7) << QPointF(6.4, 2.9)
                                   << QPointF(9.6, 2.9) << QPointF(9.6, 4.7));
        p.drawPolyline(QPolygonF() << QPointF(4.3, 4.7) << QPointF(5.1, 13.2)
                                   << QPointF(10.9, 13.2) << QPointF(11.7, 4.7));
        p.drawLine(QPointF(6.9, 7.0), QPointF(7.1, 11.2));
        p.drawLine(QPointF(9.1, 7.0), QPointF(8.9, 11.2));
        break;
    }
    case ToolIcon::ZoomIn:
    case ToolIcon::ZoomOut: {
        p.drawEllipse(QRectF(2.0, 2.0, 9.4, 9.4));
        p.drawLine(QPointF(10.4, 10.4), QPointF(14.2, 14.2));
        p.drawLine(QPointF(4.7, 6.7), QPointF(10.7, 6.7));
        if (icon == ToolIcon::ZoomIn)
            p.drawLine(QPointF(7.7, 3.7), QPointF(7.7, 9.7));
        break;
    }
    case ToolIcon::OneToOne: {
        p.drawRoundedRect(QRectF(1.3, 3.2, 13.4, 9.6), 1.6, 1.6);
        QFont f = p.font();
        f.setPixelSize(6);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(1.3, 3.2, 13.4, 9.6), Qt::AlignCenter, QStringLiteral("1:1"));
        break;
    }
    case ToolIcon::Fit: {
        p.drawRoundedRect(QRectF(1.3, 3.2, 13.4, 9.6), 1.6, 1.6);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        QPainterPath arrow;
        arrow.moveTo(5.0, 10.6);
        arrow.lineTo(11.2, 5.4);
        arrow.lineTo(11.2, 8.0);
        arrow.lineTo(9.2, 8.0);
        arrow.lineTo(9.2, 10.6);
        arrow.closeSubpath();
        p.drawPath(arrow);
        break;
    }
    case ToolIcon::Maximize: {
        // 四角外扩 + 斜箭头：图像窗口最大化
        p.drawPolyline(QPolygonF() << QPointF(2.2, 5.6) << QPointF(2.2, 2.2)
                                   << QPointF(5.6, 2.2));
        p.drawPolyline(QPolygonF() << QPointF(10.4, 2.2) << QPointF(13.8, 2.2)
                                   << QPointF(13.8, 5.6));
        p.drawPolyline(QPolygonF() << QPointF(13.8, 10.4) << QPointF(13.8, 13.8)
                                   << QPointF(10.4, 13.8));
        p.drawPolyline(QPolygonF() << QPointF(5.6, 13.8) << QPointF(2.2, 13.8)
                                   << QPointF(2.2, 10.4));
        p.drawLine(QPointF(6.2, 9.8), QPointF(9.8, 6.2));
        p.drawLine(QPointF(6.2, 6.2), QPointF(9.8, 9.8));
        break;
    }
    case ToolIcon::Close: {
        p.drawLine(QPointF(4.2, 4.2), QPointF(11.8, 11.8));
        p.drawLine(QPointF(11.8, 4.2), QPointF(4.2, 11.8));
        break;
    }
    case ToolIcon::Eye:
    case ToolIcon::EyeOff: {
        QPainterPath eye;
        eye.moveTo(1.6, 8.0);
        eye.quadTo(8.0, 2.6, 14.4, 8.0);
        eye.quadTo(8.0, 13.4, 1.6, 8.0);
        p.setBrush(Qt::NoBrush);
        p.drawPath(eye);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(8, 8), 2.1, 2.1);
        if (icon == ToolIcon::EyeOff) {
            p.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(2.6, 13.4), QPointF(13.4, 2.6));
        }
        break;
    }
    case ToolIcon::User: {
        p.drawEllipse(QRectF(5.4, 2.4, 5.2, 5.2));
        QPainterPath body;
        body.moveTo(2.8, 14.0);
        body.quadTo(3.2, 9.4, 8.0, 9.4);
        body.quadTo(12.8, 9.4, 13.2, 14.0);
        p.setBrush(Qt::NoBrush);
        p.drawPath(body);
        break;
    }
    case ToolIcon::Lock: {
        p.drawRoundedRect(QRectF(3.6, 7.2, 8.8, 6.6), 1.6, 1.6);
        QRectF shackle(5.0, 3.2, 6.0, 6.4);
        p.drawArc(shackle, 0 * 16, 180 * 16);
        break;
    }
    case ToolIcon::Search: {
        p.drawEllipse(QRectF(2.6, 2.6, 8.4, 8.4));
        p.drawLine(QPointF(10.4, 10.4), QPointF(14.0, 14.0));
        break;
    }
    case ToolIcon::Edit: {
        QPainterPath pen;
        pen.moveTo(2.6, 13.4);
        pen.lineTo(3.6, 10.2);
        pen.lineTo(10.6, 3.2);
        pen.lineTo(12.8, 5.4);
        pen.lineTo(5.8, 12.4);
        pen.closeSubpath();
        p.setBrush(Qt::NoBrush);
        p.drawPath(pen);
        break;
    }
    case ToolIcon::Trash: {
        p.drawLine(QPointF(2.6, 4.4), QPointF(13.4, 4.4));
        p.drawPolyline(QPolygonF() << QPointF(6.2, 4.4) << QPointF(6.2, 2.6)
                                   << QPointF(9.8, 2.6) << QPointF(9.8, 4.4));
        p.drawPolyline(QPolygonF() << QPointF(4.2, 4.4) << QPointF(5.0, 13.4)
                                   << QPointF(11.0, 13.4) << QPointF(11.8, 4.4));
        break;
    }
    case ToolIcon::Chart: {
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(2.4, 8.6, 2.6, 5.0));
        p.drawRect(QRectF(6.7, 5.2, 2.6, 8.4));
        p.drawRect(QRectF(11.0, 2.4, 2.6, 11.2));
        break;
    }
    case ToolIcon::Calendar: {
        p.drawRoundedRect(QRectF(2.2, 3.8, 11.6, 9.8), 1.4, 1.4);
        p.drawLine(QPointF(2.2, 6.8), QPointF(13.8, 6.8));
        p.drawLine(QPointF(5.2, 2.2), QPointF(5.2, 5.0));
        p.drawLine(QPointF(10.8, 2.2), QPointF(10.8, 5.0));
        break;
    }
    case ToolIcon::Plus: {
        p.drawLine(QPointF(3.0, 8.0), QPointF(13.0, 8.0));
        p.drawLine(QPointF(8.0, 3.0), QPointF(8.0, 13.0));
        break;
    }
    case ToolIcon::Minus: {
        p.drawLine(QPointF(3.0, 8.0), QPointF(13.0, 8.0));
        break;
    }
    case ToolIcon::Bell: {
        QPainterPath bell;
        bell.moveTo(2.8, 11.2);
        bell.lineTo(13.2, 11.2);
        bell.quadTo(11.8, 9.8, 11.8, 6.4);
        bell.quadTo(11.8, 3.0, 8.0, 3.0);
        bell.quadTo(4.2, 3.0, 4.2, 6.4);
        bell.quadTo(4.2, 9.8, 2.8, 11.2);
        bell.closeSubpath();
        p.drawPath(bell);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(8.0, 12.6), 1.1, 1.1);
        break;
    }
    case ToolIcon::ChevronDown: {
        p.drawPolyline(QPolygonF() << QPointF(4.0, 6.0)
                                   << QPointF(8.0, 10.0)
                                   << QPointF(12.0, 6.0));
        break;
    }
    }
}

} // namespace

QIcon makeToolIcon(ToolIcon icon, int size, const QColor &color, qreal pen)
{
    QColor disabled = color;
    disabled.setAlpha(90);

    auto render = [icon, size, pen](const QColor &c) {
        const int scale = 2; // 2x 采样，保证 HiDPI 下清晰
        QPixmap pm(size * scale, size * scale);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paintToolIcon(p, icon, size * scale, c, pen);
        p.end();
        pm.setDevicePixelRatio(scale);
        return pm;
    };

    QIcon result;
    result.addPixmap(render(color), QIcon::Normal);
    result.addPixmap(render(disabled), QIcon::Disabled);
    return result;
}

// ---------------------------------------------------------------- canvas

CanvasWidget::CanvasWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(240, 200);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);          // hover 十字线/坐标
    setCursor(Qt::OpenHandCursor);   // 手型光标提示可拖拽
    setFocusPolicy(Qt::StrongFocus);
}

void CanvasWidget::setPixmap(const QPixmap &pixmap)
{
    m_pixmap = pixmap;
    m_image = QImage();
    m_panOffset = QPointF(0, 0);     // 换图重置平移
    m_activeMarker = -1;
    // 换图必须丢弃显示缩放缓存，否则会画出上一张图
    m_scaledCache = QImage();
    m_scaledTarget = QSize();
    m_scaledKey = 0;
    m_baseCache = QImage();
    m_baseKey = 0;
    update();
}

void CanvasWidget::setImage(const QImage &image)
{
    m_image = image;
    m_pixmap = QPixmap();
    m_panOffset = QPointF(0, 0);
    m_activeMarker = -1;
    m_scaledCache = QImage();
    m_scaledTarget = QSize();
    m_scaledKey = 0;
    m_baseCache = QImage();
    m_baseKey = 0;
    update();
}

QSize CanvasWidget::sourceSize() const
{
    return m_image.isNull() ? m_pixmap.size() : m_image.size();
}

void CanvasWidget::setPlaceholderText(const QString &text)
{
    m_placeholder = text;
    update();
}

void CanvasWidget::setGridVisible(bool visible)
{
    m_grid = visible;
    update();
}

void CanvasWidget::setZoom(qreal zoom)
{
    m_zoom = zoom <= 0.0 ? 0.0 : qBound(0.05, zoom, 32.0);
    update();
}

void CanvasWidget::zoomIn()
{
    const qreal base = m_zoom > 0.0 ? m_zoom : fitScale();
    setZoom(base * 1.25);
}

void CanvasWidget::zoomOut()
{
    const qreal base = m_zoom > 0.0 ? m_zoom : fitScale();
    setZoom(base / 1.25);
}

void CanvasWidget::fitToWindow()
{
    m_panOffset = QPointF(0, 0);
    setZoom(0.0);
}

void CanvasWidget::actualSize()
{
    setZoom(1.0);
}

void CanvasWidget::setDefectMarkers(const QVector<DefectMarker> &markers)
{
    m_markers = markers;
    m_activeMarker = markers.isEmpty() ? -1 : 0;
    update();
}

void CanvasWidget::setActiveMarker(int index)
{
    m_activeMarker = (index >= 0 && index < m_markers.size()) ? index : -1;
    update();
}

void CanvasWidget::clearDefectMarkers()
{
    m_markers.clear();
    m_activeMarker = -1;
    update();
}

qreal CanvasWidget::fitScale() const
{
    const QSize src = sourceSize();
    if (src.isEmpty() || src.width() <= 0 || src.height() <= 0)
        return 1.0;
    return qMin(width() * 0.96 / src.width(), height() * 0.96 / src.height());
}

// 显示用缩放：拼接图宽度 15000+，画布只有 ~700 px。
// 一步 SmoothTransformation 从 15000 缩到 700，每个目标像素只跨 20 个源像素采样，
// 细节被平均掉，现场反馈就是「拼接图很模糊」。
// 做法：先按 1/2 逐级缩到「不小于目标宽度的 2 的幂」（每级只跨 2 个源像素，
// 等价于面积平均），这层结果按源图缓存；最后再从它平滑落到实际目标尺寸。
// 这样拖窗口改大小时只有最后一步（≤2 倍）要算，不会卡；重绘则直接命中缓存。
QImage CanvasWidget::scaledForDisplay(const QSize &target)
{
    if (target.isEmpty())
        return QImage();
    const QImage src = m_image.isNull() ? m_pixmap.toImage() : m_image;
    if (src.isNull())
        return QImage();

    const qint64 key = src.cacheKey();
    if (!m_scaledCache.isNull() && m_scaledKey == key && m_scaledTarget == target)
        return m_scaledCache;

    // 基准宽度：不小于目标宽度、且是 2 的幂（目标 672 → 1024）
    int baseW = 1;
    while (baseW < target.width() && baseW < src.width())
        baseW <<= 1;
    if (baseW > src.width())
        baseW = src.width();

    if (m_baseCache.isNull() || m_baseKey != key || m_baseWidth != baseW) {
        QImage cur = src;
        while (cur.width() / 2 >= baseW) {
            const int w = cur.width() / 2;
            const int h = qMax(1, qRound(qreal(cur.height()) * w / cur.width()));
            cur = cur.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        m_baseCache = cur;
        m_baseWidth = baseW;
        m_baseKey = key;
    }

    m_scaledCache = m_baseCache.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_scaledTarget = target;
    m_scaledKey = key;
    return m_scaledCache;
}

// 图像在控件中的绘制矩形（含平移）：保持与 paintEvent 完全一致的定位逻辑
QRectF CanvasWidget::imageRect() const
{
    const qreal scale = m_zoom > 0.0 ? m_zoom : fitScale();
    const QSize src = sourceSize();
    const qreal w = src.width() * scale;
    const qreal h = src.height() * scale;
    const qreal x = (width() - w) / 2.0 + m_panOffset.x();
    const qreal y = (height() - h) / 2.0 + m_panOffset.y();
    return QRectF(x, y, w, h);
}

QPointF CanvasWidget::widgetToImage(const QPointF &p) const
{
    const QRectF r = imageRect();
    if (r.width() <= 0 || r.height() <= 0)
        return QPointF();
    const QSize src = sourceSize();
    return QPointF((p.x() - r.left()) / r.width() * src.width(),
                   (p.y() - r.top()) / r.height() * src.height());
}

// 命中测试：返回图像坐标点落在的缺陷框索引，未命中返回 -1
int CanvasWidget::hitTest(const QPointF &imagePos) const
{
    for (int i = m_markers.size() - 1; i >= 0; --i) {
        if (m_markers.at(i).box.contains(imagePos))
            return i;
    }
    return -1;
}

void CanvasWidget::wheelEvent(QWheelEvent *event)
{
    if (sourceSize().isEmpty()) {
        QWidget::wheelEvent(event);
        return;
    }
    const int delta = event->angleDelta().y();
    if (delta == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    // 以光标位置为中心缩放：缩放前后保持光标下的图像点不动
    const QPointF cursor = QPointF(event->position().x(), event->position().y());
    const QPointF imgBefore = widgetToImage(cursor);
    const qreal base = m_zoom > 0.0 ? m_zoom : fitScale();
    const qreal next = qBound(0.05, delta > 0 ? base * 1.15 : base / 1.15, 32.0);
    m_zoom = next;
    // 调整平移，使同一图像点仍位于光标下
    const QRectF r = imageRect();
    const QSize srcSize = sourceSize();
    const QPointF anchor = QPointF(r.left() + imgBefore.x() / srcSize.width() * r.width(),
                                   r.top() + imgBefore.y() / srcSize.height() * r.height());
    m_panOffset += cursor - anchor;
    update();
    event->accept();
}

void CanvasWidget::mousePressEvent(QMouseEvent *event)
{
    if (sourceSize().isEmpty() || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const QPointF pos = QPointF(event->position().x(), event->position().y());
    const QPointF img = widgetToImage(pos);
    const int idx = hitTest(img);
    if (idx >= 0)
        setActiveMarker(idx);
    emit imageClicked(img, idx);
    m_panning = true;
    m_lastMouse = pos;
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void CanvasWidget::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = QPointF(event->position().x(), event->position().y());
    m_hover = pos;
    m_hovering = true;
    if (m_panning && !sourceSize().isEmpty()) {
        m_panOffset += pos - m_lastMouse;
        m_lastMouse = pos;
    }
    emit hoverPosChanged(widgetToImage(pos));
    update();
    QWidget::mouseMoveEvent(event);
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_panning) {
        m_panning = false;
        setCursor(Qt::OpenHandCursor);
        event->accept();
    }
    QWidget::mouseReleaseEvent(event);
}

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    Q_UNUSED(event)
    if (!sourceSize().isEmpty())
        fitToWindow();   // 双击复位：适应窗口
}

void CanvasWidget::leaveEvent(QEvent *event)
{
    m_hovering = false;
    update();
    QWidget::leaveEvent(event);
}

void CanvasWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);

    // 棋盘格底纹（表示「无图像 / 透明」区域，格距与 UI 稿一致）
    static QPixmap checker;
    if (checker.isNull()) {
        checker = QPixmap(32, 32);
        QPainter cp(&checker);
        cp.fillRect(0, 0, 32, 32, QColor("#1F2122"));
        cp.fillRect(0, 0, 16, 16, QColor("#252728"));
        cp.fillRect(16, 16, 16, 16, QColor("#252728"));
    }
    p.fillRect(rect(), QBrush(checker));

    if (m_grid) {
        p.setPen(QPen(QColor("#2F343C"), 1));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

    const QSize srcSize = sourceSize();
    if (!srcSize.isEmpty()) {
        const QRectF r = imageRect();
        const qreal scale = m_zoom > 0.0 ? m_zoom : fitScale();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        if (r.width() <= srcSize.width() * 0.5) {
            // 大幅缩小（适应窗口）：整幅走逐级降采样 + 缓存，细节保留比一步平滑更多
            const QSize target(qMax(1, qRound(r.width())), qMax(1, qRound(r.height())));
            const QImage scaled = scaledForDisplay(target);
            p.drawImage(QPointF(qRound(r.left()), qRound(r.top())), scaled);
        } else if (!m_image.isNull()) {
            // 放大 / 接近 1:1：只把可见区域从原图取样绘制。
            // 之前这里永远是「整幅 15000×2000 缩到画布」，所以放大后看到的还是被
            // 缩过一次的模糊图；改成按区域取样后，1:1 就是真正的原像素。
            const QRectF vis = r.intersected(QRectF(rect()));
            if (!vis.isEmpty()) {
                QRect sRect(qFloor((vis.left() - r.left()) / r.width() * srcSize.width()),
                            qFloor((vis.top() - r.top()) / r.height() * srcSize.height()),
                            qCeil(vis.width() / r.width() * srcSize.width()) + 1,
                            qCeil(vis.height() / r.height() * srcSize.height()) + 1);
                sRect = sRect.intersected(QRect(QPoint(0, 0), srcSize));
                if (!sRect.isEmpty()) {
                    const QRectF dRect(r.left() + sRect.left() * r.width() / srcSize.width(),
                                       r.top() + sRect.top() * r.height() / srcSize.height(),
                                       sRect.width() * r.width() / srcSize.width(),
                                       sRect.height() * r.height() / srcSize.height());
                    p.drawImage(dRect, m_image, QRectF(sRect));
                }
            }
        } else {
            p.drawPixmap(r, m_pixmap, QRectF(m_pixmap.rect()));
        }

        // 缺陷框标注：原图坐标 → 控件坐标
        for (int i = 0; i < m_markers.size(); ++i) {
            const DefectMarker &mk = m_markers.at(i);
            const QRectF br(r.left() + mk.box.left() / srcSize.width() * r.width(),
                            r.top() + mk.box.top() / srcSize.height() * r.height(),
                            mk.box.width() / srcSize.width() * r.width(),
                            mk.box.height() / srcSize.height() * r.height());
            const bool active = (i == m_activeMarker);
            p.setPen(QPen(active ? QColor("#FFB74D") : mk.color, active ? 2.5 : 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawRect(br);
            // 缺陷名标签（用字符串值拷贝，避免引用在重绘中失效）
            const QString name = mk.name;
            if (!name.isEmpty()) {
                QRectF tag(br.left(), qMax(0.0, br.top() - 16),
                           qMax(48.0, double(name.size() * 12)), 16);
                p.fillRect(tag, active ? QColor("#F76900") : QColor("#B0711A"));
                p.setPen(Qt::white);
                p.drawText(tag, Qt::AlignCenter, name);
            }
        }

        // hover 十字线与图像坐标
        if (m_hovering && r.contains(m_hover)) {
            p.setPen(QPen(QColor(255, 255, 255, 120), 1, Qt::DashLine));
            p.drawLine(QPointF(m_hover.x(), r.top()), QPointF(m_hover.x(), r.bottom()));
            p.drawLine(QPointF(r.left(), m_hover.y()), QPointF(r.right(), m_hover.y()));
            const QPointF img = widgetToImage(m_hover);
            const QString tip = QStringLiteral("X:%1  Y:%2  %3%")
                                    .arg(qRound(img.x())).arg(qRound(img.y()))
                                    .arg(qRound(scale * 100));
            p.setPen(QColor("#E8EDF3"));
            QRectF tag(6, height() - 24, 190, 18);
            p.fillRect(tag, QColor(0, 0, 0, 160));
            p.drawText(tag, Qt::AlignLeft | Qt::AlignVCenter, tip);
        }
    } else if (!m_placeholder.isEmpty()) {
        p.setPen(QColor("#77808D"));
        const QString ph = m_placeholder;
        p.drawText(rect(), Qt::AlignCenter, ph);
    }
}

// ------------------------------------------------------- canvas maximize

CanvasMaxDialog::CanvasMaxDialog(const CanvasWidget *source, QWidget *parent)
    : QDialog(parent)
{
    setObjectName("canvasMaxDialog");
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setModal(true);
    setStyleSheet(QStringLiteral("QDialog#canvasMaxDialog{background:#0F1115;}"));

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // 顶部提示条：说明退出方式与当前交互
    auto *bar = new QWidget(this);
    bar->setObjectName("canvasMaxBar");
    bar->setFixedHeight(30);
    bar->setStyleSheet(QStringLiteral("QWidget#canvasMaxBar{background:#171A1F;}"));
    auto *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(14, 0, 8, 0);
    bh->setSpacing(8);
    auto *title = new QLabel(QStringLiteral("拼接大图（窗口最大化）"), bar);
    title->setStyleSheet(QStringLiteral("color:#E8EDF3;font-size:12px;"));
    bh->addWidget(title);
    bh->addStretch();
    auto *hint = new QLabel(QStringLiteral("滚轮缩放 · 拖动平移 · 双击复位 · Esc 退出"), bar);
    hint->setStyleSheet(QStringLiteral("color:#78828F;font-size:11px;"));
    bh->addWidget(hint);
    auto *closeBtn = new QToolButton(bar);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setAutoRaise(true);
    closeBtn->setFixedSize(24, 22);
    closeBtn->setIcon(makeToolIcon(ToolIcon::Close, 14, QColor("#D8DEE6")));
    closeBtn->setIconSize(QSize(14, 14));
    connect(closeBtn, &QToolButton::clicked, this, &QDialog::accept);
    bh->addWidget(closeBtn);
    v->addWidget(bar);

    m_canvas = new CanvasWidget(this);
    m_canvas->setGridVisible(false);
    if (source) {
        if (!source->sourceImage().isNull())
            m_canvas->setImage(source->sourceImage());
        else
            m_canvas->setPixmap(source->pixmap());
        m_canvas->setDefectMarkers(source->defectMarkers());
        m_canvas->setActiveMarker(source->activeMarker());
    }
    v->addWidget(m_canvas, 1);

    // 铺满所在屏幕
    if (QWidget *owner = parent ? parent->window() : nullptr) {
        if (QScreen *screen = owner->screen())
            setGeometry(screen->geometry());
    }
}

void CanvasMaxDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

void CanvasMaxDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // 窗口尺寸到位后按实际可视区重新适配，避免沿用创建时的小尺寸导致图像溢出
    if (m_canvas)
        m_canvas->fitToWindow();
}

// ---------------------------------------------------------------- thumb

DefectThumb::DefectThumb(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    // 可点击、也可左右滑动切换图片：手型提示"可拖"
    setCursor(Qt::OpenHandCursor);
    setMinimumSize(120, 90);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_Hover, true);
    setToolTip(QStringLiteral("点击查看缺陷 · 左右滑动或滚轮切换图片"));
}

void DefectThumb::mousePressEvent(QMouseEvent *event)
{
    m_pressPos = event->position().toPoint();
    m_swiping = false;
    QAbstractButton::mousePressEvent(event);
}

void DefectThumb::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        const QPoint d = event->position().toPoint() - m_pressPos;
        // 横向位移超过阈值且明显大于纵向位移 → 判定为滑动，不再当作点击
        if (!m_swiping && qAbs(d.x()) >= 24 && qAbs(d.x()) > qAbs(d.y())) {
            m_swiping = true;
            setDown(false);
            setCursor(Qt::ClosedHandCursor);
        }
    }
    QAbstractButton::mouseMoveEvent(event);
}

void DefectThumb::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_swiping) {
        const int dx = event->position().toPoint().x() - m_pressPos.x();
        m_swiping = false;
        setDown(false);
        setCursor(Qt::OpenHandCursor);
        if (qAbs(dx) >= 24)
            emit swiped(dx < 0 ? 1 : -1);
        event->accept();
        return;
    }
    QAbstractButton::mouseReleaseEvent(event);
}

// 滚轮切换：向下滚 = 下一条，向上滚 = 上一条（与左右滑动同一条通路）
void DefectThumb::wheelEvent(QWheelEvent *event)
{
    const int dy = event->angleDelta().y();
    if (dy == 0) {
        QAbstractButton::wheelEvent(event);
        return;
    }
    // 触控板会连续发小 delta：累计够一格（120）才切一张，换向时重新计数
    if (m_wheelAcc != 0 && ((m_wheelAcc > 0) != (dy > 0)))
        m_wheelAcc = 0;
    m_wheelAcc += dy;
    if (qAbs(m_wheelAcc) >= 120) {
        m_wheelAcc = 0;
        emit swiped(dy < 0 ? 1 : -1);
    }
    event->accept();
}

void DefectThumb::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void DefectThumb::setCamera(const QString &camera)
{
    m_camera = camera;
    update();
}

void DefectThumb::setThumb(const QPixmap &pixmap)
{
    m_thumb = pixmap;
    update();
}

void DefectThumb::setHint(const QString &hint)
{
    m_hint = hint;
    update();
}

void DefectThumb::setCoverFit(bool cover)
{
    m_cover = cover;
    update();
}

void DefectThumb::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);

    const bool on = isChecked();
    const int kHeader = 18;
    const bool hasHeader = !m_title.isEmpty();
    const QRectF cell = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

    // 图像区
    p.fillRect(QRectF(cell.left(), cell.top() + (hasHeader ? kHeader : 0),
                      cell.width(), cell.height() - (hasHeader ? kHeader : 0)),
               QColor("#19191A"));

    // 标题条：未选中浅色 + 深色字，选中橙色 + 白字（与进阶版 UI 稿一致）
    if (hasHeader) {
        const QRectF head(cell.left(), cell.top(), cell.width(), kHeader);
        p.fillRect(head, QColor(on ? "#F76900" : "#E6E7EB"));
        p.setPen(QPen(QColor(on ? "#C25300" : "#C9CBD2"), 1));
        p.drawLine(head.bottomLeft(), head.bottomRight());

        QFont f = font();
        f.setPixelSize(11);
        p.setFont(f);
        p.setPen(QColor(on ? "#FFFFFF" : "#333333"));
        p.drawText(head.adjusted(8, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter, m_title);
        p.setPen(QColor(on ? "#FFE2C8" : "#6B6F76"));
        p.drawText(head.adjusted(8, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter, m_camera);
    }

    QRectF content = cell.adjusted(4, (hasHeader ? kHeader : 0) + 4, -4, -4);
    if (!m_thumb.isNull()) {
        if (m_cover) {
            // 填充：按格子尺寸放大（保持比例）后居中裁切，长条状缺陷不会缩成一条线
            const QPixmap scaled =
                m_thumb.scaled(content.size().toSize(), Qt::KeepAspectRatioByExpanding,
                               Qt::SmoothTransformation);
            p.save();
            p.setClipRect(content);
            p.drawPixmap(static_cast<int>(content.center().x() - scaled.width() / 2.0),
                         static_cast<int>(content.center().y() - scaled.height() / 2.0),
                         scaled);
            p.restore();
        } else {
            const QPixmap scaled =
                m_thumb.scaled(content.size().toSize(), Qt::KeepAspectRatio,
                               Qt::SmoothTransformation);
            p.drawPixmap(static_cast<int>(content.center().x() - scaled.width() / 2.0),
                         static_cast<int>(content.center().y() - scaled.height() / 2.0),
                         scaled);
        }
    } else if (!m_hint.isEmpty()) {
        // 无缩略图时的提示：居中灰字，说明该格为什么是空的
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(QColor("#7A828E"));
        p.drawText(content, Qt::AlignCenter | Qt::TextWordWrap, m_hint);
    }

    // 选中态：整块橙色描边；悬停：细橙边（资源板 hover 规范）
    if (on) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#F76900"), 2));
        p.drawRect(QRectF(rect()).adjusted(1, 1, -1, -1));
    } else if (underMouse()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#F76900"), 1));
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

// ---------------------------------------------------------------- stat cell

StatCell::StatCell(const QString &caption, const QString &value, QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(8, 6, 8, 6);
    v->setSpacing(0);
    v->setAlignment(Qt::AlignCenter);

    m_valueLabel = new QLabel(value, this);
    m_valueLabel->setObjectName("statValue");
    m_valueLabel->setAlignment(Qt::AlignCenter);

    m_captionLabel = new QLabel(caption, this);
    m_captionLabel->setObjectName("statLabel");
    m_captionLabel->setAlignment(Qt::AlignCenter);

    v->addWidget(m_valueLabel);
    v->addWidget(m_captionLabel);
}

void StatCell::setValue(const QString &value)
{
    m_valueLabel->setText(value);
    // NG / OK 用设计稿的大号状态字，其余指标保持常规字号
    const bool big = (value == QLatin1String("NG") || value == QLatin1String("OK"));
    const bool ng = (value == QLatin1String("NG"));
    if (m_valueLabel->property("big").toBool() != big
        || m_valueLabel->property("ng").toBool() != ng) {
        m_valueLabel->setProperty("big", big);
        m_valueLabel->setProperty("ng", ng);
        m_valueLabel->style()->unpolish(m_valueLabel);
        m_valueLabel->style()->polish(m_valueLabel);
    }
}

void StatCell::setCaption(const QString &caption)
{
    m_captionLabel->setText(caption);
}

void StatCell::setAccent(bool accent)
{
    setObjectName(accent ? QStringLiteral("statCellAccent") : QString());
    style()->unpolish(this);
    style()->polish(this);
}

// ---------------------------------------------------------------- light combo

void LightCombo::paintEvent(QPaintEvent *event)
{
    QComboBox::paintEvent(event);

    QPainter p(this);
    if (!m_arrowPix.isNull()) {
        // 切图角标：贴在输入框右下角（设计稿的位置），不画自绘三角
        p.drawPixmap(width() - m_arrowPix.width() - 2,
                     height() - m_arrowPix.height() - 2, m_arrowPix);
        return;
    }
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal cx = width() - 13.0;
    const qreal cy = height() / 2.0 + 1.0;
    QPolygonF tri;
    tri << QPointF(cx - 4.0, cy - 2.5) << QPointF(cx + 4.0, cy - 2.5)
        << QPointF(cx, cy + 3.0);
    p.setPen(Qt::NoPen);
    p.setBrush(m_arrow);
    p.drawPolygon(tri);
}

// ---------------------------------------------------------------- start button

StartButton::StartButton(QWidget *parent)
    : QAbstractButton(parent)
{
    setCursor(Qt::PointingHandCursor);
    // 设计稿：按钮 140×116（1920）→ 117×96（1600），与状态卡等高
    setMinimumSize(117, 96);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    setAttribute(Qt::WA_Hover, true);
}

void StartButton::setRunning(bool running)
{
    m_running = running;
    update();
}

void StartButton::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    // 设计稿切图：开始/停止检测按钮（normal/hover/pressed/disable 四态）
    const bool on = isEnabled();
    const bool hot = underMouse() && on;
    const bool down = isDown() && on;
    QString key;
    if (!on)
        key = m_running ? QStringLiteral("stop_disable.png") : QStringLiteral("start_disable.png");
    else if (m_running)
        key = down ? QStringLiteral("stop_click.png")
                   : (hot ? QStringLiteral("stop_hover.png") : QStringLiteral("stop_normal.png"));
    else
        key = down ? QStringLiteral("start_click.png")
                   : (hot ? QStringLiteral("start_hover.png") : QStringLiteral("start_normal.png"));
    const QPixmap pm = uiPixmap(key);
    if (pm.isNull())
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawPixmap(rect(), pm);
}

// ---------------------------------------------------------------- toggle

ToggleSwitch::ToggleSwitch(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(38, 20);
}

QSize ToggleSwitch::sizeHint() const
{
    return QSize(38, 20);
}

void ToggleSwitch::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    // 设计稿切图：橙色开关（on/off × normal/hover/disable）
    const bool enabled = isEnabled();
    const bool hot = underMouse() && enabled;
    QString key;
    if (isChecked())
        key = !enabled ? QStringLiteral("switch_on_disable_crop.png")
              : hot ? QStringLiteral("switch_on_hover_crop.png")
                    : QStringLiteral("switch_on_normal_crop.png");
    else
        key = !enabled ? QStringLiteral("switch_off_disable_crop.png")
              : hot ? QStringLiteral("switch_off_hover_crop.png")
                    : QStringLiteral("switch_off_normal_crop.png");
    const QPixmap pm = uiPixmap(key);
    if (pm.isNull())
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawPixmap(rect(), pm);
}

// ---------------------------------------------------------------- chart

ProductionChart::ProductionChart(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumHeight(300);
}

void ProductionChart::setSamples(const QVector<Sample> &samples)
{
    m_samples = samples;
    m_hover = -1;
    update();
}

void ProductionChart::clearSamples()
{
    m_samples.clear();
    m_hover = -1;
    update();
}

QRectF ProductionChart::plotRect() const
{
    return QRectF(rect()).adjusted(56, 42, -58, -52);
}

int ProductionChart::niceMax() const
{
    int maxOut = 0;
    for (const Sample &s : m_samples)
        maxOut = qMax(maxOut, s.output);
    const int cands[] = {4, 8, 10, 20, 40, 50, 100, 200, 400, 800, 1600, 3200, 6400};
    for (int c : cands) {
        if (maxOut <= c)
            return c;
    }
    return qMax(1, ((maxOut + 999) / 1000) * 1000);
}

void ProductionChart::mouseMoveEvent(QMouseEvent *event)
{
    if (m_samples.isEmpty()) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    const QRectF plot = plotRect();
    int index = -1;
    if (plot.width() > 1 && m_samples.size() > 1) {
        const qreal rel = (event->position().x() - plot.left()) / plot.width();
        const qreal step = 1.0 / (m_samples.size() - 1.0);
        index = static_cast<int>(std::lround(rel / step));
        index = std::clamp(index, 0, static_cast<int>(m_samples.size()) - 1);
    }
    if (index != m_hover) {
        m_hover = index;
        update();
    }
}

void ProductionChart::leaveEvent(QEvent *event)
{
    Q_UNUSED(event)
    m_hover = -1;
    update();
}

void ProductionChart::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 浅色图表（进阶版弹窗内为白底）
    p.fillRect(rect(), QColor("#FFFFFF"));
    p.setPen(QPen(QColor("#E4E4E4"), 1));
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    QFont small = font();
    small.setPixelSize(10);
    p.setFont(small);

    // 无数据：给出明确空状态，而不是画一条假曲线
    if (m_samples.isEmpty()) {
        p.setPen(QColor("#9A9A9A"));
        p.drawText(rect().adjusted(0, -10, 0, 0), Qt::AlignCenter,
                   QStringLiteral("暂无生产数据\n完成检测后按小时自动汇总（近 24 小时）"));
        return;
    }

    const QRectF plot = plotRect();
    const int count = m_samples.size();
    const int yMax = niceMax();

    // 横向网格 + 左右刻度（左：产量，右：良率）
    const int rows = 4;
    for (int i = 0; i <= rows; ++i) {
        const qreal y = plot.top() + plot.height() * i / rows;
        p.setPen(QPen(QColor("#EDEDED"), 1));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));

        p.setPen(QColor("#7A7A7A"));
        const int outValue = yMax - yMax * i / rows;
        p.drawText(QRectF(2, y - 8, 46, 16), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(outValue));

        const int yieldValue = 100 - 100 * i / rows;
        p.drawText(QRectF(plot.right() + 8, y - 8, 46, 16),
                   Qt::AlignLeft | Qt::AlignVCenter, QString::number(yieldValue));
    }

    // 纵轴时间刻度：最多 8 个标签，避免 24 小时挤在一起
    const int step = qMax(1, static_cast<int>(std::ceil(count / 8.0)));
    auto drawTick = [&](int tick) {
        const qreal x = plot.left() + plot.width() * tick / (count - 1.0);
        p.setPen(QPen(QColor("#F2F2F2"), 1));
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
        p.setPen(QColor("#8A8A8A"));
        p.drawText(QRectF(x - 22, plot.bottom() + 6, 44, 14), Qt::AlignCenter,
                   m_samples.at(tick).label);
    };
    for (int tick = 0; tick < count; tick += step)
        drawTick(tick);
    // 末点若不落在步长上，补一个「当前小时」，方便看最新一段
    if ((count - 1) % step != 0 && count - 1 - step >= 0)
        drawTick(count - 1);

    // 轴标题
    p.setPen(QColor("#7A7A7A"));
    p.drawText(QRectF(plot.right() - 64, plot.bottom() + 26, 64, 14),
               Qt::AlignRight, QStringLiteral("时间"));
    p.save();
    p.translate(13, plot.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-40, -14, 80, 14), Qt::AlignCenter, QStringLiteral("产量(片)"));
    p.restore();
    p.save();
    p.translate(width() - 14, plot.center().y());
    p.rotate(90);
    p.drawText(QRectF(-40, -12, 80, 12), Qt::AlignCenter, QStringLiteral("良率(%)"));
    p.restore();

    // 图例（左上角）
    {
        const qreal lx = plot.left() + 4;
        const qreal ly = plot.top() - 26;
        p.setPen(QPen(QColor("#FF7500"), 2));
        p.drawLine(QPointF(lx, ly + 6), QPointF(lx + 16, ly + 6));
        p.setBrush(QColor("#FF7500"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(lx + 8, ly + 6), 2.4, 2.4);
        p.setPen(QColor("#555555"));
        p.drawText(QRectF(lx + 22, ly - 1, 62, 14), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("产量(片)"));

        const qreal lx2 = lx + 92;
        p.setPen(QPen(QColor("#3C8DAD"), 1.6, Qt::DashLine));
        p.drawLine(QPointF(lx2, ly + 6), QPointF(lx2 + 16, ly + 6));
        p.setPen(QColor("#555555"));
        p.drawText(QRectF(lx2 + 22, ly - 1, 62, 14), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("良率(%)"));
    }

    // 折线与数据点
    QPolygonF outPoly;
    QPolygonF yieldPoly;
    for (int i = 0; i < count; ++i) {
        const qreal x = plot.left() + plot.width() * i / (count - 1.0);
        const Sample &s = m_samples.at(i);
        outPoly << QPointF(x, plot.bottom() - plot.height() * s.output / qreal(yMax));
        yieldPoly << QPointF(x, plot.bottom() - plot.height() * s.yield / 100.0);
    }

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#3C8DAD"), 1.5, Qt::DashLine));
    p.drawPolyline(yieldPoly);

    p.setPen(QPen(QColor("#FF7500"), 1.8));
    p.drawPolyline(outPoly);
    p.setBrush(QColor("#FF7500"));
    p.setPen(Qt::NoPen);
    for (const QPointF &pt : outPoly)
        p.drawEllipse(pt, 2.0, 2.0);

    // hover 提示：同时标出产量与良率
    if (m_hover >= 0 && m_hover < count) {
        const Sample &s = m_samples.at(m_hover);
        const qreal x = plot.left() + plot.width() * m_hover / (count - 1.0);
        p.setPen(QPen(QColor("#C8C8C8"), 1, Qt::DashLine));
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));

        const QPointF outPt(x, plot.bottom() - plot.height() * s.output / qreal(yMax));
        const QPointF yieldPt(x, plot.bottom() - plot.height() * s.yield / 100.0);
        p.setBrush(QColor("#FFFFFF"));
        p.setPen(QPen(QColor("#FF7500"), 2));
        p.drawEllipse(outPt, 3.5, 3.5);
        p.setPen(QPen(QColor("#3C8DAD"), 2));
        p.drawEllipse(yieldPt, 3.0, 3.0);

        const QString tip = QStringLiteral("%1\n产量：%2 片\n良率：%3%")
                                .arg(s.label)
                                .arg(s.output)
                                .arg(QString::number(s.yield, 'f', 1));
        const QFontMetrics fm(font());
        int tw = 0;
        for (const QString &line : tip.split(QLatin1Char('\n')))
            tw = qMax(tw, fm.horizontalAdvance(line));
        tw += 24;
        const int th = fm.height() * 3 + 16;

        qreal bx = x + 14;
        if (bx + tw > width() - 8)
            bx = x - tw - 14;
        const qreal by = plot.top() + 10;

        const QRectF box(bx, by, tw, th);
        p.setPen(QPen(QColor("#E0E0E0"), 1));
        p.setBrush(QColor(255, 255, 255, 240));
        p.drawRoundedRect(box, 3, 3);
        p.setPen(QColor("#333333"));
        p.drawText(box.adjusted(10, 6, -10, -6), Qt::AlignLeft | Qt::AlignVCenter, tip);
    }
}
