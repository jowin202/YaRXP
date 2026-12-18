#include "screenshotmatcher.h"

#include <QSet>
#include <QHash>
#include <QByteArray>
#include <QtMath>
#include <QtNumeric>
#include <algorithm>

ScreenshotMatcher::ScreenshotMatcher(Mode mode, QImage screenshot, QImage tileset, QImage autotiles,
                                     double tile_size, double offset_x, double offset_y, QObject *parent)
    : QThread(parent), mode(mode), screenshot(screenshot), tileset(tileset), autotiles(autotiles),
      tile_size(tile_size), offset_x(offset_x), offset_y(offset_y)
{
}

void ScreenshotMatcher::run()
{
    if (this->screenshot.isNull()) return;
    this->prepare_image();
    this->build_candidates();
    if (this->opaque_ids.empty()) return;

    if (this->mode == DETECT)
        this->detect();
    else
        this->convert();
}

// ---------------------------------------------------------------------------
// preparation
// ---------------------------------------------------------------------------

void ScreenshotMatcher::prepare_image()
{
    QImage img = this->screenshot.convertToFormat(QImage::Format_RGB32);
    img_w = img.width();
    img_h = img.height();
    pixels.resize(size_t(img_w) * img_h * 3);
    for (int y = 0; y < img_h; y++)
    {
        const QRgb *line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        float *out = &pixels[size_t(y) * img_w * 3];
        for (int x = 0; x < img_w; x++)
        {
            out[3*x] = qRed(line[x]);
            out[3*x+1] = qGreen(line[x]);
            out[3*x+2] = qBlue(line[x]);
        }
    }
}

void ScreenshotMatcher::build_candidates()
{
    QSet<QByteArray> seen; //identical tiles are only compared once (the first one wins)

    auto add = [&](const QImage &img, int tx, int ty, int id)
    {
        QImage t = img.copy(32 * tx, 32 * ty, 32, 32).convertToFormat(QImage::Format_ARGB32);
        float f[N];
        float a[R * R];
        float amin = 1, asum = 0;
        for (int by = 0; by < R; by++)
        {
            for (int bx = 0; bx < R; bx++)
            {
                float sa = 0, sr = 0, sg = 0, sb = 0;
                for (int py = 0; py < 32 / R; py++)
                {
                    const QRgb *line = reinterpret_cast<const QRgb*>(t.constScanLine(by * (32 / R) + py));
                    for (int px = 0; px < 32 / R; px++)
                    {
                        QRgb p = line[bx * (32 / R) + px];
                        float al = qAlpha(p) / 255.0f;
                        sa += al;
                        sr += qRed(p) * al;
                        sg += qGreen(p) * al;
                        sb += qBlue(p) * al;
                    }
                }
                int k = by * R + bx;
                a[k] = sa / ((32 / R) * (32 / R));
                f[3*k] = sa > 0 ? sr / sa : 0;
                f[3*k+1] = sa > 0 ? sg / sa : 0;
                f[3*k+2] = sa > 0 ? sb / sa : 0;
                amin = qMin(amin, a[k]);
                asum += a[k];
            }
        }
        float amean = asum / (R * R);
        if (amean < 0.08f) return; //(almost) empty

        QByteArray key;
        key.reserve(N + R * R);
        for (int i = 0; i < N; i++) key.append(char(int(f[i]) >> 2));
        for (int i = 0; i < R * R; i++) key.append(char(int(a[i] * 63)));
        if (seen.contains(key)) return;
        seen.insert(key);

        if (amin > 0.98f)
        {
            opaque_ids.push_back(id);
            for (int i = 0; i < N; i++) opaque_f.append(f[i]);
            //coarse features: 2x2 average
            for (int y = 0; y < R4; y++)
                for (int x = 0; x < R4; x++)
                    for (int c = 0; c < 3; c++)
                    {
                        int s = R / R4;
                        float sum = 0;
                        for (int dy = 0; dy < s; dy++)
                            for (int dx = 0; dx < s; dx++)
                                sum += f[3 * ((y * s + dy) * R + x * s + dx) + c];
                        opaque_f4.push_back(sum / (s * s));
                    }
        }
        else
        {
            overlay_ids.push_back(id);
            for (int i = 0; i < N; i++) overlay_f.append(f[i]);
            float s = 0;
            for (int k = 0; k < R * R; k++)
                for (int c = 0; c < 3; c++)
                {
                    overlay_a.push_back(a[k]);
                    s += a[k];
                }
            overlay_asum.push_back(s);
            //coarse features: 2x2 average, colour weighted by alpha
            for (int y = 0; y < R4; y++)
                for (int x = 0; x < R4; x++)
                {
                    int q = R / R4;
                    float sa = 0, sc[3] = {0, 0, 0};
                    for (int dy = 0; dy < q; dy++)
                        for (int dx = 0; dx < q; dx++)
                        {
                            int k = (y * q + dy) * R + x * q + dx;
                            sa += a[k];
                            for (int c = 0; c < 3; c++) sc[c] += f[3 * k + c] * a[k];
                        }
                    for (int c = 0; c < 3; c++)
                    {
                        overlay_f4.push_back(sa > 0 ? sc[c] / sa : 0);
                        overlay_a4.push_back(sa / (q * q));
                    }
                }
        }
    };

    //autotiles first: if a tile exists as autotile and as normal tile, the autotile is used
    for (int ty = 0; ty < this->autotiles.height() / 32; ty++)
        for (int tx = 0; tx < 8; tx++)
        {
            int id = 8 * ty + tx;
            if (id >= 48 && id < 384)
                add(this->autotiles, tx, ty, id);
        }
    for (int ty = 0; ty < this->tileset.height() / 32; ty++)
        for (int tx = 0; tx < 8 && tx < this->tileset.width() / 32; tx++)
            add(this->tileset, tx, ty, 384 + 8 * ty + tx);
}

