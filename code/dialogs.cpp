#include "dialogs.h"
#include "dialogframe.h"
#include "historystore.h"
#include "imagebrowser.h"
#include "theme.h"
#include "userstore.h"
#include "widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QTableWidget>
#include <QToolButton>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <functional>

// 进阶版弹窗统一外壳：自绘标题条 / 浅色内容区 / 浅灰页脚
// 标题条与去原生边框逻辑统一放在 dialogframe.cpp。
namespace {

QWidget *footerBar(QDialog *dlg, bool withCancel, const QString &okText = QStringLiteral("确定"),
                   const std::function<void()> &onOk = {})
{
    auto *bar = new QWidget(dlg);
    bar->setObjectName("dlgFooter");
    bar->setFixedHeight(38);

    auto *h = new QHBoxLayout(bar);
    h->setContentsMargins(12, 6, 14, 6);
    h->setSpacing(8);
    h->addStretch();

    auto *ok = new QPushButton(okText, bar);
    ok->setCursor(Qt::PointingHandCursor);
    ok->setFixedSize(92, 26);
    if (onOk) {
        // 由调用方校验后再决定是否关闭
        QObject::connect(ok, &QPushButton::clicked, dlg, [onOk]() { onOk(); });
    } else {
        QObject::connect(ok, &QPushButton::clicked, dlg, &QDialog::accept);
    }
    h->addWidget(ok);

    if (withCancel) {
        auto *cancel = new QPushButton(QStringLiteral("取消"), bar);
        cancel->setCursor(Qt::PointingHandCursor);
        cancel->setFixedSize(92, 26);
        QObject::connect(cancel, &QPushButton::clicked, dlg, &QDialog::reject);
        h->addWidget(cancel);
    }
    return bar;
}

// 消息类弹窗图标：橙色圆底 + 白色符号（对齐设计稿「?」圆形图标）
QPixmap messageIcon(int size, const QColor &fill, const QString &glyph)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawEllipse(QRectF(0, 0, size, size));

    QFont f = p.font();
    f.setPixelSize(qRound(size * 0.58));
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor("#FFFFFF"));
    p.drawText(QRectF(0, -1, size, size), Qt::AlignCenter, glyph);
    return pm;
}

struct MessageParts {
    QWidget *body = nullptr;
    QPushButton *ok = nullptr;
    QPushButton *cancel = nullptr;
};

// 设计稿的消息/确认弹窗：无标题条、白底 + 右上角关闭、圆形问号 + 灰色正文、按钮居中
MessageParts buildMessageDialog(QDialog *dlg, const QString &text, const QString &glyph,
                                const QString &okText, bool withCancel,
                                int textWidth = 214)
{
    MessageParts parts;

    auto *body = new QWidget(dlg);
    body->setObjectName("msgBody");
    body->setAttribute(Qt::WA_StyledBackground, true);
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(0, 0, 0, 0);
    bv->setSpacing(0);

    // 顶部：仅一个关闭按钮，同时作为拖动区（无标题条）
    auto *topStrip = new QWidget(body);
    topStrip->setFixedHeight(30);
    auto *th = new QHBoxLayout(topStrip);
    th->setContentsMargins(0, 4, 8, 0);
    th->addStretch();

    auto *close = new QToolButton(topStrip);
    close->setObjectName("msgClose");
    close->setIcon(makeToolIcon(ToolIcon::Close, 11, QColor("#9A9A9A")));
    close->setIconSize(QSize(11, 11));
    close->setFixedSize(22, 22);
    close->setAutoRaise(true);
    close->setCursor(Qt::PointingHandCursor);
    close->setToolTip(QStringLiteral("关闭"));
    QObject::connect(close, &QToolButton::clicked, dlg, &QDialog::reject);
    th->addWidget(close);
    installWindowDrag(topStrip, dlg);
    bv->addWidget(topStrip);

    // 上下留白按设计稿放大，避免消息体显得扁平
    bv->addSpacing(34);

    // 图标 + 正文（正文灰字，自动换行）
    auto *row = new QHBoxLayout;
    row->setContentsMargins(34, 0, 24, 0);
    row->setSpacing(12);

    auto *icon = new QLabel(body);
    icon->setPixmap(messageIcon(30, QColor("#F0801E"), glyph));
    icon->setFixedSize(30, 30);
    row->addWidget(icon, 0, Qt::AlignVCenter);

    auto *message = new QLabel(text, body);
    message->setWordWrap(true);
    message->setStyleSheet(QStringLiteral("color:#8C8C8C;font-size:13px;background:transparent;"));
    // 正文按内容宽度参与居中：短文本时「图标 + 文字」作为一组落在弹窗中部
    message->setMinimumWidth(180);
    message->setMaximumWidth(textWidth);
    row->addWidget(message, 0);
    row->addStretch(1);
    bv->addLayout(row);

    // 按钮居中：主操作在前、取消在后（设计稿顺序）
    auto *btnRow = new QHBoxLayout;
    btnRow->setContentsMargins(28, 30, 28, 18);
    btnRow->setSpacing(10);
    btnRow->addStretch();

    auto *ok = new QPushButton(body);
    ok->setCursor(Qt::PointingHandCursor);
    ok->setToolTip(okText);
    if (okText == QStringLiteral("确定")) {
        ok->setObjectName(QStringLiteral("imgOkBtn"));
        ok->setFixedSize(86, 28);
    } else {
        ok->setText(okText);
        ok->setFixedSize(84, 30);
        ok->setStyleSheet(QStringLiteral(
            "QPushButton{background:#F0801E;border:none;border-radius:2px;color:#FFFFFF;"
            "font-size:13px;padding:0;}"
            "QPushButton:hover{background:#F89038;}"
            "QPushButton:pressed{background:#D96F12;}"));
    }
    btnRow->addWidget(ok);
    parts.ok = ok;

    if (withCancel) {
        auto *cancel = new QPushButton(body);
        cancel->setObjectName(QStringLiteral("imgCancelBtn"));
        cancel->setCursor(Qt::PointingHandCursor);
        cancel->setToolTip(QStringLiteral("取消"));
        cancel->setFixedSize(86, 28);
        btnRow->addWidget(cancel);
        parts.cancel = cancel;
    }

    btnRow->addStretch();
    bv->addLayout(btnRow);

    parts.body = body;
    return parts;
}

QWidget *formRow(const QString &text, QWidget *field, int labelWidth = 76)
{
    auto *row = new QWidget;
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(10);

    auto *label = new QLabel(text);
    label->setObjectName("formLabel");
    label->setFixedWidth(labelWidth);

    h->addWidget(label);
    h->addWidget(field, 1);
    return row;
}

