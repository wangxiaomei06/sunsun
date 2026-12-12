#include "historystore.h"
#include "defectnames.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>

namespace {

QJsonObject defectToJson(const HistoryDefect &d)
{
    QJsonObject o;
    o.insert(QStringLiteral("name"), d.name);
    o.insert(QStringLiteral("camera"), d.camera);
    o.insert(QStringLiteral("x"), d.box.x());
    o.insert(QStringLiteral("y"), d.box.y());
    o.insert(QStringLiteral("w"), d.box.width());
    o.insert(QStringLiteral("h"), d.box.height());
    o.insert(QStringLiteral("px"), d.physX);
    o.insert(QStringLiteral("py"), d.physY);
    o.insert(QStringLiteral("pw"), d.physW);
    o.insert(QStringLiteral("ph"), d.physH);
    o.insert(QStringLiteral("score"), d.score);
    return o;
}

HistoryDefect defectFromJson(const QJsonObject &o)
{
    HistoryDefect d;
    d.name = o.value(QStringLiteral("name")).toString();
    d.camera = o.value(QStringLiteral("camera")).toString();
    d.box = QRectF(o.value(QStringLiteral("x")).toDouble(),
                   o.value(QStringLiteral("y")).toDouble(),
                   o.value(QStringLiteral("w")).toDouble(),
                   o.value(QStringLiteral("h")).toDouble());
    d.physX = o.value(QStringLiteral("px")).toDouble();
    d.physY = o.value(QStringLiteral("py")).toDouble();
    d.physW = o.value(QStringLiteral("pw")).toDouble();
    d.physH = o.value(QStringLiteral("ph")).toDouble();
    d.score = o.value(QStringLiteral("score")).toDouble();
    return d;
}

QJsonObject recordToJson(const HistoryRecord &r)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), r.id);
    o.insert(QStringLiteral("seq"), r.seq);
    o.insert(QStringLiteral("time"), r.time.toString(Qt::ISODate));
    o.insert(QStringLiteral("glassId"), r.glassId);
    o.insert(QStringLiteral("verdict"), r.verdict);
    o.insert(QStringLiteral("defectCount"), r.defectCount);
    o.insert(QStringLiteral("stitchedPath"), r.stitchedPath);
    o.insert(QStringLiteral("elapsedMs"), r.elapsedMs);
    o.insert(QStringLiteral("trigger"), r.trigger);
    o.insert(QStringLiteral("unreliable"), r.unreliable);
    o.insert(QStringLiteral("issue"), r.issue);
    QJsonArray arr;
    for (const HistoryDefect &d : r.defects)
        arr.append(defectToJson(d));
    o.insert(QStringLiteral("defects"), arr);
    return o;
}

HistoryRecord recordFromJson(const QJsonObject &o)
{
    HistoryRecord r;
    r.id = o.value(QStringLiteral("id")).toString();
    r.seq = o.value(QStringLiteral("seq")).toInt();
    r.time = QDateTime::fromString(o.value(QStringLiteral("time")).toString(), Qt::ISODate);
    r.glassId = o.value(QStringLiteral("glassId")).toString();
    r.verdict = o.value(QStringLiteral("verdict")).toString();
    r.defectCount = o.value(QStringLiteral("defectCount")).toInt();
    r.stitchedPath = o.value(QStringLiteral("stitchedPath")).toString();
    r.elapsedMs = o.value(QStringLiteral("elapsedMs")).toDouble();
    r.trigger = o.value(QStringLiteral("trigger")).toString();
    r.unreliable = o.value(QStringLiteral("unreliable")).toBool();
    r.issue = o.value(QStringLiteral("issue")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("defects")).toArray())
        r.defects.append(defectFromJson(v.toObject()));
    return r;
}

} // namespace

HistoryStore &HistoryStore::instance()
{
    static HistoryStore store;
    return store;
}

void HistoryStore::setRoot(const QString &resRoot)
{
    const QString root = resRoot.isEmpty()
        ? QCoreApplication::applicationDirPath() + QStringLiteral("/res")
        : resRoot;
    if (root == m_root && !m_records.isEmpty())
        return;
    m_root = root;
    reload();
}

QString HistoryStore::filePath() const
{
    return m_root + QStringLiteral("/history/history.json");
}

QStringList HistoryStore::defectNames()
{
    return countedDefectNames();
}

QString HistoryStore::toStorablePath(const QString &absPath) const
{
    if (absPath.isEmpty() || m_root.isEmpty())
        return absPath;
    const QString root = QDir::cleanPath(m_root);
    const QString path = QDir::cleanPath(absPath);
    if (path.startsWith(root + QLatin1Char('/'), Qt::CaseInsensitive))
        return path.mid(root.size() + 1);   // 存相对路径
    return path;
}

QString HistoryStore::resolvePath(const QString &storedPath) const
{
    if (storedPath.isEmpty())
        return QString();
    if (QFileInfo(storedPath).isAbsolute())
        return storedPath;
    return QDir::cleanPath(m_root + QLatin1Char('/') + storedPath);
}

int HistoryStore::indexOf(const QString &id) const
{
    for (int i = 0; i < m_records.size(); ++i) {
        if (m_records.at(i).id == id)
            return i;
    }
    return -1;
}