// ---------------------------------------------------------------------------
// sampling
// ---------------------------------------------------------------------------

//averages the area of one cell down to res x res pixels (4x4 bilinear samples per pixel)
void ScreenshotMatcher::sample_cell(double s, double ox, double oy, int cx, int cy, int res, float *out) const
{
    const int SUB = 4;
    double step = s / res;
    double x_start = ox + cx * s;
    double y_start = oy + cy * s;
    for (int py = 0; py < res; py++)
    {
        for (int px = 0; px < res; px++)
        {
            float acc[3] = {0, 0, 0};
            for (int sy = 0; sy < SUB; sy++)
            {
                double y = y_start + (py + (sy + 0.5) / SUB) * step - 0.5;
                y = qBound(0.0, y, double(img_h - 1));
                int y0 = int(y);
                int y1 = qMin(y0 + 1, img_h - 1);
                float fy = float(y - y0);
                for (int sx = 0; sx < SUB; sx++)
                {
                    double x = x_start + (px + (sx + 0.5) / SUB) * step - 0.5;
                    x = qBound(0.0, x, double(img_w - 1));
                    int x0 = int(x);
                    int x1 = qMin(x0 + 1, img_w - 1);
                    float fx = float(x - x0);
                    const float *p00 = &pixels[(size_t(y0) * img_w + x0) * 3];
                    const float *p01 = &pixels[(size_t(y0) * img_w + x1) * 3];
                    const float *p10 = &pixels[(size_t(y1) * img_w + x0) * 3];
                    const float *p11 = &pixels[(size_t(y1) * img_w + x1) * 3];
                    for (int c = 0; c < 3; c++)
                        acc[c] += (p00[c] * (1 - fx) + p01[c] * fx) * (1 - fy) + (p10[c] * (1 - fx) + p11[c] * fx) * fy;
                }
            }
            for (int c = 0; c < 3; c++)
                out[3 * (py * res + px) + c] = acc[c] / (SUB * SUB);
        }
    }
}

static inline float l1(const float *a, const float *b, int n)
{
    float s = 0;
    for (int i = 0; i < n; i++)
        s += qAbs(a[i] - b[i]);
    return s / n;
}

// ---------------------------------------------------------------------------
// grid detection
// ---------------------------------------------------------------------------

