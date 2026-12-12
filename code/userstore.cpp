#include "userstore.h"
#include "appconfig.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

const char *kAccountsKey = "users/accounts";
const char *kCurrentKey = "users/current";

} // namespace

QString userRoleKey(UserRole role)
{
    switch (role) {
    case UserRole::All:
        return QStringLiteral("ALL");
    case UserRole::Engineer:
        return QStringLiteral("Engineer");
    case UserRole::Operator:
        break;
    }
    return QStringLiteral("Operator");
}

UserRole userRoleFromKey(const QString &key)
{
    const QString k = key.trimmed();
    if (k.compare(QStringLiteral("ALL"), Qt::CaseInsensitive) == 0)
        return UserRole::All;
    if (k.compare(QStringLiteral("Engineer"), Qt::CaseInsensitive) == 0)
        return UserRole::Engineer;
    return UserRole::Operator;
}

QString userRoleTitle(UserRole role)
{
    return userRoleKey(role);
}

QString userRoleDescription(UserRole role)
{
    switch (role) {
    case UserRole::All:
        return QStringLiteral("拥有软件的全部编辑权限");
    case UserRole::Engineer:
        return QStringLiteral("除修改系统配置参数外，拥有其他所有权限");
    case UserRole::Operator:
        break;
    }
    return QStringLiteral("仅可查看界面参数，无法修改任何界面参数");
}

UserStore &UserStore::instance()
{
    static UserStore store;
    return store;
}

UserStore::UserStore()
    : QObject(nullptr)
{
    load();
}

void UserStore::seedDefaults()
{
    m_users.clear();
    m_users.append({QStringLiteral("SuperAdmin"), QStringLiteral("admin123"), UserRole::All});
    m_users.append({QStringLiteral("Engineer01"), QStringLiteral("engineer123"),
                    UserRole::Engineer});
    m_users.append({QStringLiteral("Operator01"), QStringLiteral("operator123"),
                    UserRole::Operator});
    if (m_current.isEmpty() || !contains(m_current))
        m_current = QStringLiteral("SuperAdmin");
}

void UserStore::load()
{
    QSettings *settings = appSettings();
    const QString raw = settings->value(QString::fromLatin1(kAccountsKey)).toString();

    m_users.clear();
    if (!raw.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8());
        for (const QJsonValue &v : doc.array()) {
            const QJsonObject o = v.toObject();
            UserAccount u;
            u.name = o.value(QStringLiteral("name")).toString();
            u.password = o.value(QStringLiteral("password")).toString();
            u.role = userRoleFromKey(o.value(QStringLiteral("role")).toString());
            if (!u.name.isEmpty())
                m_users.append(u);
        }
    }

    m_current = settings->value(QString::fromLatin1(kCurrentKey)).toString();

    if (m_users.isEmpty()) {
        seedDefaults();
        save();
        return;
    }
    if (m_current.isEmpty() || !contains(m_current))
        m_current = m_users.first().name;
}

