#ifndef USERSTORE_H
#define USERSTORE_H

#include <QList>
#include <QObject>
#include <QString>

// 用户权限等级（对应交互说明「一、用户权限」）
//   ALL      拥有软件的全部编辑权限
//   Engineer 除修改系统配置参数外，拥有其他所有权限
//   Operator 仅可查看界面参数，无法修改任何界面参数
enum class UserRole {
    All = 0,
    Engineer = 1,
    Operator = 2
};

QString userRoleKey(UserRole role);              // 持久化键：ALL / Engineer / Operator
UserRole userRoleFromKey(const QString &key);    // 未知值按最小权限处理
QString userRoleTitle(UserRole role);            // 界面显示文本
QString userRoleDescription(UserRole role);      // 权限说明（下拉提示/提示条）

struct UserAccount
{
    QString name;
    QString password;
    UserRole role = UserRole::Operator;
};

// 用户与权限中心：账户持久化到 SunSun.ini（绿色部署），并提供运行时权限判定。
// 注意：密码按演示软件要求随账户存放在配置文件中，不做强度/加密处理。
class UserStore : public QObject
{
    Q_OBJECT

public:
    static UserStore &instance();

    void load();
    void save() const;

    const QList<UserAccount> &users() const { return m_users; }
    const UserAccount *find(const QString &name) const;
    bool contains(const QString &name) const;
    int countByRole(UserRole role) const;

    // 账户增删改：失败时写 error 并返回 false
    bool addUser(const UserAccount &user, QString *error);
    bool updateUser(const QString &oldName, const UserAccount &user, QString *error);
    bool removeUser(const QString &name, QString *error);

    bool authenticate(const QString &name, const QString &password) const;
    bool changePassword(const QString &name, const QString &oldPwd,
                        const QString &newPwd, QString *error);

    QString currentUserName() const { return m_current; }
    UserRole currentRole() const;
    void setCurrentUser(const QString &name);

    // ---- 权限判定 ----
    bool canManageUsers() const;       // 用户配置（增删改）：仅 ALL
    bool canEditSystemConfig() const;  // 修改系统配置参数：仅 ALL
    bool canOperate() const;           // 检测/导入图像等业务操作：ALL、Engineer
    bool isReadOnly() const;           // 仅查看：Operator

signals:
    void currentUserChanged();
    void usersChanged();

private:
    UserStore();
    void seedDefaults();

    QList<UserAccount> m_users;
    QString m_current;
};

#endif // USERSTORE_H