//tile sizes for which the image gradient repeats (the tile size or a multiple of it)
QList<double> ScreenshotMatcher::period_candidates() const
{
    QVector<float> gray(size_t(img_w) * img_h);
    for (int i = 0; i < int(gray.size()); i++)
        gray[i] = 0.299f * pixels[3*i] + 0.587f * pixels[3*i+1] + 0.114f * pixels[3*i+2];

    const double D_MIN = 8, D_MAX = 80, D_STEP = 0.25;
    int count = int((D_MAX - D_MIN) / D_STEP) + 1;
    QVector<double> v(count, 0);

    for (int dir = 0; dir < 2; dir++)
    {
        //gradient along the direction, lines sampled with step 2
        int len = dir == 0 ? img_w : img_h;
        int lines = dir == 0 ? img_h : img_w;
        if (len < D_MAX + 4) continue;
        QVector<QVector<float>> g;
        double norm = 0;
        for (int l = 0; l < lines; l += 2)
        {
            QVector<float> line(len - 1);
            for (int i = 0; i < len - 1; i++)
            {
                float a = dir == 0 ? gray[size_t(l) * img_w + i] : gray[size_t(i) * img_w + l];
                float b = dir == 0 ? gray[size_t(l) * img_w + i + 1] : gray[size_t(i + 1) * img_w + l];
                line[i] = b - a;
                norm += qAbs(line[i]);
            }
            g.push_back(line);
        }
        norm /= double(g.size()) * (len - 1);
        if (norm <= 0) continue;

        for (int k = 0; k < count; k++)
        {
            double d = D_MIN + k * D_STEP;
            int i0 = int(d);
            float fr = float(d - i0);
            double sum = 0;
            long n = 0;
            for (const QVector<float> &line : g)
            {
                int m = int(line.size()) - i0 - 1;
                for (int i = 0; i < m; i++)
                    sum += qAbs(line[i] - ((1 - fr) * line[i + i0] + fr * line[i + i0 + 1]));
                n += qMax(0, m);
            }
            if (n > 0)
                v[k] += sum / n / norm;
        }
    }

    auto v_at = [&](double d) { return v[qBound(0, int(qRound((d - D_MIN) / D_STEP)), count - 1)]; };

    //score of a tile size: self similarity at s and 2s
    QList<QPair<double,double>> scores; //score, size
    QVector<double> sc;
    QList<double> sizes;
    for (double s = 10; s <= 40; s += D_STEP)
    {
        sizes.append(s);
        sc.push_back((v_at(s) + v_at(2 * s)) / 2);
    }
    for (int i = 0; i < int(sc.size()); i++)
    {
        bool minimum = (i == 0 || sc[i] <= sc[i - 1]) && (i + 1 == int(sc.size()) || sc[i] <= sc[i + 1]);
        if (minimum)
            scores.append(qMakePair(sc[i], sizes.at(i)));
    }
    std::sort(scores.begin(), scores.end());

    QList<double> result;
    auto add = [&](double s) {
        if (s < 10 || s > 64) return;
        for (double r : result)
            if (qAbs(r - s) < 0.1) return;
        result.append(s);
    };
    //integer tile sizes are the most common (unscaled screenshots)
    for (int i = 0; i < scores.count() && i < 3; i++)
    {
        double s = scores.at(i).second;
        if (qAbs(s - qRound(s)) <= 0.25) add(qRound(s));
        if (qAbs(s / 2 - qRound(s / 2)) <= 0.25) add(qRound(s / 2));
        add(s);
        add(s / 2);
    }
    if (result.isEmpty())
    {
        add(16);
        add(32);
    }
    return result;
}

//fixed points of the screenshot with structure (flat areas fit any grid)
void ScreenshotMatcher::choose_sample_points()
{
    sample_points = this->structured_points(QRect(0, 0, img_w, img_h), 160);
}

QList<QPoint> ScreenshotMatcher::structured_points(QRect area, int count) const
{
    QList<QPoint> points;
    area = area.intersected(QRect(0, 0, img_w, img_h));
    if (area.isEmpty()) return points;
    quint32 state = 12345;
    QList<QPair<float,QPoint>> candidates;
    for (int k = 0; k < count * 10; k++)
    {
        state = state * 1103515245u + 12345u;
        int x = area.x() + int((state >> 8) % quint32(qMax(1, area.width())));
        state = state * 1103515245u + 12345u;
        int y = area.y() + int((state >> 8) % quint32(qMax(1, area.height())));
        //color variation in the surrounding
        float sum = 0;
        int n = 0;
        for (int dy = -8; dy < 8; dy += 2)
            for (int dx = -8; dx < 8; dx += 2)
            {
                int x1 = qBound(0, x + dx, img_w - 2), y1 = qBound(0, y + dy, img_h - 1);
                const float *p = &pixels[(size_t(y1) * img_w + x1) * 3];
                sum += qAbs(p[0] - p[3]) + qAbs(p[1] - p[4]) + qAbs(p[2] - p[5]);
                n++;
            }
        candidates.append(qMakePair(-sum / n, QPoint(x, y)));
    }
    std::sort(candidates.begin(), candidates.end(), [](const QPair<float,QPoint> &a, const QPair<float,QPoint> &b){ return a.first < b.first; });
    //the most structured ones, but not only one region: every third one of the top
    for (int k = 0; k < candidates.count() && points.count() < count; k += 3)
        points.append(candidates.at(k).second);
    return points;
}