// 密码输入 + 眼睛开关；withLeadIcon 时左侧带锁图标（登录框用）
QWidget *passwordField(const QString &placeholder, bool withLeadIcon = false)
{
    auto *holder = new QFrame;
    holder->setObjectName("iconField");
    holder->setFixedHeight(32);
    auto *h = new QHBoxLayout(holder);
    h->setContentsMargins(8, 0, 4, 0);
    h->setSpacing(6);

    if (withLeadIcon) {
        auto *iconLabel = new QLabel(holder);
        iconLabel->setPixmap(uiPixmap("ic_lock.png").scaled(15, 15, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        h->addWidget(iconLabel);
    }

    auto *edit = new QLineEdit;
    edit->setEchoMode(QLineEdit::Password);
    edit->setStyle(new PasswordMaskStyle());   // 掩码字符用 X（设计稿口径）
    edit->setPlaceholderText(placeholder);
    edit->setFrame(false);
    edit->setStyleSheet(QStringLiteral(
        "QLineEdit{border:none;background:transparent;font-size:12px;color:#333;}"));

    auto *eye = new QToolButton(holder);
    eye->setCursor(Qt::PointingHandCursor);
    eye->setCheckable(true);
    eye->setFixedSize(24, 24);
    eye->setAutoRaise(true);
    eye->setIcon(uiIcon("ic_show.png"));
    eye->setIconSize(QSize(15, 15));
    QObject::connect(eye, &QToolButton::toggled, edit, [edit, eye](bool on) {
        edit->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        eye->setIcon(uiIcon(on ? QStringLiteral("ic_hide.png")
                                                 : QStringLiteral("ic_show.png")));
    });

    h->addWidget(edit, 1);
    h->addWidget(eye);
    return holder;
}

// 带前置图标的输入行（登录框：用户）
QWidget *iconField(ToolIcon icon, const QString &placeholder, const QString &text = QString())
{
    auto *holder = new QFrame;
    holder->setObjectName("iconField");
    holder->setFixedHeight(32);
    auto *h = new QHBoxLayout(holder);
    h->setContentsMargins(8, 0, 8, 0);
    h->setSpacing(6);

    auto *iconLabel = new QLabel(holder);
    iconLabel->setPixmap(makeToolIcon(icon, 15, QColor("#8A8A8A")).pixmap(15, 15));

    auto *edit = new QLineEdit(text, holder);
    edit->setPlaceholderText(placeholder);
    edit->setFrame(false);
    edit->setStyleSheet(QStringLiteral(
        "QLineEdit{border:none;background:transparent;font-size:12px;color:#333;}"));

    h->addWidget(iconLabel);
    h->addWidget(edit, 1);
    return holder;
}

// 带标签的密码行
QWidget *passwordRow(const QString &text, const QString &placeholder, int labelWidth = 76)
{
    return formRow(text, passwordField(placeholder), labelWidth);
}

} // namespace

// ---------------------------------------------------------------- login

LoginDialog::LoginDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("用户登录"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(300, 212);   // 设计稿为紧凑弹窗，按钮下无大留白
    setStyleSheet(theme::light());

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    v->addWidget(new DialogTitleBar(this,QStringLiteral("用户登录")));

    auto *body = new QWidget(this);
    body->setObjectName("dlgBody");
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(20, 22, 20, 20);
    bv->setSpacing(10);

    const UserStore &store = UserStore::instance();
    const QString defaultUser = store.currentUserName().isEmpty()
                                    ? QStringLiteral("SuperAdmin")
                                    : store.currentUserName();

    auto *userRow = iconField(ToolIcon::User, QStringLiteral("用户名"), defaultUser);
    auto *pwdRow = passwordField(QStringLiteral("请输入密码"), true);
    m_user = userRow->findChild<QLineEdit *>();
    m_pwd = pwdRow->findChild<QLineEdit *>();
    if (m_pwd)
        m_pwd->clear();

    m_error = new QLabel(body);
    m_error->setStyleSheet(QStringLiteral("color:#D8433A;font-size:11px;"));
    m_error->setFixedHeight(14);

    auto *loginBtn = new QPushButton(QStringLiteral("登 录"), body);
    loginBtn->setCursor(Qt::PointingHandCursor);
    loginBtn->setFixedHeight(32);
    loginBtn->setStyleSheet(QStringLiteral(
        "QPushButton{background:#EDEDEE;border:1px solid #D2D2D2;border-radius:2px;color:#333;}"
        "QPushButton:hover{background:#DCDCDC;}"));
    connect(loginBtn, &QPushButton::clicked, this, &LoginDialog::tryLogin);
    if (m_pwd)
        connect(m_pwd, &QLineEdit::returnPressed, this, &LoginDialog::tryLogin);

    bv->addWidget(userRow);
    bv->addWidget(pwdRow);
    bv->addWidget(m_error);
    bv->addSpacing(2);
    bv->addWidget(loginBtn);

    v->addWidget(body, 1);
}

void LoginDialog::tryLogin()
{
    if (!m_user || !m_pwd || !m_error)
        return;

    const QString name = m_user->text().trimmed();
    const QString pwd = m_pwd->text();
    UserStore &store = UserStore::instance();

    if (name.isEmpty()) {
        m_error->setText(QStringLiteral("请输入用户名"));
        m_user->setFocus();
        return;
    }
    if (!store.contains(name)) {
        m_error->setText(QStringLiteral("用户「%1」不存在").arg(name));
        m_user->setFocus();
        return;
    }
    if (!store.authenticate(name, pwd)) {
        m_error->setText(QStringLiteral("密码不正确"));
        m_pwd->selectAll();
        m_pwd->setFocus();
        return;
    }

    m_error->clear();
    store.setCurrentUser(name);
    accept();
}

// ---------------------------------------------------------------- change password

ChangePwdDialog::ChangePwdDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("修改密码"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(400, 300);
    setStyleSheet(theme::light());

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    v->addWidget(new DialogTitleBar(this,QStringLiteral("修改密码")));

    auto *body = new QWidget(this);
    body->setObjectName("dlgBody");
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(20, 18, 20, 10);
    bv->setSpacing(10);

    auto *userEdit = new QLineEdit(UserStore::instance().currentUserName(), body);
    userEdit->setReadOnly(true);
    userEdit->setMinimumHeight(30);

    auto *oldRow = passwordRow(QStringLiteral("旧密码"), QStringLiteral("请输入密码"));
    auto *newRow = passwordRow(QStringLiteral("新密码"), QStringLiteral("请输入新密码"));
    auto *cfmRow = passwordRow(QStringLiteral("确认密码"), QStringLiteral("请输入新密码"));
    QLineEdit *oldEdit = oldRow->findChild<QLineEdit *>();
    QLineEdit *newEdit = newRow->findChild<QLineEdit *>();
    QLineEdit *cfmEdit = cfmRow->findChild<QLineEdit *>();

    m_error = new QLabel(body);
    m_error->setStyleSheet(QStringLiteral("color:#D8433A;font-size:11px;"));
    m_error->setFixedHeight(14);

    bv->addWidget(formRow(QStringLiteral("用户名称"), userEdit));
    bv->addWidget(oldRow);
    bv->addWidget(newRow);
    bv->addWidget(cfmRow);
    bv->addWidget(m_error);
    bv->addStretch();

    v->addWidget(body, 1);
    v->addWidget(footerBar(this, true, QStringLiteral("确认"),
                           [this, oldEdit, newEdit, cfmEdit]() {
        if (!m_error || !oldEdit || !newEdit || !cfmEdit)
            return;
        if (newEdit->text().isEmpty()) {
            m_error->setText(QStringLiteral("新密码不能为空"));
            return;
        }
        if (newEdit->text() != cfmEdit->text()) {
            m_error->setText(QStringLiteral("两次输入的新密码不一致"));
            return;
        }
        QString err;
        if (!UserStore::instance().changePassword(
                UserStore::instance().currentUserName(), oldEdit->text(),
                newEdit->text(), &err)) {
            m_error->setText(err);
            return;
        }
        m_error->clear();
        accept();
    }));
}

// ---------------------------------------------------------------- notice

NoticeDialog::NoticeDialog(const QString &title, const QString &text, QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(title);
    setModal(true);
    setupFramelessDialog(this);
    setStyleSheet(theme::light());
    setFixedWidth(340);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // 设计稿：白色消息体 + 右上关闭 + 圆形图标 + 灰字 + 居中「确定」
    const MessageParts parts = buildMessageDialog(this, text, QStringLiteral("!"),
                                                  QStringLiteral("确定"), false, 292);
    v->addWidget(parts.body);
    connect(parts.ok, &QPushButton::clicked, this, &QDialog::accept);
    parts.ok->setDefault(true);

    v->activate();
    adjustSize();
    setFixedHeight(height());
}

void NoticeDialog::showNotice(QWidget *parent, const QString &title, const QString &text)
{
    NoticeDialog dialog(title, text, parent);
    dialog.exec();
}

// ------------------------------------------------------- confirm (二次确认)

ConfirmDialog::ConfirmDialog(const QString &title, const QString &text,
                             const QString &okText, QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(title);
    setModal(true);
    setupFramelessDialog(this);
    setStyleSheet(theme::light());
    setFixedWidth(340);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // 设计稿：白底、无标题条、橙色圆形问号 + 灰字正文、确定/取消居中
    const MessageParts parts = buildMessageDialog(this, text, QStringLiteral("?"),
                                                  okText, true);
    v->addWidget(parts.body);

    connect(parts.ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(parts.cancel, &QPushButton::clicked, this, &QDialog::reject);
    parts.ok->setDefault(true);

    // 高度由正文行数决定，避免出现大片空白
    v->activate();
    adjustSize();
    setFixedHeight(height());
}

bool ConfirmDialog::ask(QWidget *parent, const QString &title, const QString &text,
                        const QString &okText)
{
    ConfirmDialog dialog(title, text, okText, parent);
    return dialog.exec() == QDialog::Accepted;
}

// ---------------------------------------------------------------- add user

AddUserDialog::AddUserDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("添加用户"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(400, 300);
    setStyleSheet(theme::light());

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    v->addWidget(new DialogTitleBar(this, QStringLiteral("添加用户")));

    auto *body = new QWidget(this);
    body->setObjectName("dlgBody");
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(20, 18, 20, 10);
    bv->setSpacing(10);

    m_name = new QLineEdit(body);
    m_name->setMinimumHeight(32);
    m_name->setPlaceholderText(QStringLiteral("请输入用户名称"));

    auto *pwdRow = passwordRow(QStringLiteral("输入密码"), QStringLiteral("请输入密码"));
    auto *pwd2Row = passwordRow(QStringLiteral("确认密码"), QStringLiteral("请输入新密码"));
    auto *roleRow = new QWidget(body);
    auto *roleLayout = new QHBoxLayout(roleRow);
    roleLayout->setContentsMargins(0, 0, 0, 0);
    roleLayout->setSpacing(10);
    auto *roleLabel = new QLabel(QStringLiteral("用户权限"), roleRow);
    roleLabel->setObjectName("formLabel");
    roleLabel->setFixedWidth(76);
    m_role = new LightCombo(roleRow);
    m_role->setMinimumHeight(32);
    for (UserRole role : {UserRole::All, UserRole::Engineer, UserRole::Operator}) {
        m_role->addItem(userRoleTitle(role));
        m_role->setItemData(m_role->count() - 1, userRoleDescription(role), Qt::ToolTipRole);
    }
    m_role->setToolTip(userRoleDescription(UserRole::All));
    connect(m_role, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (m_role)
            m_role->setToolTip(userRoleDescription(
                userRoleFromKey(m_role->currentText())));
    });
    roleLayout->addWidget(roleLabel);
    roleLayout->addWidget(m_role, 1);

    m_pwd = pwdRow->findChild<QLineEdit *>();
    m_pwd2 = pwd2Row->findChild<QLineEdit *>();

    m_error = new QLabel(body);
    m_error->setStyleSheet(QStringLiteral("color:#D8433A;font-size:11px;"));
    m_error->setFixedHeight(14);

    bv->addWidget(formRow(QStringLiteral("用户名称"), m_name));
    bv->addWidget(pwdRow);
    bv->addWidget(pwd2Row);
    bv->addWidget(roleRow);
    bv->addWidget(m_error);
    bv->addStretch();

    v->addWidget(body, 1);
    v->addWidget(footerBar(this, true, QStringLiteral("确定"),
                           [this]() { tryAccept(); }));
}

void AddUserDialog::tryAccept()
{
    if (!m_name || !m_pwd || !m_pwd2 || !m_role || !m_error)
        return;

    const QString name = m_name->text().trimmed();
    if (name.isEmpty()) {
        m_error->setText(QStringLiteral("请输入用户名称"));
        m_name->setFocus();
        return;
    }
    if (UserStore::instance().contains(name)) {
        m_error->setText(QStringLiteral("用户「%1」已存在").arg(name));
        m_name->selectAll();
        m_name->setFocus();
        return;
    }
    if (m_pwd->text().isEmpty()) {
        m_error->setText(QStringLiteral("请输入密码"));
        m_pwd->setFocus();
        return;
    }
    if (m_pwd->text() != m_pwd2->text()) {
        m_error->setText(QStringLiteral("两次输入的密码不一致"));
        m_pwd2->selectAll();
        m_pwd2->setFocus();
        return;
    }

    m_account.name = name;
    m_account.password = m_pwd->text();
    m_account.role = userRoleFromKey(m_role->currentText());
    m_error->clear();
    accept();
}

// ---------------------------------------------------------------- user config

UserConfigDialog::UserConfigDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("用户配置"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(840, 540);
    setStyleSheet(theme::light());

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    v->addWidget(new DialogTitleBar(this,QStringLiteral("用户配置")));

    auto *body = new QWidget(this);
    body->setObjectName("dlgBody");
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(20, 16, 20, 12);
    bv->setSpacing(12);

    // 标题 + 搜索框
    auto *headRow = new QHBoxLayout;
    headRow->setSpacing(12);
    m_title = new QLabel(QStringLiteral("所有用户（0）"), body);
    m_title->setObjectName("formGroupTitle");
    m_search = new QLineEdit(body);
    m_search->setPlaceholderText(QStringLiteral("请输入搜索用户名"));
    m_search->setFixedSize(160, 26);
    m_search->addAction(makeToolIcon(ToolIcon::Search, 14, QColor("#8C8C8C")),
                        QLineEdit::TrailingPosition);
    // 图5：搜索框紧跟在标题右侧，不贴到最右边
    headRow->addWidget(m_title);
    headRow->addSpacing(30);
    headRow->addWidget(m_search);
    headRow->addStretch();
    bv->addLayout(headRow);

    // 工具栏
    auto *tools = new QHBoxLayout;
    tools->setSpacing(8);
    m_addBtn = new QPushButton(body);
    m_delBtn = new QPushButton(body);
    m_addBtn->setObjectName(QStringLiteral("imgAddBtn"));
    m_delBtn->setObjectName(QStringLiteral("imgDelBtn"));
    m_addBtn->setToolTip(QStringLiteral("添加"));
    m_delBtn->setToolTip(QStringLiteral("删除"));
    m_addBtn->setCursor(Qt::PointingHandCursor);
    m_delBtn->setCursor(Qt::PointingHandCursor);
    m_addBtn->setFixedSize(72, 24);
    m_delBtn->setFixedSize(72, 24);
    tools->addWidget(m_addBtn);
    tools->addWidget(m_delBtn);
    tools->addStretch();
    bv->addLayout(tools);

    // 操作提示（校验失败 / 权限不足）
    m_hint = new QLabel(body);
    m_hint->setStyleSheet(QStringLiteral("color:#D8433A;font-size:11px;"));
    m_hint->setVisible(false);
    bv->addWidget(m_hint);

    // 用户表：勾选 | 用户 | 密码 | 权限 | 操作
    m_table = new QTableWidget(0, 5, body);
    m_table->setObjectName(QStringLiteral("userTable"));
    m_table->setHorizontalHeaderLabels({QString(), QStringLiteral("用户"),
                                        QStringLiteral("密码"), QStringLiteral("权限"),
                                        QStringLiteral("操作")});
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(35);
    m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    m_table->horizontalHeader()->setFixedHeight(34);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->horizontalHeader()->setHighlightSections(false);
    // 组合 2814：表头 #E0E0E0、常规字重 #666 文字、竖分隔线 #B3B3B3，无底边线
    m_table->horizontalHeader()->setStyleSheet(QStringLiteral(
        "QHeaderView::section{background-color:#E0E0E0;color:#666666;"
        "border:none;border-right:1px solid #B3B3B3;"
        "padding:5px 10px;font-size:12px;font-weight:400;}"));
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->setColumnWidth(0, 34);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_table->setColumnWidth(1, 170);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
    m_table->setColumnWidth(3, 260);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Fixed);
    m_table->setColumnWidth(4, 100);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);   // 图5：表体无竖网格线
    m_table->setAlternatingRowColors(true);   // 图5：隔行浅灰底
    // 图5：行高亮只由「勾选」驱动（整行浅橙底），表格本身不做选中态
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setFocusPolicy(Qt::NoFocus);
    m_table->setMouseTracking(false);
    m_table->viewport()->setMouseTracking(false);
    m_table->viewport()->setAttribute(Qt::WA_Hover, false);

    bv->addWidget(m_table, 1);

    v->addWidget(body, 1);
    v->addWidget(footerBar(this, true));

    // ---- 信号 ----
    if (m_search) {
        connect(m_search, &QLineEdit::textChanged, this, [this](const QString &) {
            rebuild();
        });
    }
    connect(m_addBtn, &QPushButton::clicked, this, &UserConfigDialog::addUser);
    connect(m_delBtn, &QPushButton::clicked, this, [this]() {
        if (m_checked.isEmpty()) {
            showHint(QStringLiteral("请先勾选需要删除的用户"));
            return;
        }
        removeUsers(m_checked.values());
    });

    // 权限不足时整页只读（正常入口已被拦截，此处为兜底）
    const bool canManage = UserStore::instance().canManageUsers();
    if (!canManage) {
        if (m_addBtn)
            m_addBtn->setEnabled(false);
        if (m_delBtn)
            m_delBtn->setEnabled(false);
        showHint(QStringLiteral("当前权限仅可查看用户列表，无法修改"));
    }

    rebuild();
}

