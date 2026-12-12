#include "dialogframe.h"
#include "widgets.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace {

// 拖动无边框弹窗：系统级拖动优先（保留 Win11 贴边），不支持时手动移动。
class WindowDragFilter : public QObject
{
public:
    WindowDragFilter(QDialog *dialog, QObject *parent)
        : QObject(parent), m_dialog(dialog) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (!qobject_cast<QWidget *>(watched) || !m_dialog)
            return QObject::eventFilter(watched, event);

        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() != Qt::LeftButton)
                break;
            if (startSystemMove())
                return true;
            m_dragging = true;
            m_offset = me->globalPosition().toPoint()
                       - m_dialog->frameGeometry().topLeft();
            return true;
        }
        case QEvent::MouseMove: {
            if (!m_dragging)
                break;
            auto *me = static_cast<QMouseEvent *>(event);
            if (!(me->buttons() & Qt::LeftButton)) {
                m_dragging = false;
                break;
            }
            m_dialog->move(me->globalPosition().toPoint() - m_offset);
            return true;
        }
        case QEvent::MouseButtonRelease:
            m_dragging = false;
            break;
        default:
            break;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    bool startSystemMove()
    {
        if (!m_dialog->windowHandle())
            m_dialog->winId();  // 确保原生窗口已创建
        QWindow *handle = m_dialog->windowHandle();
        return handle && handle->startSystemMove();
    }

    QDialog *m_dialog = nullptr;
    QPoint m_offset;
    bool m_dragging = false;
};

} // namespace

void setupFramelessDialog(QDialog *dialog)
{
    // 自绘标题条已经提供标题和关闭按钮，原生边框必须去掉；
    // 边界由 theme::light() 中 #lightDialog 的 1px 边框绘制。
    dialog->setWindowFlag(Qt::FramelessWindowHint, true);
}

void installWindowDrag(QWidget *grip, QDialog *dialog)
{
    if (!grip || !dialog)
        return;
    grip->installEventFilter(new WindowDragFilter(dialog, grip));
}

DialogTitleBar::DialogTitleBar(QDialog *dialog, const QString &title, QWidget *parent)
    : QWidget(parent)
{
    setObjectName("dlgTitleBar");
    // 设计稿：弹窗顶部 2px 橙线 + 30px 深灰标题条（标题浅字、右上浅色 ×）
    setFixedHeight(32);
    setAttribute(Qt::WA_StyledBackground, true);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto *accent = new QWidget(this);
    accent->setObjectName("dlgAccent");
    accent->setFixedHeight(2);
    v->addWidget(accent);

    auto *h = new QHBoxLayout;
    h->setContentsMargins(16, 0, 8, 0);
    h->setSpacing(8);

    auto *label = new QLabel(title, this);
    label->setObjectName("dlgTitleText");

    m_close = new QToolButton(this);
    m_close->setObjectName("dlgClose");
    m_close->setIcon(makeToolIcon(ToolIcon::Close, 13, QColor("#CFCFCF")));   // 深色标题条上浅色 ×
    m_close->setIconSize(QSize(13, 13));
    m_close->setFixedSize(28, 26);
    m_close->setAutoRaise(true);
    m_close->setCursor(Qt::PointingHandCursor);
    m_close->setToolTip(QStringLiteral("关闭"));
    if (dialog)
        connect(m_close, &QToolButton::clicked, dialog, &QDialog::reject);

    h->addWidget(label);
    h->addStretch();
    h->addWidget(m_close);
    v->addLayout(h);

    if (dialog)
        installWindowDrag(this, dialog);
}