//mean of the better 75 % of the distances of the sample cells to their best opaque tile (low = grid fits)
float ScreenshotMatcher::grid_score(double s, double ox, double oy, int res, const QList<QPoint> *points) const
{
    const QList<QPoint> &sample_points = points ? *points : this->sample_points;
    int nx = cells_x(img_w, s, ox);
    int ny = cells_x(img_h, s, oy);
    if (nx < 2 || ny < 2 || sample_points.isEmpty()) return float(qInf());

    int n = res * res * 3;
    const QVector<float> &features = res == R ? opaque_f : opaque_f4;
    //the sample cells are independent: split them among several threads
    int count = sample_points.count();
    QVector<float> dists(count);
    QVector<int> best_ids(count);
    QVector<float> cells(size_t(count) * n);
    size_t no = opaque_ids.size();
    int threads = qBound(1, QThread::idealThreadCount(), 16);
    auto parallel = [&](auto work)
    {
        QList<QThread*> pool;
        for (int t = 1; t < threads; t++)
        {
            int from = count * t / threads, to = count * (t + 1) / threads;
            pool.append(QThread::create([=]{ work(from, to); }));
            pool.last()->start();
        }
        work(0, count / threads);
        for (QThread *t : pool)
        {
            t->wait();
            delete t;
        }
    };

    //1. best opaque tile
    parallel([&](int from, int to)
    {
        for (int k = from; k < to; k++)
        {
            const QPoint &p = sample_points.at(k);
            int cx = qBound(0, int(qFloor((p.x() - ox) / s)), nx - 1);
            int cy = qBound(0, int(qFloor((p.y() - oy) / s)), ny - 1);
            float *cell = &cells[size_t(k) * n];
            this->sample_cell(s, ox, oy, cx, cy, res, cell);
            float best = float(qInf());
            int best_j = 0;
            for (size_t j = 0; j < no; j++)
            {
                float d = l1(cell, &features[j * n], n);
                if (d < best) { best = d; best_j = int(j); }
            }
            dists[k] = best;
            best_ids[k] = best_j;
        }
    });

    //2. tiles with transparency (trees, houses, ...) on the most common grounds
    size_t nv = overlay_ids.size();
    if (nv > 0)
    {
        QHash<int,int> count_ids;
        for (int k = 0; k < count; k++)
            if (dists[k] < 12) count_ids[best_ids[k]]++;
        QList<QPair<int,int>> sorted;
        for (auto it = count_ids.constBegin(); it != count_ids.constEnd(); ++it)
            sorted.append(qMakePair(-it.value(), it.key()));
        std::sort(sorted.begin(), sorted.end());
        const QVector<float> &of = res == R ? overlay_f : overlay_f4;
        const QVector<float> &oa = res == R ? overlay_a : overlay_a4;
        QVector<float> composites;
        for (int g = 0; g < sorted.count() && g < 3; g++)
        {
            const float *gf = &features[size_t(sorted.at(g).second) * n];
            for (size_t j = 0; j < nv; j++)
                for (int i = 0; i < n; i++)
                    composites.push_back(of[j * n + i] * oa[j * n + i] + gf[i] * (1 - oa[j * n + i]));
        }
        size_t nc = composites.size() / n;
        parallel([&](int from, int to)
        {
            for (int k = from; k < to; k++)
            {
                if (dists[k] < 3) continue;
                const float *cell = &cells[size_t(k) * n];
                for (size_t j = 0; j < nc; j++)
                    dists[k] = qMin(dists[k], l1(cell, &composites[j * n], n));
            }
        });
    }

    std::sort(dists.begin(), dists.end());
    int keep = qMax(1, int(dists.size()) * 3 / 4);
    double sum = 0;
    for (int k = 0; k < keep; k++) sum += dists[k];
    return float(sum / keep);
}