void UserConfigDialog::showHint(const QString &text)
{
    if (!m_hint)
        return;
    m_hint->setText(text);
    m_hint->setVisible(!text.isEmpty());
}

void UserConfigDialog::updateHeader()
{
    if (!m_title)
        return;
    m_title->setText(QStringLiteral("所有用户（%1）")
                         .arg(UserStore::instance().users().size()));
}

void UserConfigDialog::rebuild()
{
    if (!m_table)
        return;

    UserStore &store = UserStore::instance();
    if (!m_editing.isEmpty() && !store.contains(m_editing))
        m_editing.clear();

    const QString filter = m_search ? m_search->text().trimmed() : QString();
    QList<UserAccount> list;
    for (const UserAccount &u : store.users()) {
        if (filter.isEmpty() || u.name.contains(filter, Qt::CaseInsensitive))
            list.append(u);
    }

    m_editName = nullptr;
    m_editPwd = nullptr;
    m_editRole = nullptr;

    const bool canManage = store.canManageUsers();
    const QColor editBg(QStringLiteral("#FFF1E6"));
    const QString editStyle = QStringLiteral(
        "QLineEdit{background:#FFFFFF;border:1px solid #BFBFBF;border-radius:2px;"
        "padding:0 9px;font-size:12px;color:#666666;"
        "selection-background-color:#E6E6E6;selection-color:#333333;}"
        "QLineEdit:focus{border-color:#A6A6A6;}");
    const QString viewStyle = QStringLiteral("color:#666666;font-size:12px;background:transparent;");

    auto tint = [](QWidget *cell, const QColor &color) {
        // 表格处于 QSS 主题下，palette 背景会被样式覆盖，这里直接给单元格上色
        cell->setStyleSheet(QStringLiteral("background-color:%1;").arg(color.name()));
    };

    // 清理上一轮生成的单元格控件。
    // setRowCount(0) 对 cellWidget 的销毁是延迟的，若直接重建会造成控件堆积、
    // findChild 命中已从界面移除的旧控件（表现为点「保存」改错了行）。
    for (int r = 0; r < m_table->rowCount(); ++r) {
        for (int c = 0; c < m_table->columnCount(); ++c) {
            if (QWidget *w = m_table->cellWidget(r, c)) {
                m_table->removeCellWidget(r, c);
                w->hide();
                w->setParent(nullptr);   // 脱离对象树，避免被 findChildren 命中
                w->deleteLater();
            }
        }
    }
    m_table->clearContents();
    m_table->setRowCount(0);
    for (int row = 0; row < list.size(); ++row) {
        const UserAccount u = list.at(row);
        const bool editing = (!m_editing.isEmpty() && u.name == m_editing);

        m_table->insertRow(row);
        m_table->setRowHeight(row, 35);
        const bool checkedRow = m_checked.contains(u.name);

        // ---- 0 勾选 ----
        auto *checkCell = new QWidget(m_table);
        auto *ch = new QHBoxLayout(checkCell);
        ch->setContentsMargins(0, 0, 0, 0);
        ch->setAlignment(Qt::AlignCenter);
        auto *check = new QCheckBox(checkCell);
        check->setChecked(m_checked.contains(u.name));
        check->setEnabled(canManage);
        ch->addWidget(check);
        if (editing || checkedRow)
            tint(checkCell, editBg);
        m_table->setCellWidget(row, 0, checkCell);
        connect(check, &QCheckBox::toggled, this, [this, name = u.name, row](bool on) {
            if (on)
                m_checked.insert(name);
            else
                m_checked.remove(name);
            tintRow(row, on);   // 图5：勾选行整行浅橙底
            // 设计稿：未勾选任何用户时，工具栏【删除】按钮置灰不可点
            if (m_delBtn)
                m_delBtn->setEnabled(!m_checked.isEmpty()
                                     && UserStore::instance().canManageUsers());
        });

        // ---- 1 用户 ----
        if (editing) {
            auto *cell = new QWidget(m_table);
            auto *h = new QHBoxLayout(cell);
            h->setContentsMargins(11, 4, 10, 4);
            auto *edit = new QLineEdit(u.name, cell);
            edit->setObjectName(QStringLiteral("userNameEdit"));
            edit->setFixedHeight(27);
            edit->setStyleSheet(editStyle);
            h->addWidget(edit);
            tint(cell, editBg);
            m_table->setCellWidget(row, 1, cell);
            m_editName = edit;
            edit->setFocus();
            edit->selectAll();
        } else {
            auto *item = new QTableWidgetItem(u.name);
            item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            if (checkedRow)
                item->setBackground(editBg);
            m_table->setItem(row, 1, item);
        }

        // ---- 2 密码 ----
        if (editing) {
            auto *cell = new QWidget(m_table);
            auto *h = new QHBoxLayout(cell);
            h->setContentsMargins(11, 4, 10, 4);
            auto *edit = new QLineEdit(u.password, cell);
            edit->setObjectName(QStringLiteral("userPwdEdit"));
            edit->setEchoMode(QLineEdit::Password);
            edit->setStyle(new PasswordMaskStyle());   // 掩码字符用 X（设计稿口径）
            edit->setFixedHeight(27);
            edit->setStyleSheet(editStyle);
            // 组合 2814：眼睛按钮嵌在输入框右端（QLineEdit 内嵌 action），不再单独占一格
            QAction *eye = edit->addAction(uiIcon(QStringLiteral("ic_eye_off.png")),
                                           QLineEdit::TrailingPosition);
            eye->setToolTip(QStringLiteral("显示密码"));
            connect(eye, &QAction::triggered, edit, [edit, eye]() {
                const bool shown = (edit->echoMode() == QLineEdit::Normal);
                edit->setEchoMode(shown ? QLineEdit::Password : QLineEdit::Normal);
                eye->setIcon(uiIcon(shown ? QStringLiteral("ic_eye_off.png")
                                          : QStringLiteral("ic_eye_on.png")));
                eye->setToolTip(shown ? QStringLiteral("显示密码")
                                      : QStringLiteral("隐藏密码"));
            });
            h->addWidget(edit);
            tint(cell, editBg);
            m_table->setCellWidget(row, 2, cell);
            m_editPwd = edit;
        } else {
            // 设计稿：密码列只显示掩码文本，不带「眼睛」图标
            auto *cell = new QWidget(m_table);
            auto *h = new QHBoxLayout(cell);
            h->setContentsMargins(6, 0, 4, 0);
            auto *label = new QLabel(QStringLiteral("XXXXXXXXXXXXXXXX"), cell);
            label->setStyleSheet(viewStyle);
            h->addWidget(label, 1);
            if (checkedRow)
                tint(cell, editBg);
            m_table->setCellWidget(row, 2, cell);
        }

        // ---- 3 权限 ----
        if (editing) {
            auto *cell = new QWidget(m_table);
            auto *h = new QHBoxLayout(cell);
            h->setContentsMargins(11, 4, 10, 4);
            auto *combo = new LightCombo(cell);
            combo->setObjectName(QStringLiteral("userRoleCombo"));
            for (UserRole role : {UserRole::All, UserRole::Engineer, UserRole::Operator}) {
                combo->addItem(userRoleTitle(role));
                combo->setItemData(combo->count() - 1, userRoleDescription(role),
                                   Qt::ToolTipRole);
            }
            combo->setCurrentText(userRoleTitle(u.role));
            combo->setToolTip(userRoleDescription(u.role));
            combo->setFixedSize(208, 27);
            combo->setStyleSheet(QStringLiteral(
                "QComboBox{background:#FFFFFF;border:1px solid #BFBFBF;border-radius:2px;"
                "color:#666666;padding:0 22px 0 9px;font-size:12px;}"
                "QComboBox::drop-down{width:0;border:none;}"
                "QComboBox::down-arrow{image:none;width:0;height:0;}"));
            h->addWidget(combo);
            h->addStretch();
            tint(cell, editBg);
            m_table->setCellWidget(row, 3, cell);
            m_editRole = combo;
        } else {
            auto *item = new QTableWidgetItem(userRoleTitle(u.role));
            item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            item->setToolTip(userRoleDescription(u.role));
            if (checkedRow)
                item->setBackground(editBg);
            m_table->setItem(row, 3, item);
        }

        // ---- 4 操作 ----
        auto *opCell = new QWidget(m_table);
        auto *oh = new QHBoxLayout(opCell);
        oh->setContentsMargins(7, 0, 7, 0);
        oh->setSpacing(7);
        oh->setAlignment(Qt::AlignCenter);
        if (editing) {
            auto *save = new QPushButton(QStringLiteral("保存"), opCell);
            auto *cancel = new QPushButton(QStringLiteral("取消"), opCell);
            save->setObjectName(QStringLiteral("userSaveBtn"));
            cancel->setObjectName(QStringLiteral("userCancelBtn"));
            save->setCursor(Qt::PointingHandCursor);
            cancel->setCursor(Qt::PointingHandCursor);
            save->setFixedSize(40, 22);
            cancel->setFixedSize(40, 22);
            // 组合 2814：行内保存/取消同一套灰底按钮，灰色文字
            const QString rowBtnStyle = QStringLiteral(
                "QPushButton{background:#D6D5D4;color:#666666;border:1px solid #B8B6B6;"
                "border-radius:2px;font-size:12px;padding:0;}"
                "QPushButton:hover{background:#C9C8C7;}");
            save->setStyleSheet(rowBtnStyle);
            cancel->setStyleSheet(rowBtnStyle);
            connect(save, &QPushButton::clicked, this, &UserConfigDialog::commitEdit);
            connect(cancel, &QPushButton::clicked, this, &UserConfigDialog::cancelEdit);
            oh->addWidget(save);
            oh->addWidget(cancel);
            tint(opCell, editBg);
        } else {
            auto makeOp = [opCell](ToolIcon icon, const QString &tip) {
                auto *btn = new QToolButton(opCell);
                // 设计稿：操作列为深灰细线图标（铅笔 / 垃圾桶）
                btn->setIcon(makeToolIcon(icon, 14, QColor("#6A6A6A")));
                btn->setIconSize(QSize(14, 14));
                btn->setFixedSize(24, 24);
                btn->setAutoRaise(true);
                btn->setCursor(Qt::PointingHandCursor);
                btn->setToolTip(tip);
                return btn;
            };
            auto *editBtn = makeOp(ToolIcon::Edit, QStringLiteral("编辑"));
            auto *delBtn = makeOp(ToolIcon::Trash, QStringLiteral("删除"));
            editBtn->setEnabled(canManage);
            delBtn->setEnabled(canManage);
            const QString name = u.name;
            connect(editBtn, &QToolButton::clicked, this,
                    [this, name]() { beginEdit(name); });
            connect(delBtn, &QToolButton::clicked, this,
                    [this, name]() { removeUsers({name}); });
            oh->addWidget(editBtn);
            oh->addWidget(delBtn);
        }
        m_table->setCellWidget(row, 4, opCell);
    }

    // 勾选态决定工具栏【删除】是否可用（未勾选时置灰）
    if (m_delBtn)
        m_delBtn->setEnabled(!m_checked.isEmpty() && canManage);

    updateHeader();
}

