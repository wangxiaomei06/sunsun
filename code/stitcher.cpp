#include "stitcher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QByteArray>
#include <QStringList>

#include <cstring>
#include <climits>

static QImage toGray8(const QImage &src)
{
    if (src.isNull())
        return QImage();
    if (src.format() == QImage::Format_Grayscale8)
        return src.copy();
    return src.convertToFormat(QImage::Format_Grayscale8);
}

// Remove the longest run of near-white rows (a blank frame border), if > 200 rows.
static QImage dropWhiteBand(const QImage &src)
{
    const int w = src.width(), h = src.height();
    if (w <= 0 || h <= 0)
        return src;

    QByteArray mean(h, 0);
    for (int y = 0; y < h; ++y) {
        const uchar *p = src.constScanLine(y);
        double sum = 0;
        for (int x = 0; x < w; ++x)
            sum += p[x];
        mean[y] = static_cast<char>(sum / w);
    }

    int bestStart = -1, bestLen = 0, runStart = -1;
    for (int y = 0; y < h; ++y) {
        const bool white = static_cast<unsigned char>(mean[y]) > 235;
        if (white && runStart < 0)
            runStart = y;
        if (!white || y == h - 1) {
            const int end = white ? y + 1 : y;
            if (runStart >= 0) {
                const int len = end - runStart;
                if (len > bestLen) { bestLen = len; bestStart = runStart; }
            }
            runStart = -1;
        }
    }
    if (bestStart < 0 || bestLen <= 200)
        return src;

    const int newH = h - bestLen;
    QImage dst(w, newH, QImage::Format_Grayscale8);
    if (dst.isNull())
        return src;
    dst.fill(0);
    for (int y = 0; y < bestStart; ++y)
        memcpy(dst.scanLine(y), src.constScanLine(y), w);
    for (int y = bestStart + bestLen; y < h; ++y)
        memcpy(dst.scanLine(y - bestLen), src.constScanLine(y), w);
    return dst;
}

static QImage normaliseHeight(const QImage &src, int targetH)
{
    if (targetH <= 0 || src.height() == targetH)
        return src;
    const int w = src.width(), h = src.height();
    QImage dst(w, targetH, QImage::Format_Grayscale8);
    if (dst.isNull())
        return QImage();
    dst.fill(0);
    if (h > targetH) {
        const int top = (h - targetH) / 2;
        for (int y = 0; y < targetH; ++y)
            memcpy(dst.scanLine(y), src.constScanLine(top + y), w);
    } else {
        const int top = (targetH - h) / 2;
        for (int y = 0; y < h; ++y)
            memcpy(dst.scanLine(top + y), src.constScanLine(y), w);
    }
    return dst;
}

bool Stitcher::loadFrames(const LoadOptions &opt,
                          QList<QImage> *frames, QList<FrameMeta> *meta, QString *err)
{
    QDir dir(opt.inputDir);
    if (!dir.exists()) {
        if (err) *err = "input directory does not exist: " + opt.inputDir;
        return false;
    }
    const QFileInfoList files = dir.entryInfoList(
                QStringList() << "*.bmp" << "*.BMP", QDir::Files, QDir::Name);
    if (files.isEmpty()) {
        if (err) *err = "no .bmp files in " + opt.inputDir;
        return false;
    }

    frames->clear();
    meta->clear();
    for (int i = 0; i < files.size(); ++i) {
        const QString path = files.at(i).absoluteFilePath();
        QImage raw(path);
        if (raw.isNull()) {
            if (err) *err = "cannot decode image: " + path;
            return false;
        }
        FrameMeta m;
        m.file = files.at(i).fileName();
        m.origWidth  = raw.width();
        m.origHeight = raw.height();

        QImage g = toGray8(raw);
        // Normalise first: otherwise dropWhiteBand's shortened frames would be
        // padded straight back to uniformHeight.
        g = normaliseHeight(g, opt.uniformHeight);
        if (opt.dropBlank)
            g = dropWhiteBand(g);
        if (g.isNull()) {
            if (err) *err = "out of memory while normalising " + path;
            return false;
        }
        m.usedHeight = g.height();
        frames->append(g);
        meta->append(m);
    }
    return true;
}