//A slightly wrong tile size lets the grid drift over a large screenshot (13 instead of 12.95 px:
//7 px over 148 tiles), the grid score hardly sees it, because it fits in one part of the image.
//So the offset is measured in strips: with the size s0 the local offset changes linearly with the
//position, o(c) = O * s0 / S + c * (1 - s0 / S), the slope gives the exact size S.
ScreenshotMatcher::Grid ScreenshotMatcher::refine_size(Grid g)
{
    auto wrap = [](double o, double s) { return o - s * qFloor(o / s); };
    Grid current = g;
    for (int round = 0; round < 2; round++)
    {
        double s0 = current.s;
        double sizes[2] = {0, 0}, offsets[2] = {current.ox, current.oy}, weights[2] = {0, 0};
        for (int dir = 0; dir < 2; dir++)
        {
            int extent = dir == 0 ? img_w : img_h;
            int strips = qBound(0, int(extent / (12 * s0)), 8); //at least 12 tiles per strip
            if (strips < 3) continue;
            QVector<double> pos, off;
            for (int k = 0; k < strips; k++)
            {
                int from = extent * k / strips, to = extent * (k + 1) / strips;
                QRect area = dir == 0 ? QRect(from, 0, to - from, img_h) : QRect(0, from, img_w, to - from);
                QList<QPoint> points = this->structured_points(area, 64);
                if (points.count() < 16) continue;
                float best_score = float(qInf());
                double best_o = 0;
                for (double o = 0; o < s0; o += 0.5)
                {
                    float sc = dir == 0 ? this->grid_score(s0, o, current.oy, R4, &points)
                                        : this->grid_score(s0, current.ox, o, R4, &points);
                    if (sc < best_score) { best_score = sc; best_o = o; }
                }
                //finer
                for (double d = -0.375; d <= 0.375; d += 0.125)
                {
                    double o = wrap(best_o + d, s0);
                    float sc = dir == 0 ? this->grid_score(s0, o, current.oy, R, &points)
                                        : this->grid_score(s0, current.ox, o, R, &points);
                    if (sc < best_score) { best_score = sc; best_o = o; }
                }
                pos.append((from + to) / 2.0);
                off.append(best_o);
            }
            if (pos.count() < 3) continue;
            //unwrap: neighbouring strips differ by less than half a tile
            for (int k = 1; k < off.count(); k++)
                off[k] += s0 * qRound((off[k - 1] - off[k]) / s0);
            //least squares line
            double n = pos.count(), sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (int k = 0; k < pos.count(); k++)
            {
                sx += pos[k]; sy += off[k]; sxx += pos[k] * pos[k]; sxy += pos[k] * off[k];
            }
            double den = n * sxx - sx * sx;
            if (qAbs(den) < 1e-9) continue;
            double b = (n * sxy - sx * sy) / den;
            double a = (sy - b * sx) / n;
            if (qAbs(b) > 0.1) continue; //no plausible drift
            sizes[dir] = s0 / (1 - b);
            offsets[dir] = wrap(a * sizes[dir] / s0, sizes[dir]);
            weights[dir] = extent;
        }
        if (weights[0] + weights[1] <= 0) break;
        double s = (sizes[0] * weights[0] + sizes[1] * weights[1]) / (weights[0] + weights[1]);
        //the offsets are positions of the first grid line: they stay, only the other axis is scaled
        double ox = weights[0] > 0 ? wrap(offsets[0], s) : wrap(current.ox * s / s0, s);
        double oy = weights[1] > 0 ? wrap(offsets[1], s) : wrap(current.oy * s / s0, s);

        //small search around the estimate
        Grid candidate = {this->grid_score(s, ox, oy, R), s, ox, oy};
        for (int ds = -2; ds <= 2; ds++)
            for (int dx = -2; dx <= 2; dx++)
                for (int dy = -2; dy <= 2; dy++)
                {
                    double s2 = s + ds * 0.005;
                    double ox2 = wrap(ox + dx * 0.25, s2), oy2 = wrap(oy + dy * 0.25, s2);
                    float sc = this->grid_score(s2, ox2, oy2, R);
                    if (sc < candidate.score) candidate = {sc, s2, ox2, oy2};
                }
        if (candidate.score >= current.score) break; //no improvement
        current = candidate;
        if (qAbs(current.s - s0) < 0.002) break;
    }
    return current;
}