void UserConfigDialog::tintRow(int row, bool on)
{
    if (!m_table || row < 0 || row >= m_table->rowCount())
        return;
    const QColor bg = on ? QColor(QStringLiteral("#FFF1E6")) : QColor(Qt::white);
    for (int c = 0; c < m_table->columnCount(); ++c) {
        if (QWidget *w = m_table->cellWidget(row, c))
            w->setStyleSheet(QStringLiteral("background-color:%1;").arg(bg.name()));
        if (QTableWidgetItem *it = m_table->item(row, c))
            it->setBackground(bg);
    }
}

void UserConfigDialog::beginEdit(const QString &name)
{
    if (!UserStore::instance().canManageUsers()) {
        showHint(QStringLiteral("当前权限无法编辑用户"));
        return;
    }
    if (!m_editing.isEmpty() && m_editing != name)
        showHint(QStringLiteral("已放弃上一行的未保存修改"));
    else
        showHint(QString());
    m_editing = name;
    rebuild();
}

void UserConfigDialog::commitEdit()
{
    if (m_editing.isEmpty() || !m_editName || !m_editPwd || !m_editRole)
        return;

    UserAccount u;
    u.name = m_editName->text().trimmed();
    u.password = m_editPwd->text();
    u.role = userRoleFromKey(m_editRole->currentText());

    QString err;
    if (!UserStore::instance().updateUser(m_editing, u, &err)) {
        showHint(err);
        return;
    }

    m_checked.remove(m_editing);
    if (m_editing != u.name)
        m_checked.remove(u.name);
    m_editing.clear();
    showHint(QString());
    rebuild();
}