bool Stitcher::stitchQt(const QList<QImage> &frames, int step,
                        QImage *canvas, QString *err)
{
    if (frames.isEmpty()) {
        if (err) *err = "no frames";
        return false;
    }
    const int W = frames.at(0).width();
    qint64 total = 0;
    if (step <= 0) {
        for (int i = 0; i < frames.size(); ++i)
            total += frames.at(i).height();
    } else {
        total = static_cast<qint64>(frames.size() - 1) * step
                + frames.last().height();
    }
    if (total > INT_MAX) {
        if (err) *err = "canvas too tall";
        return false;
    }
    const int H = static_cast<int>(total);

    QImage out(W, H, QImage::Format_Grayscale8);
    if (out.isNull()) {
        if (err) *err = "out of memory allocating the Qt canvas";
        return false;
    }
    out.fill(0);

    qint64 y = 0;
    for (int i = 0; i < frames.size(); ++i) {
        const QImage &f = frames.at(i);
        const qint64 rowOff = (step > 0) ? static_cast<qint64>(i) * step : y;
        for (int r = 0; r < f.height(); ++r) {
            const qint64 dstRow = rowOff + r;
            if (dstRow >= 0 && dstRow < H)
                memcpy(out.scanLine(static_cast<int>(dstRow)),
                       f.constScanLine(r), qMin(W, f.width()));
        }
        if (step <= 0)
            y += f.height();
    }
    *canvas = out;
    return true;
}

void Stitcher::computeLayout(QList<FrameMeta> *meta, int step)
{
    int y = 0;
    for (int i = 0; i < meta->size(); ++i) {
        FrameMeta &m = (*meta)[i];
        m.yStart = (step > 0) ? i * step : y;
        m.yEnd   = m.yStart + m.usedHeight;
        if (step <= 0)
            y += m.usedHeight;
    }
}

bool Stitcher::writeLayout(const QString &path, const QList<FrameMeta> &meta,
                           int width, int height, int step,
                           const QString &engine, QString *err)
{
    QJsonObject root;
    root.insert("engine", engine);
    root.insert("width", width);
    root.insert("height", height);
    root.insert("step", step);
    QJsonArray arr;
    for (int i = 0; i < meta.size(); ++i) {
        const FrameMeta &m = meta.at(i);
        QJsonObject o;
        o.insert("index", i);
        o.insert("file", m.file);
        o.insert("orig_width", m.origWidth);
        o.insert("orig_height", m.origHeight);
        o.insert("used_height", m.usedHeight);
        o.insert("y_start", m.yStart);
        o.insert("y_end", m.yEnd);
        arr.append(o);
    }
    root.insert("frames", arr);

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (err) *err = "cannot write layout: " + path;
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    f.close();
    return true;
}

bool Stitcher::savePreview(const QImage &canvas, const QString &path,
                           QString *actualPath, QString *err)
{
    if (canvas.isNull()) {
        if (err) *err = "empty canvas, preview skipped";
        return false;
    }
    QImage small = canvas.scaledToWidth(600, Qt::SmoothTransformation);
    if (small.save(path, "JPG", 88)) {
        if (actualPath) *actualPath = path;
        return true;
    }
    // No qjpeg.dll plugin -> BMP is built into QtGui and always available.
    const int dot = path.lastIndexOf('.');
    const QString fallback = (dot > 0 ? path.left(dot) : path) + ".bmp";
    if (small.save(fallback, "BMP")) {
        if (actualPath) *actualPath = fallback;
        if (err) *err = "JPEG plugin unavailable; preview saved as " + fallback;
        return true;
    }
    if (err) *err = "cannot write preview (JPEG and BMP both failed): " + path;
    return false;
}