void ScreenshotMatcher::detect()
{
    this->choose_sample_points();
    QList<double> sizes = this->period_candidates();
    const int OFFSETS = 8;
    int total = sizes.count() * OFFSETS * OFFSETS + 3 * 25 + 25 + 16 + 1;
    emit progress_start(total);
    int done = 0;

    //1. coarse: all candidate sizes, 8 x 8 offsets
    QList<Grid> grids;
    for (double s : sizes)
    {
        for (int i = 0; i < OFFSETS; i++)
        {
            for (int j = 0; j < OFFSETS; j++)
            {
                double ox = i * s / OFFSETS;
                double oy = j * s / OFFSETS;
                grids.append({this->grid_score(s, ox, oy, R4), s, ox, oy});
                emit progress(++done);
            }
        }
    }
    std::sort(grids.begin(), grids.end(), [](const Grid &a, const Grid &b){ return a.score < b.score; });

    //2. fine: the best ones at full resolution, offset in smaller steps
    const int KEEP = 3;
    auto wrap = [](double o, double s) { return o - s * qFloor(o / s); };
    Grid best = {float(qInf()), sizes.first(), 0, 0};
    for (int g = 0; g < KEEP && g < grids.count(); g++)
    {
        const Grid c = grids.at(g);
        for (int dx = -2; dx <= 2; dx++)
            for (int dy = -2; dy <= 2; dy++)
            {
                double ox = wrap(c.ox + dx * c.s / 16, c.s), oy = wrap(c.oy + dy * c.s / 16, c.s);
                float score = this->grid_score(c.s, ox, oy, R);
                if (score < best.score)
                    best = {score, c.s, ox, oy};
                emit progress(++done);
            }
    }
    Grid start = best;
    for (int dx = -2; dx <= 2; dx++)
        for (int dy = -2; dy <= 2; dy++)
        {
            double ox = wrap(start.ox + dx * start.s / 64, start.s), oy = wrap(start.oy + dy * start.s / 64, start.s);
            float score = this->grid_score(start.s, ox, oy, R);
            if (score < best.score)
                best = {score, start.s, ox, oy};
            emit progress(++done);
        }

    //3. tile size in small steps (scaled around the image center, so the grid stays in place there);
    //   finds sizes that are a bit off also in small screenshots, where 4. does not work
    start = best;
    double cx = img_w / 2.0, cy = img_h / 2.0;
    for (int ds = -8; ds <= 8; ds++)
    {
        if (ds == 0) continue;
        double s = start.s + ds * 0.0625;
        double ox = wrap(cx - (cx - start.ox) * s / start.s, s);
        double oy = wrap(cy - (cy - start.oy) * s / start.s, s);
        //the scaling is never exact: small offset correction
        for (int d = 0; d < 5; d++)
        {
            double ox2 = ox + (d == 1 ? 1 : d == 2 ? -1 : 0) * s / 32;
            double oy2 = oy + (d == 3 ? 1 : d == 4 ? -1 : 0) * s / 32;
            float score = this->grid_score(s, wrap(ox2, s), wrap(oy2, s), R);
            if (score < best.score - 0.05f)
                best = {score, s, wrap(ox2, s), wrap(oy2, s)};
        }
        emit progress(++done);
    }

    //4. exact tile size: from the drift of the local offsets across the image (large screenshots)
    best = this->refine_size(best);
    emit progress(total);

    emit grid_detected(best.s, best.ox, best.oy);
}

// ---------------------------------------------------------------------------
// conversion
// ---------------------------------------------------------------------------