void UserConfigDialog::cancelEdit()
{
    m_editing.clear();
    showHint(QString());
    rebuild();
}

void UserConfigDialog::addUser()
{
    if (!UserStore::instance().canManageUsers()) {
        showHint(QStringLiteral("当前权限无法添加用户"));
        return;
    }

    AddUserDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QString err;
    const UserAccount u = dialog.account();
    if (!UserStore::instance().addUser(u, &err)) {
        showHint(err);
        return;
    }
    m_editing.clear();
    showHint(QString());
    rebuild();
}

void UserConfigDialog::removeUsers(const QStringList &names)
{
    if (!UserStore::instance().canManageUsers()) {
        showHint(QStringLiteral("当前权限无法删除用户"));
        return;
    }

    if (names.isEmpty())
        return;

    // 设计稿：删除前弹出二次确认弹窗
    const QString tip = names.size() == 1
        ? QStringLiteral("确定删除用户「%1」吗？删除后该账号无法登录，此操作不可恢复。")
              .arg(names.first())
        : QStringLiteral("确定删除选中的 %1 个用户吗？删除后这些账号无法登录，此操作不可恢复。")
              .arg(names.size());
    if (!ConfirmDialog::ask(this, QStringLiteral("删除确认"), tip, QStringLiteral("删除")))
        return;

    QString firstError;
    for (const QString &name : names) {
        QString err;
        if (!UserStore::instance().removeUser(name, &err)) {
            if (firstError.isEmpty())
                firstError = err;
            continue;
        }
        m_checked.remove(name);
        if (m_editing == name)
            m_editing.clear();
    }

    if (!firstError.isEmpty())
        showHint(firstError);
    else
        showHint(QString());
    rebuild();
}

