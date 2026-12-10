#include "asciifield.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QtMath>
#include <qqml.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
// Fifteen frames a second is plenty for something that drifts and shimmers,
// and keeps the work behind it small.
constexpr int frameMs = 66;

double hash(int x, int y) {
    quint32 h = quint32(x) * 374761393u + quint32(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return double(h ^ (h >> 16)) / 4294967295.0;
}

double smooth(double a, double b, double v) {
    const double t = std::clamp((v - a) / (b - a), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

// Value noise, smooth between lattice points.
double noise(double x, double y) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const double fx = x - ix, fy = y - iy;
    const double sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const double top = hash(ix, iy) * (1 - sx) + hash(ix + 1, iy) * sx;
    const double bottom = hash(ix, iy + 1) * (1 - sx) + hash(ix + 1, iy + 1) * sx;
    return top * (1 - sy) + bottom * sy;
}

double fbm(double x, double y) {
    return noise(x, y) * 0.55 + noise(x * 2.1 + 7, y * 2.1 + 3) * 0.3 + noise(x * 4.3 + 1, y * 4.3 + 9) * 0.15;
}

// Dark to bright. The glyphs get denser, which is what makes it read as light.
char ramp(double level) {
    static const char glyphs[] = " .:-=+*#%@";
    const int i = int(std::clamp(level, 0.0, 0.999) * (sizeof glyphs - 1));
    return glyphs[i];
}

AsciiField::Cell moon(double x, double y, double aspect, double t) {
    // Up in the sky, clear of the heading that sits in the middle of the start screen.
    const double cx = aspect / 2, cy = 0.24, radius = 0.13;
    const double dx = x - cx, dy = y - cy;
    const double d = std::hypot(dx, dy);
    const double horizon = 0.7 + 0.015 * std::sin(x * 5 + 1);

    if (y > horizon) {
        // A meadow: blades leaning with a wind that travels across it, lit
        // beneath the moon.
        const double depth = (y - horizon) / (1 - horizon);
        const double wind = std::sin(x * 22 - t * 1.6 + y * 4) + 0.6 * std::sin(x * 9 - t * 0.9);
        const char blade = wind > 0.7 ? '/' : wind < -0.7 ? '\\' : (wind > 0.2 ? '!' : '|');
        const double lit = std::exp(-dx * dx / 0.09) * (1 - depth * 0.5);
        double level = 0.18 + 0.3 * depth + 0.4 * lit + 0.1 * std::sin(x * 40 + t);
        const double gap = hash(int(x * 90), int(y * 90));
        if (gap > 0.82)
            return {gap > 0.93 ? ':' : '.', float(level * 0.7)};
        return {blade, float(std::clamp(level, 0.0, 1.0))};
    }

    if (d < radius) {
        // The disc, brighter in the middle, with a few craters that don't move.
        const double crater = smooth(0.58, 0.78, fbm(x * 15, y * 15));
        const double level = 0.74 + 0.26 * (1 - d / radius) - 0.3 * crater;
        return {ramp(level), float(level)};
    }

    // Sky: a faint gradient, a glow around the moon, clouds drifting past, stars.
    double level = 0.02 + 0.07 * (1 - y);
    level += 0.5 * std::exp(-(d - radius) * 8) * (1 - smooth(0.0, 0.5, d - radius));
    const double cloud = smooth(0.52, 0.8, fbm(x * 3 + t * 0.035, y * 7 + 2));
    level += cloud * 0.28 * (1 - y * 0.6);
    // Now and then a shooting star crosses, with a short tail.
    {
        const double period = 11, life = 1.1;
        const double phase = std::fmod(t, period);
        if (phase < life) {
            const double k = phase / life;
            const int round = int(t / period);
            const double startX = aspect * (0.15 + 0.6 * hash(round, 3)), startY = 0.05 + 0.15 * hash(round, 5);
            const double headX = startX + k * 0.5, headY = startY + k * 0.25;
            const double along = (x - headX) * 0.894 + (y - headY) * 0.447;     // along the path
            const double across = -(x - headX) * 0.447 + (y - headY) * 0.894;   // away from it
            if (along <= 0.01 && along > -0.14 && std::fabs(across) < 0.007)
                return {along > -0.015 ? '*' : '\\', float(0.9 + along * 5)};
        }
    }
    const double star = hash(int(x * 70), int(y * 70));
    if (level < 0.2 && star > 0.986) {
        const double twinkle = 0.5 + 0.5 * std::sin(t * 2.2 + star * 997);
        return {star > 0.997 ? '*' : '.', float(0.3 + 0.7 * twinkle)};
    }
    return {ramp(level), float(level)};
}

AsciiField::Cell vortex(double x, double y, double aspect, double t) {
    const double dx = x - aspect / 2, dy = y - 0.5;
    const double r = std::hypot(dx, dy);
    const double a = std::atan2(dy, dx);
    // Arms that wind in toward the middle and turn slowly.
    const double phase = 3 * a + 7.5 * std::log(r + 0.06) - t * 0.9;
    const double arm = 0.5 + 0.5 * std::sin(phase);
    double level = arm * std::exp(-r * 2.4) + 0.55 * std::exp(-r * 13);
    level = std::clamp(level * 1.15, 0.0, 1.0);
    if (level < 0.07)
        return {' ', float(level)};
    if (level < 0.55) {
        // On the arms' flanks the glyph follows their direction.
        const double tangent = std::fmod(a + M_PI * 0.5 + 0.9 + 2 * M_PI, M_PI);
        static const char lines[] = "-\\|/";
        return {lines[int(std::fmod(tangent / (M_PI / 4) + 0.5, 4.0))], float(level)};
    }
    return {ramp(level), float(level)};
}

// Columns of characters falling at their own speeds, each with a fading tail.
AsciiField::Cell rain(double x, double y, double, double t) {
    const int column = int(x * 90);
    if (hash(column, 11) < 0.5)
        return {};
    const double speed = 0.12 + 0.3 * hash(column, 12);
    const double length = 0.16 + 0.3 * hash(column, 13);
    const double head = std::fmod(t * speed + hash(column, 14) * 3, 1.0 + length) - 0.0;
    const double behind = head - y;
    if (behind < 0 || behind > length)
        return {};
    static const char glyphs[] = "01{}[]<>/\\|=+*#$%&";
    const int pick = int(hash(column, int(y * 55) + int(t * 4 * speed * 5)) * (sizeof glyphs - 1));
    if (behind < 0.012)
        return {'@', 1.0f};
    return {glyphs[pick], float(0.9 * (1 - behind / length))};
}

// A sea in four layers of swell, the nearer ones larger and brighter.
AsciiField::Cell waves(double x, double y, double, double t) {
    for (int layer = 0; layer < 4; ++layer) {
        const double depth = layer / 3.0;
        const double crest = 0.4 + 0.15 * layer + (0.02 + 0.012 * layer) * std::sin(x * (4 + layer * 2.0) + t * (0.45 + layer * 0.2) + layer * 2)
                           + 0.01 * std::sin(x * 15 - t * 0.8 + layer);
        if (y < crest - 0.004)
            return {};
        // The crest line itself, drawn thick and bright.
        if (y < crest + 0.016)
            return {y < crest + 0.006 ? '~' : '-', float(0.55 + 0.4 * depth)};
        // Below it, the body of the water, until the next crest takes over.
        const double next = 0.4 + 0.15 * (layer + 1);
        if (layer == 3 || y < next - 0.05) {
            const double pattern = hash(int(x * 90 + t * (1 + layer)), int(y * 90) + layer * 7);
            if (pattern > 0.72 - 0.15 * depth)
                return {pattern > 0.92 ? '=' : ':', float(0.25 + 0.35 * depth)};
            return {};
        }
    }
    return {};
}

// The printable characters, as coverage masks at one cell size.
struct Atlas {
    int width = 0, height = 0;
    qreal ratio = 0;
    std::array<QByteArray, 128> masks;
};

const Atlas &atlasFor(qreal ratio) {
    static Atlas atlas;
    if (atlas.ratio == ratio)
        return atlas;
    atlas = {};
    atlas.ratio = ratio;
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(int(std::round(12 * ratio)));
    const QFontMetricsF metrics(font);
    atlas.width = std::max(4, int(std::ceil(metrics.horizontalAdvance('M'))));
    atlas.height = std::max(6, int(std::ceil(metrics.height())));
    for (int c = 33; c < 127; ++c) {
        QImage glyph(atlas.width, atlas.height, QImage::Format_Alpha8);
        glyph.fill(0);
        QPainter painter(&glyph);
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(QRectF(0, 0, atlas.width, atlas.height), Qt::AlignCenter, QString(QChar(c)));
        painter.end();
        QByteArray mask(atlas.width * atlas.height, 0);
        for (int y = 0; y < atlas.height; ++y)
            memcpy(mask.data() + y * atlas.width, glyph.constScanLine(y), atlas.width);
        atlas.masks[c] = mask;
    }
    return atlas;
}

QRgb mix(QColor a, QColor b, double amount) {
    amount = std::clamp(amount, 0.0, 1.0);
    return qRgb(int(a.red() + (b.red() - a.red()) * amount), int(a.green() + (b.green() - a.green()) * amount),
                int(a.blue() + (b.blue() - a.blue()) * amount));
}
}

AsciiField::AsciiField(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    m_tick.setInterval(frameMs);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_seconds = m_base + m_clock.elapsed() / 1000.0;
        update();
    });
}

