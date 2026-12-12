#ifndef DIALOGFRAME_H
#define DIALOGFRAME_H

#include <QDialog>
#include <QWidget>

class QToolButton;

// 弹窗统一外壳：去掉原生标题栏，只保留自绘标题条。
// 否则 Windows 原生标题栏会和自绘标题条叠成双标题栏 + 两个关闭按钮。
void setupFramelessDialog(QDialog *dialog);

// 让自绘标题条可拖动窗口（优先系统级拖动，支持贴边/多屏）
void installWindowDrag(QWidget *grip, QDialog *dialog);

// 浅色弹窗标题条：2px 橙色顶线 + 浅灰标题行（标题 + 关闭）
class DialogTitleBar : public QWidget
{
    Q_OBJECT
public:
    explicit DialogTitleBar(QDialog *dialog, const QString &title,
                            QWidget *parent = nullptr);

    QToolButton *closeButton() const { return m_close; }

private:
    QToolButton *m_close = nullptr;
};

#endif // DIALOGFRAME_H