// ---------------------------------------------------------------- about

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("关于"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(320, 300);
    setStyleSheet(theme::light());

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    v->addWidget(new DialogTitleBar(this,QStringLiteral("关于")));

    auto *body = new QWidget(this);
    body->setObjectName("dlgBody");
    body->setStyleSheet(QStringLiteral("QWidget#dlgBody{background:#FFFFFF;}"));
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(24, 22, 24, 14);
    bv->setSpacing(8);

    auto *logo = new QLabel(body);
    logo->setPixmap(makeLogoTile(64));
    logo->setAlignment(Qt::AlignCenter);

    auto *title = new QLabel(QStringLiteral("光伏组件外观检测系统"), body);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QStringLiteral("color:#222222; font-size:13px; font-weight:600;"));

    auto *version = new QLabel(QStringLiteral("版本信息 V1.0.0 (build 20250115)"), body);
    version->setAlignment(Qt::AlignCenter);
    version->setStyleSheet(QStringLiteral("color:#666666; font-size:11px;"));

    auto *copyright = new QLabel(
        QStringLiteral("Copyright © 2022-2026 杭州海康机器人股份有限公司版权所有"), body);
    copyright->setAlignment(Qt::AlignCenter);
    copyright->setStyleSheet(QStringLiteral("color:#9A9A9A; font-size:9px;"));
    copyright->setWordWrap(true);

    bv->addWidget(logo, 0, Qt::AlignHCenter);
    bv->addWidget(title);
    bv->addWidget(version);
    bv->addStretch();
    bv->addWidget(copyright);

    v->addWidget(body, 1);
}

// ---------------------------------------------------------------- image preview