void HistoryStore::append(const HistoryRecord &record)
{
    HistoryRecord r = record;
    if (r.id.isEmpty()) {
        // 序列号：以入库时间为序，保证唯一且可读
        r.id = QStringLiteral("%1-%2").arg(r.time.toString(QStringLiteral("yyMMddHHmmss")))
                   .arg(m_records.size() + 1, 3, 10, QLatin1Char('0'));
    }
    const int existing = indexOf(r.id);
    if (existing >= 0)
        m_records[existing] = r;
    else
        m_records.prepend(r);

    // 时间倒序
    std::sort(m_records.begin(), m_records.end(),
              [](const HistoryRecord &a, const HistoryRecord &b) {
                  return a.time > b.time;
              });

    save();
    emit changed();
}

int HistoryStore::pruneOlderThan(const QDateTime &cutoff, bool deleteImages)
{
    if (!cutoff.isValid())
        return 0;
    int removed = 0;
    for (int i = m_records.size() - 1; i >= 0; --i) {
        const HistoryRecord &r = m_records.at(i);
        if (r.time.isValid() && r.time < cutoff) {
            if (deleteImages && !r.stitchedPath.isEmpty()) {
                const QString path = resolvePath(r.stitchedPath);
                if (QFileInfo::exists(path))
                    QFile::remove(path);
            }
            m_records.removeAt(i);
            ++removed;
        }
    }
    if (removed > 0) {
        save();
        emit changed();
    }
    return removed;
}

void HistoryStore::reload()
{
    m_records.clear();
    QFile f(filePath());
    if (!f.exists()) {
        emit changed();
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        emit changed();
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    for (const QJsonValue &v : doc.array())
        m_records.append(recordFromJson(v.toObject()));

    std::sort(m_records.begin(), m_records.end(),
              [](const HistoryRecord &a, const HistoryRecord &b) {
                  return a.time > b.time;
              });
    emit changed();
}

void HistoryStore::save() const
{
    QDir().mkpath(m_root + QStringLiteral("/history"));

    QJsonArray arr;
    for (const HistoryRecord &r : m_records)
        arr.append(recordToJson(r));

    QSaveFile f(filePath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    f.commit();
}

void HistoryStore::clearAll()
{
    m_records.clear();
    save();
    emit changed();
}

bool HistoryStore::exportCsv(const QVector<HistoryRecord> &rows, const QString &file,
                             QString *error)
{
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }

    // UTF-8 BOM：Excel 直接双击不乱码
    f.write("\xEF\xBB\xBF");
    f.write("序列,检测时间,Glass ID,结果,缺陷总数,耗时(ms),触发源,拼接大图,缺陷明细\n");

    auto esc = [](QString v) {
        v.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        if (v.contains(QLatin1Char(',')) || v.contains(QLatin1Char('"')))
            v = QLatin1Char('"') + v + QLatin1Char('"');
        return v;
    };

    for (int i = 0; i < rows.size(); ++i) {
        const HistoryRecord &r = rows.at(i);
        QStringList names;
        for (const HistoryDefect &d : r.defects) {
            names << QStringLiteral("%1(%2)").arg(canonicalDefectName(d.name), d.camera);
        }
        const QString line = QStringList{
            QStringLiteral("%1").arg(r.seq > 0 ? r.seq : i + 1, 2, 10, QLatin1Char('0')),
            r.time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
            esc(r.glassId),
            r.verdict,
            QString::number(r.defectCount),
            QString::number(r.elapsedMs, 'f', 1),
            esc(r.trigger),
            esc(r.stitchedPath),
            esc(names.join(QStringLiteral(" / ")))
        }.join(QLatin1Char(','));
        f.write(line.toUtf8());
        f.write("\n");
    }
    f.close();
    return true;
}

bool HistoryStore::exportDefectsCsv(const QVector<HistoryRecord> &rows, const QString &file,
                                   QString *error)
{
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }

    f.write("\xEF\xBB\xBF");
    f.write("序列,检测时间,Glass ID,结果,缺陷名,相机,像素X,像素Y,像素宽,像素高,"
            "物理X(mm),物理Y(mm),物理宽(mm),物理高(mm),置信度\n");

    auto esc = [](QString v) {
        v.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        if (v.contains(QLatin1Char(',')) || v.contains(QLatin1Char('"')))
            v = QLatin1Char('"') + v + QLatin1Char('"');
        return v;
    };

    for (int i = 0; i < rows.size(); ++i) {
        const HistoryRecord &r = rows.at(i);
        for (const HistoryDefect &d : r.defects) {
            const QString line = QStringList{
                QStringLiteral("%1").arg(r.seq > 0 ? r.seq : i + 1, 2, 10, QLatin1Char('0')),
                r.time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                esc(r.glassId),
                r.verdict,
                esc(canonicalDefectName(d.name)),
                esc(d.camera),
                QString::number(d.box.x(), 'f', 0),
                QString::number(d.box.y(), 'f', 0),
                QString::number(d.box.width(), 'f', 0),
                QString::number(d.box.height(), 'f', 0),
                QString::number(d.physX, 'f', 2),
                QString::number(d.physY, 'f', 2),
                QString::number(d.physW, 'f', 2),
                QString::number(d.physH, 'f', 2),
                QString::number(d.score * 100.0, 'f', 1)
            }.join(QLatin1Char(','));
            f.write(line.toUtf8());
            f.write("\n");
        }
    }
    f.close();
    return true;
}
