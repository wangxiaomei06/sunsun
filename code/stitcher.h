#ifndef STITCHER_H
#define STITCHER_H

#include <QImage>
#include <QList>
#include <QString>

struct FrameMeta {
    QString file;
    int origWidth   = 0;
    int origHeight  = 0;
    int usedHeight  = 0;
    int yStart      = 0;
    int yEnd        = 0;
};

struct LoadOptions {
    QString inputDir;
    int     uniformHeight = 5490;  // 0 = keep each frame's own height
    bool    dropBlank     = false;
};

namespace Stitcher {

// Enumerate *.bmp (sorted by name), convert to Grayscale8 and normalise height.
bool loadFrames(const LoadOptions &opt,
                QList<QImage> *frames, QList<FrameMeta> *meta, QString *err);

// Pure-Qt fallback canvas. step == 0 -> tail-to-head; step > 0 -> overwrite overlap.
bool stitchQt(const QList<QImage> &frames, int step, QImage *canvas, QString *err);

// Fill y_start / y_end for every frame.
void computeLayout(QList<FrameMeta> *meta, int step);

bool writeLayout(const QString &path, const QList<FrameMeta> &meta,
                 int width, int height, int step, const QString &engine, QString *err);

// Tries JPEG (Qt imageformats plugin); falls back to BMP if unavailable.
// actualPath receives the file that was really written.
bool savePreview(const QImage &canvas, const QString &path,
                 QString *actualPath, QString *err);

} // namespace Stitcher

#endif // STITCHER_H