ImagePreviewDialog::ImagePreviewDialog(LocalImageBrowser *browser, QWidget *parent)
    : QDialog(parent), m_browser(browser)
{
    setObjectName("darkDialog");
    setModal(true);
    setupFramelessDialog(this);
    setStyleSheet(theme::dark());
    setFixedSize(920, 620);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // 顶部条：文件名 + 序号 + 关闭
    auto *bar = new QWidget(this);
    bar->setObjectName("previewBar");
    bar->setFixedHeight(36);
    auto *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(14, 0, 6, 0);
    bh->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("图像查看"), bar);
    title->setObjectName("previewTitle");
    m_caption = new QLabel(bar);
    m_caption->setObjectName("previewCaption");

    auto *close = new QToolButton(bar);
    close->setCursor(Qt::PointingHandCursor);
    close->setAutoRaise(true);
    close->setFixedSize(26, 26);
    close->setIcon(makeToolIcon(ToolIcon::Close, 14, QColor("#D5D5D5")));
    close->setIconSize(QSize(14, 14));
    connect(close, &QToolButton::clicked, this, &QDialog::reject);

    bh->addWidget(title);
    bh->addWidget(m_caption);
    bh->addStretch();
    bh->addWidget(close);
    v->addWidget(bar);
    installWindowDrag(bar, this);

    // 图像区 + 左右翻页
    auto *stage = new QWidget(this);
    stage->setObjectName("previewStage");
    auto *sh = new QHBoxLayout(stage);
    sh->setContentsMargins(10, 10, 10, 12);
    sh->setSpacing(10);

    m_prev = new QToolButton(stage);
    m_prev->setCursor(Qt::PointingHandCursor);
    m_prev->setAutoRaise(true);
    m_prev->setFixedSize(34, 60);
    m_prev->setText(QStringLiteral("‹"));
    m_prev->setToolTip(QStringLiteral("上一张（←）"));

    m_image = new QLabel(stage);
    m_image->setObjectName("previewImage");
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

    m_next = new QToolButton(stage);
    m_next->setCursor(Qt::PointingHandCursor);
    m_next->setAutoRaise(true);
    m_next->setFixedSize(34, 60);
    m_next->setText(QStringLiteral("›"));
    m_next->setToolTip(QStringLiteral("下一张（→）"));

    sh->addWidget(m_prev);
    sh->addWidget(m_image, 1);
    sh->addWidget(m_next);
    v->addWidget(stage, 1);

    connect(m_prev, &QToolButton::clicked, this, [this]() {
        if (m_browser) { m_browser->goPrev(); refresh(); }
    });
    connect(m_next, &QToolButton::clicked, this, [this]() {
        if (m_browser) { m_browser->goNext(); refresh(); }
    });

    refresh();
}

void ImagePreviewDialog::refresh()
{
    if (!m_browser)
        return;

    const QPixmap pm = m_browser->currentPixmap();
    if (!pm.isNull()) {
        const QSize target = m_image->size().isEmpty() ? QSize(820, 540) : m_image->size();
        m_image->setPixmap(pm.scaled(target * 0.98, Qt::KeepAspectRatio,
                                     Qt::SmoothTransformation));
        m_image->setText(QString());
    } else {
        m_image->setPixmap(QPixmap());
        m_image->setText(QStringLiteral("无可显示的图像"));
    }

    const QString path = m_browser->currentPath();
    m_caption->setText(QStringLiteral("第 %1 / %2 张 · %3")
                           .arg(m_browser->currentIndex() + 1)
                           .arg(m_browser->count())
                           .arg(path.isEmpty() ? QStringLiteral("-")
                                               : QFileInfo(path).fileName()));

    m_prev->setEnabled(m_browser->currentIndex() > 0);
    m_next->setEnabled(m_browser->currentIndex() < m_browser->count() - 1);
}

void ImagePreviewDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // 布局尺寸就绪后再按实际可视区缩放一次
    refresh();
}

void ImagePreviewDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Left) {
        if (m_browser) { m_browser->goPrev(); refresh(); }
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Right) {
        if (m_browser) { m_browser->goNext(); refresh(); }
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}


ProductionDialog::ProductionDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName("lightDialog");
    setWindowTitle(QStringLiteral("生产走势"));
    setModal(true);
    setupFramelessDialog(this);
    setFixedSize(860, 580);
    setStyleSheet(theme::light());

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    v->addWidget(new DialogTitleBar(this, QStringLiteral("生产走势")));

    auto *body = new QWidget(this);
    body->setObjectName("dlgBody");
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(18, 14, 18, 12);
    bv->setSpacing(10);

    // 标题行：曲线名 + 统计摘要 + 刷新
    auto *head = new QWidget(body);
    auto *hh = new QHBoxLayout(head);
    hh->setContentsMargins(0, 0, 0, 0);
    hh->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("生产走势曲线"), head);
    title->setStyleSheet(QStringLiteral("color:#222222; font-size:13px; font-weight:600;"));
    auto *summary = new QLabel(head);
    summary->setObjectName(QStringLiteral("formHint"));
    auto *refresh = new QPushButton(QStringLiteral("刷新"), head);
    refresh->setFixedSize(64, 26);
    refresh->setCursor(Qt::PointingHandCursor);
    refresh->setToolTip(QStringLiteral("重新读取历史记录并重算走势"));

    hh->addWidget(title);
    hh->addWidget(summary, 1);
    hh->addWidget(refresh);
    bv->addWidget(head);

    auto *chart = new ProductionChart(body);
    bv->addWidget(chart, 1);

    auto *foot = new QLabel(
        QStringLiteral("按小时汇总最近 24 小时的检测记录（每格 = 该小时完成的检测次数 / 良率，无数据的空时段自动裁掉）；"
                       "数据来源 res/history/history.json；「异物」仅检测，不进入缺陷类型统计。"),
        body);
    foot->setObjectName(QStringLiteral("formHint"));
    foot->setWordWrap(true);
    bv->addWidget(foot);

    // 真实数据：从 HistoryStore 取最近 24 小时记录，按小时分桶
    auto rebuild = [chart, summary]() {
        const QDateTime now = QDateTime::currentDateTime();
        QDateTime hourStart = now;
        hourStart.setTime(QTime(now.time().hour(), 0, 0));

        // 先按「当前小时往前 24 格」统计，再把两端没有数据的空小时裁掉：
        // 演示/短时段生产时数据只落在最后 1~2 格，24 格全画会变成一条贴底直线。
        const int kMaxBuckets = 24;   // 最多看近 24 小时
        const int kMinBuckets = 6;    // 至少保留 6 格，曲线才有形状
        const QDateTime start = hourStart.addSecs(-(kMaxBuckets - 1) * 3600);

        QVector<int> out(kMaxBuckets, 0);
        QVector<int> ok(kMaxBuckets, 0);
        int total = 0;
        int okTotal = 0;
        double msSum = 0.0;
        int firstIdx = kMaxBuckets;   // 最早有数据的小时
        int lastIdx = -1;             // 最晚有数据的小时

        for (const HistoryRecord &r : HistoryStore::instance().records()) {
            if (!r.time.isValid() || r.time < start)
                continue;
            const int idx = static_cast<int>(start.secsTo(r.time) / 3600);
            if (idx < 0 || idx >= kMaxBuckets)
                continue;
            ++out[idx];
            if (r.verdict == QStringLiteral("OK"))
                ++ok[idx];
            ++total;
            if (r.verdict == QStringLiteral("OK"))
                ++okTotal;
            msSum += r.elapsedMs;
            firstIdx = qMin(firstIdx, idx);
            lastIdx = qMax(lastIdx, idx);
        }

        const double yieldRate = total > 0 ? 100.0 * okTotal / total : 0.0;
        const double avgMs = total > 0 ? msSum / total : 0.0;

        if (total == 0) {
            chart->clearSamples();
            summary->setText(QStringLiteral("近 24 小时：暂无检测记录"));
            return;
        }

        // 末格对齐最后一个有数据的小时，左侧不足 6 格时向前补
        int to = lastIdx;
        int from = qMax(0, qMin(firstIdx, to - (kMinBuckets - 1)));
        // 数据落在窗口最早那一格时前面补不出来，就往后补，保证至少 6 格（避免 1 点画线）
        if (to - from < kMinBuckets - 1)
            to = qMin(kMaxBuckets - 1, from + kMinBuckets - 1);

        QVector<ProductionChart::Sample> samples;
        samples.reserve(to - from + 1);
        for (int i = from; i <= to; ++i) {
            ProductionChart::Sample s;
            s.label = start.addSecs(qint64(i) * 3600).toString(QStringLiteral("HH:00"));
            s.output = out.at(i);
            s.yield = out.at(i) > 0 ? 100.0 * ok.at(i) / out.at(i) : 0.0;
            samples.append(s);
        }
        chart->setSamples(samples);

        summary->setText(QStringLiteral("近 24 小时：检测 %1 片 · OK %2 · NG %3 · 良率 %4% · 平均耗时 %5 ms")
                             .arg(total)
                             .arg(okTotal)
                             .arg(total - okTotal)
                             .arg(QString::number(yieldRate, 'f', 1))
                             .arg(QString::number(avgMs, 'f', 0)));
    };

    connect(refresh, &QPushButton::clicked, this, [rebuild]() {
        HistoryStore::instance().reload();
        rebuild();
    });

    rebuild();
    v->addWidget(body, 1);
}