void AsciiField::registerType() {
    qmlRegisterType<AsciiField>("Omavibe", 1, 0, "AsciiField");
}

AsciiField::Cell AsciiField::sample(const QString &scene, double x, double y, double aspect, double t) {
    if (scene == "moon")
        return moon(x, y, aspect, t);
    if (scene == "vortex")
        return vortex(x, y, aspect, t);
    if (scene == "rain")
        return rain(x, y, aspect, t);
    if (scene == "waves")
        return waves(x, y, aspect, t);
    return {};
}

void AsciiField::setScene(const QString &scene) {
    if (scene == m_scene)
        return;
    m_scene = scene;
    emit sceneChanged();
    update();
}

void AsciiField::setRunning(bool running) {
    if (running == m_running)
        return;
    m_running = running;
    if (running) {
        // Carry on from where the picture stopped rather than jumping.
        m_base = m_seconds;
        m_clock.restart();
        m_tick.start();
    } else {
        m_tick.stop();
    }
    emit runningChanged();
}

void AsciiField::setBackground(const QColor &color) {
    if (color == m_background)
        return;
    m_background = color;
    emit colorsChanged();
    update();
}

void AsciiField::setInk(const QColor &color) {
    if (color == m_ink)
        return;
    m_ink = color;
    emit colorsChanged();
    update();
}

