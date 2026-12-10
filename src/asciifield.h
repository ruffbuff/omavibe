#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QQuickItem>
#include <QTimer>

// An animated picture drawn in text characters, rendered here rather than
// played from a video: it is made for the window's size and the theme's
// colors, so every glyph is crisp and nothing is recoloured after the fact.
// The picture is a small function of position and time per character cell,
// drawn into one image a few times a second, and only while `running`.
class AsciiField : public QQuickItem {
    Q_OBJECT
    // "moon", "vortex", "rain" or "waves"; anything else draws nothing.
    Q_PROPERTY(QString scene READ scene WRITE setScene NOTIFY sceneChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY colorsChanged)
    Q_PROPERTY(QColor ink READ ink WRITE setInk NOTIFY colorsChanged)
    Q_PROPERTY(QColor highlight READ highlight WRITE setHighlight NOTIFY colorsChanged)

public:
    explicit AsciiField(QQuickItem *parent = nullptr);

    QString scene() const { return m_scene; }
    bool running() const { return m_running; }
    QColor background() const { return m_background; }
    QColor ink() const { return m_ink; }
    QColor highlight() const { return m_highlight; }
    void setScene(const QString &scene);
    void setRunning(bool running);
    void setBackground(const QColor &color);
    void setInk(const QColor &color);
    void setHighlight(const QColor &color);

    // The character and brightness (0 to 1) of one cell: `x` runs from 0 to
    // the window's aspect ratio and `y` from 0 to 1, `t` is in seconds. Public
    // so the tests can check the pictures without a window.
    struct Cell {
        char glyph = ' ';
        float level = 0;
    };
    static Cell sample(const QString &scene, double x, double y, double aspect, double t);

    static void registerType();

signals:
    void sceneChanged();
    void runningChanged();
    void colorsChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &next, const QRectF &previous) override;

private:
    void renderFrame(const QSize &pixels, qreal ratio);

    QString m_scene;
    bool m_running = false;
    QColor m_background = Qt::black;
    QColor m_ink = Qt::white;
    QColor m_highlight = Qt::white;
    QTimer m_tick;
    QElapsedTimer m_clock;
    double m_seconds = 0;
    double m_base = 0;
    QImage m_image;
};