void ScreenshotMatcher::convert()
{
    double s = this->tile_size;
    int nx = cells_x(img_w, s, offset_x);
    int ny = cells_x(img_h, s, offset_y);
    int n = nx * ny;
    if (n <= 0) return;
    emit progress_start(2 * n);

    QVector<float> cells(size_t(n) * N);
    for (int i = 0; i < n; i++)
        this->sample_cell(s, offset_x, offset_y, i % nx, i / nx, R, &cells[size_t(i) * N]);

    //1. best opaque tiles (ground)
    const int TOP_G = 4;
    size_t no = opaque_ids.size();
    QVector<int> g_best(n);
    QVector<float> g_dist(n);
    QVector<QVector<int>> g_top(n);
    for (int i = 0; i < n; i++)
    {
        const float *x = &cells[size_t(i) * N];
        QVector<QPair<float,int>> top; //sorted, at most TOP_G
        for (size_t j = 0; j < no; j++)
        {
            float d = l1(x, &opaque_f[j * N], N);
            if (int(top.size()) < TOP_G || d < top.back().first)
            {
                auto it = std::upper_bound(top.begin(), top.end(), qMakePair(d, int(j)));
                top.insert(it, qMakePair(d, int(j)));
                if (int(top.size()) > TOP_G) top.pop_back();
            }
        }
        g_best[i] = top.front().second;
        g_dist[i] = top.front().first;
        for (const auto &t : top) g_top[i].push_back(t.second);
        if (i % 64 == 0) emit progress(i);
    }

    //most common grounds (e.g. grass) are always tried below overlays
    QHash<int,int> count;
    for (int g : g_best) count[g]++;
    QList<QPair<int,int>> common_list;
    for (auto it = count.constBegin(); it != count.constEnd(); ++it)
        common_list.append(qMakePair(-it.value(), it.key()));
    std::sort(common_list.begin(), common_list.end());
    QList<int> common;
    for (int i = 0; i < common_list.count() && i < 4; i++)
        common.append(common_list.at(i).second);

    QVector<int> ground(n), overlay(n, 0);
    QVector<float> distance(n);
    for (int i = 0; i < n; i++)
    {
        ground[i] = opaque_ids[g_best[i]];
        distance[i] = g_dist[i];
    }

    //2. overlays (compared on their visible pixels) on top of a ground tile
    const int TOP_O = 8;
    size_t nv = overlay_ids.size();
    QVector<float> comp(N);
    for (int i = 0; i < n && nv > 0; i++)
    {
        const float *x = &cells[size_t(i) * N];
        QVector<QPair<float,int>> top;
        for (size_t j = 0; j < nv; j++)
        {
            const float *f = &overlay_f[j * N];
            const float *a = &overlay_a[j * N];
            float sum = 0;
            for (int k = 0; k < N; k++)
                sum += qAbs(x[k] - f[k]) * a[k];
            float d = sum / overlay_asum[j];
            if (int(top.size()) < TOP_O || d < top.back().first)
            {
                auto it = std::upper_bound(top.begin(), top.end(), qMakePair(d, int(j)));
                top.insert(it, qMakePair(d, int(j)));
                if (int(top.size()) > TOP_O) top.pop_back();
            }
        }

        int cx = i % nx, cy = i / nx;
        QList<int> grounds;
        auto add_ground = [&](int g) { if (!grounds.contains(g)) grounds.append(g); };
        for (int g : g_top[i]) add_ground(g);
        for (int g : common) add_ground(g);
        if (cx > 0) add_ground(g_best[i - 1]);
        if (cx + 1 < nx) add_ground(g_best[i + 1]);
        if (cy > 0) add_ground(g_best[i - nx]);
        if (cy + 1 < ny) add_ground(g_best[i + nx]);

        float best = g_dist[i] - 0.5f; //an overlay has to be clearly better
        int best_g = -1, best_o = -1;
        for (const auto &t : top)
        {
            const float *f = &overlay_f[size_t(t.second) * N];
            const float *a = &overlay_a[size_t(t.second) * N];
            for (int g : grounds)
            {
                const float *gf = &opaque_f[size_t(g) * N];
                float sum = 0;
                for (int k = 0; k < N; k++)
                    sum += qAbs(x[k] - (f[k] * a[k] + gf[k] * (1 - a[k])));
                float d = sum / N;
                if (d < best)
                {
                    best = d;
                    best_g = g;
                    best_o = t.second;
                }
            }
        }
        if (best_o >= 0)
        {
            ground[i] = opaque_ids[best_g];
            overlay[i] = overlay_ids[best_o];
            distance[i] = best;
        }
        if (i % 64 == 0) emit progress(n + i);
    }
    emit progress(2 * n);
    emit has_result(nx, ny, ground, overlay, distance);
}