void AsciiField::setHighlight(const QColor &color) {
    if (color == m_highlight)
        return;
    m_highlight = color;
    emit colorsChanged();
    update();
}

void AsciiField::geometryChange(const QRectF &next, const QRectF &previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size())
        update();
}

void AsciiField::renderFrame(const QSize &pixels, qreal ratio) {
    if (m_image.size() != pixels)
        m_image = QImage(pixels, QImage::Format_RGB32);
    const QRgb back = m_background.rgb();
    m_image.fill(back);

    const Atlas &atlas = atlasFor(ratio);
    const int columns = (pixels.width() + atlas.width - 1) / atlas.width;
    const int rows = (pixels.height() + atlas.height - 1) / atlas.height;
    const double aspect = double(pixels.width()) / pixels.height();
    // Seen from a point inside each cell, so the picture is the same whatever
    // the cell size is.
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const double x = (column + 0.5) * atlas.width / pixels.height();
            const double y = (row + 0.5) * atlas.height / pixels.height();
            const Cell cell = sample(m_scene, x, y, aspect, m_seconds);
            if (cell.glyph <= ' ' || cell.level <= 0.02f)
                continue;
            const QByteArray &mask = atlas.masks[uchar(cell.glyph)];
            if (mask.isEmpty())
                continue;
            // Dim cells are the accent faded into the background; the bright
            // ones lean toward the text color, like light does.
            const double level = cell.level;
            QColor ink = QColor::fromRgb(mix(m_background, m_ink, 0.4 + 0.6 * level));
            ink = QColor::fromRgb(mix(ink, m_highlight, ::smooth(0.8, 1.0, level) * 0.2));
            const int ir = ink.red(), ig = ink.green(), ib = ink.blue();
            const int br = qRed(back), bg = qGreen(back), bb = qBlue(back);
            const int top = row * atlas.height, left = column * atlas.width;
            const int lines = std::min(atlas.height, pixels.height() - top);
            const int across = std::min(atlas.width, pixels.width() - left);
            for (int line = 0; line < lines; ++line) {
                auto *out = reinterpret_cast<QRgb *>(m_image.scanLine(top + line)) + left;
                const uchar *in = reinterpret_cast<const uchar *>(mask.constData()) + line * atlas.width;
                for (int i = 0; i < across; ++i) {
                    const int a = in[i];
                    if (a)
                        out[i] = qRgb(br + (((ir - br) * a) >> 8), bg + (((ig - bg) * a) >> 8), bb + (((ib - bb) * a) >> 8));
                }
            }
        }
    }
}

QSGNode *AsciiField::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (width() <= 0 || height() <= 0 || !window()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Nearest);
    }
    const qreal ratio = window()->effectiveDevicePixelRatio();
    renderFrame(QSize(int(std::ceil(width() * ratio)), int(std::ceil(height() * ratio))), ratio);
    node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureIsOpaque));
    node->setRect(boundingRect());
    return node;
}