// ------------------------------------------------------- 拼接大图查看器

PicturePreviewDialog::PicturePreviewDialog(const QString &caption, const QImage &image,
                                           QWidget *parent)
    : QDialog(parent), m_image(image)
{
    setObjectName("darkDialog");
    setModal(true);
    setupFramelessDialog(this);
    setStyleSheet(theme::dark());
    resize(1100, 720);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto *bar = new QWidget(this);
    bar->setObjectName("previewBar");
    bar->setFixedHeight(36);
    auto *bh = new QHBoxLayout(bar);
    bh->setContentsMargins(14, 0, 6, 0);
    bh->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("拼接大图预览"), bar);
    title->setObjectName("previewTitle");
    auto *cap = new QLabel(caption, bar);
    cap->setObjectName("previewCaption");

    auto *close = new QToolButton(bar);
    close->setCursor(Qt::PointingHandCursor);
    close->setAutoRaise(true);
    close->setFixedSize(26, 26);
    close->setIcon(makeToolIcon(ToolIcon::Close, 14, QColor("#D5D5D5")));
    close->setIconSize(QSize(14, 14));
    connect(close, &QToolButton::clicked, this, &QDialog::reject);

    bh->addWidget(title);
    bh->addWidget(cap);
    bh->addStretch();
    bh->addWidget(close);
    v->addWidget(bar);
    installWindowDrag(bar, this);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName("previewStage");
    m_scroll->setWidgetResizable(false);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setFrameShape(QFrame::NoFrame);

    m_view = new QLabel;
    m_view->setAlignment(Qt::AlignCenter);
    m_view->setObjectName("previewImage");
    m_view->installEventFilter(this);
    m_scroll->setWidget(m_view);
    v->addWidget(m_scroll, 1);

    m_hint = new QLabel(QStringLiteral("滚轮缩放 · 双击在「适应窗口 / 1:1」之间切换 · Esc 关闭"), this);
    m_hint->setObjectName("previewCaption");
    m_hint->setContentsMargins(14, 4, 14, 8);
    v->addWidget(m_hint);

    if (m_image.isNull()) {
        m_view->setText(QStringLiteral("拼接大图文件不存在"));
    } else {
        m_view->setPixmap(QPixmap::fromImage(m_image));
        m_view->resize(m_image.size());
    }
}

void PicturePreviewDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // 布局还没算出 viewport 尺寸，推迟到事件循环下一拍再适应窗口
    QTimer::singleShot(0, this, [this]() { fitToWindow(); });
}

void PicturePreviewDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    if (m_zoom == 0.0)
        fitToWindow();
}

void PicturePreviewDialog::fitToWindow()
{
    if (m_image.isNull() || !m_view)
        return;
    QSize avail = m_scroll ? m_scroll->viewport()->size() : size();
    if (avail.width() < 80 || avail.height() < 80) {
        // 首次显示时 viewport 还没尺寸，下一拍再试
        QTimer::singleShot(0, this, [this]() { fitToWindow(); });
        return;
    }
    avail -= QSize(20, 20);
    const double factor = qMin(double(avail.width()) / m_image.width(),
                               double(avail.height()) / m_image.height());
    setZoom(qBound(0.005, qMin(1.0, factor), 1.0));
}

void PicturePreviewDialog::setZoom(double factor)
{
    if (m_image.isNull() || !m_view)
        return;
    m_zoom = factor;
    const QSize target(qMax(1, int(m_image.width() * factor)),
                       qMax(1, int(m_image.height() * factor)));
    m_view->setPixmap(QPixmap::fromImage(
        m_image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
    m_view->resize(target);
    if (m_hint)
        m_hint->setText(QStringLiteral("%1 · 缩放 %2% · 滚轮缩放 · 双击在「适应窗口 / 1:1」之间切换 · Esc 关闭")
                            .arg(factor >= 0.999 ? QStringLiteral("1:1")
                                                 : QStringLiteral("适应窗口"))
                            .arg(QString::number(factor * 100.0, 'f', 0)));
}

bool PicturePreviewDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view && !m_image.isNull()) {
        if (event->type() == QEvent::MouseButtonDblClick) {
            if (m_zoom >= 0.999)
                fitToWindow();
            else
                setZoom(1.0);
            return true;
        }
        if (event->type() == QEvent::Wheel) {
            auto *wheel = static_cast<QWheelEvent *>(event);
            const double base = m_zoom > 0.0 ? m_zoom : 1.0;
            const double next = wheel->angleDelta().y() > 0 ? base * 1.25 : base / 1.25;
            setZoom(qBound(0.05, next, 4.0));
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}