void UserStore::save() const
{
    QJsonArray arr;
    for (const UserAccount &u : m_users) {
        QJsonObject o;
        o.insert(QStringLiteral("name"), u.name);
        o.insert(QStringLiteral("password"), u.password);
        o.insert(QStringLiteral("role"), userRoleKey(u.role));
        arr.append(o);
    }

    QSettings *settings = appSettings();
    settings->setValue(QString::fromLatin1(kAccountsKey),
                       QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    settings->setValue(QString::fromLatin1(kCurrentKey), m_current);
    settings->sync();
}

const UserAccount *UserStore::find(const QString &name) const
{
    for (const UserAccount &u : m_users) {
        if (u.name == name)
            return &u;
    }
    return nullptr;
}

bool UserStore::contains(const QString &name) const
{
    return find(name) != nullptr;
}

int UserStore::countByRole(UserRole role) const
{
    int n = 0;
    for (const UserAccount &u : m_users) {
        if (u.role == role)
            ++n;
    }
    return n;
}

bool UserStore::addUser(const UserAccount &user, QString *error)
{
    const QString name = user.name.trimmed();
    if (name.isEmpty()) {
        if (error)
            *error = QStringLiteral("用户名称不能为空");
        return false;
    }
    if (contains(name)) {
        if (error)
            *error = QStringLiteral("用户「%1」已存在").arg(name);
        return false;
    }
    if (user.password.isEmpty()) {
        if (error)
            *error = QStringLiteral("密码不能为空");
        return false;
    }

    UserAccount u = user;
    u.name = name;
    m_users.append(u);
    save();
    emit usersChanged();
    return true;
}

bool UserStore::updateUser(const QString &oldName, const UserAccount &user, QString *error)
{
    const QString name = user.name.trimmed();
    if (name.isEmpty()) {
        if (error)
            *error = QStringLiteral("用户名称不能为空");
        return false;
    }
    if (name != oldName && contains(name)) {
        if (error)
            *error = QStringLiteral("用户「%1」已存在").arg(name);
        return false;
    }
    if (user.password.isEmpty()) {
        if (error)
            *error = QStringLiteral("密码不能为空");
        return false;
    }

    for (int i = 0; i < m_users.size(); ++i) {
        if (m_users.at(i).name != oldName)
            continue;

        // 不允许把最后一个 ALL 用户降级，否则将无人可管理用户与系统配置
        if (m_users.at(i).role == UserRole::All && user.role != UserRole::All
            && countByRole(UserRole::All) <= 1) {
            if (error)
                *error = QStringLiteral("至少需要保留一个 ALL 权限用户");
            return false;
        }

        UserAccount u = user;
        u.name = name;
        m_users[i] = u;
        if (m_current == oldName)
            m_current = name;
        save();
        emit usersChanged();
        if (m_current == name)
            emit currentUserChanged();
        return true;
    }

    if (error)
        *error = QStringLiteral("用户「%1」不存在").arg(oldName);
    return false;
}

bool UserStore::removeUser(const QString &name, QString *error)
{
    if (name == m_current) {
        if (error)
            *error = QStringLiteral("不能删除当前登录用户");
        return false;
    }
    for (int i = 0; i < m_users.size(); ++i) {
        if (m_users.at(i).name != name)
            continue;
        if (m_users.at(i).role == UserRole::All && countByRole(UserRole::All) <= 1) {
            if (error)
                *error = QStringLiteral("至少需要保留一个 ALL 权限用户");
            return false;
        }
        m_users.removeAt(i);
        save();
        emit usersChanged();
        return true;
    }
    if (error)
        *error = QStringLiteral("用户「%1」不存在").arg(name);
    return false;
}

bool UserStore::authenticate(const QString &name, const QString &password) const
{
    const UserAccount *u = find(name.trimmed());
    return u && u->password == password;
}

bool UserStore::changePassword(const QString &name, const QString &oldPwd,
                               const QString &newPwd, QString *error)
{
    for (int i = 0; i < m_users.size(); ++i) {
        if (m_users.at(i).name != name)
            continue;
        if (m_users.at(i).password != oldPwd) {
            if (error)
                *error = QStringLiteral("旧密码不正确");
            return false;
        }
        if (newPwd.isEmpty()) {
            if (error)
                *error = QStringLiteral("新密码不能为空");
            return false;
        }
        m_users[i].password = newPwd;
        save();
        emit usersChanged();
        return true;
    }
    if (error)
        *error = QStringLiteral("用户不存在");
    return false;
}

UserRole UserStore::currentRole() const
{
    const UserAccount *u = find(m_current);
    return u ? u->role : UserRole::Operator;
}

void UserStore::setCurrentUser(const QString &name)
{
    if (!contains(name) || name == m_current)
        return;
    m_current = name;
    save();
    emit currentUserChanged();
}

bool UserStore::canManageUsers() const
{
    return currentRole() == UserRole::All;
}

bool UserStore::canEditSystemConfig() const
{
    return currentRole() == UserRole::All;
}

bool UserStore::canOperate() const
{
    return currentRole() != UserRole::Operator;
}

bool UserStore::isReadOnly() const
{
    return currentRole() == UserRole::Operator;
}
