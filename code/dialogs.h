#ifndef DIALOGS_H
#define DIALOGS_H

#include <QDialog>
#include <QImage>
#include <QSet>
#include <QString>

#include "userstore.h"

class LocalImageBrowser;
class QComboBox;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QTableWidget;
class QTableWidgetItem;
class QToolButton;

// 通用浅色提示弹窗（无权限提示、结果提示等，保持与其它弹窗同风格）
class NoticeDialog : public QDialog
{
    Q_OBJECT
public:
    explicit NoticeDialog(const QString &title, const QString &text,
                          QWidget *parent = nullptr);

    static void showNotice(QWidget *parent, const QString &title, const QString &text);
};

// 通用二次确认弹窗（清空图像、删除用户等破坏性操作）
class ConfirmDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ConfirmDialog(const QString &title, const QString &text,
                           const QString &okText = QStringLiteral("确定"),
                           QWidget *parent = nullptr);

    // 返回 true 表示用户确认
    static bool ask(QWidget *parent, const QString &title, const QString &text,
                    const QString &okText = QStringLiteral("确定"));
};

// 用户登录
class LoginDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LoginDialog(QWidget *parent = nullptr);

private:
    void tryLogin();

    QLineEdit *m_user = nullptr;
    QLineEdit *m_pwd = nullptr;
    QLabel *m_error = nullptr;
};

// 修改密码
class ChangePwdDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ChangePwdDialog(QWidget *parent = nullptr);

private:
    QLabel *m_error = nullptr;
};

// 添加用户（交互说明「二、添加/编辑用户」第 1 步）
class AddUserDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AddUserDialog(QWidget *parent = nullptr);

    UserAccount account() const { return m_account; }

private:
    void tryAccept();

    QLineEdit *m_name = nullptr;
    QLineEdit *m_pwd = nullptr;
    QLineEdit *m_pwd2 = nullptr;
    QComboBox *m_role = nullptr;
    QLabel *m_error = nullptr;
    UserAccount m_account;
};

// 用户配置（含权限列；行内编辑 → 保存/取消）
class UserConfigDialog : public QDialog
{
    Q_OBJECT
public:
    explicit UserConfigDialog(QWidget *parent = nullptr);

private:
    void rebuild();
    void updateHeader();
    void tintRow(int row, bool on);
    void beginEdit(const QString &name);
    void commitEdit();
    void cancelEdit();
    void addUser();
    void removeUsers(const QStringList &names);
    void showHint(const QString &text);

    QTableWidget *m_table = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_hint = nullptr;
    QLineEdit *m_search = nullptr;
    QPushButton *m_addBtn = nullptr;
    QPushButton *m_delBtn = nullptr;

    // 编辑态控件（rebuild 时为编辑行创建）
    QLineEdit *m_editName = nullptr;
    QLineEdit *m_editPwd = nullptr;
    QComboBox *m_editRole = nullptr;

    QString m_editing;        // 正在编辑的用户名（空 = 无）
    QSet<QString> m_checked;  // 勾选待删除的用户
};

// 关于
class AboutDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AboutDialog(QWidget *parent = nullptr);
};

// 生产走势
class ProductionDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ProductionDialog(QWidget *parent = nullptr);
};

// 历史记录「查看详情」：拼接大图查看器（滚轮缩放 / 双击 1:1）
class PicturePreviewDialog : public QDialog
{
    Q_OBJECT
public:
    PicturePreviewDialog(const QString &caption, const QImage &image,
                         QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void fitToWindow();
    void setZoom(double factor);

    QImage m_image;
    QScrollArea *m_scroll = nullptr;
    QLabel *m_view = nullptr;
    QLabel *m_hint = nullptr;
    double m_zoom = 0.0;   // 0 = 适应窗口；>0 = 实际缩放比
};

// 缩略图「查看」放大浮层：大图 + 上一张/下一张 + 当前序号
class ImagePreviewDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ImagePreviewDialog(LocalImageBrowser *browser, QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void refresh();

    LocalImageBrowser *m_browser = nullptr;
    QLabel *m_image = nullptr;
    QLabel *m_caption = nullptr;
    QToolButton *m_prev = nullptr;
    QToolButton *m_next = nullptr;
};

#endif // DIALOGS_H
