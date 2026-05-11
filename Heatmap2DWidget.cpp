#include "Heatmap2DWidget.h"

#include <QPainter>
#include <QResizeEvent>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

Heatmap2DWidget::Heatmap2DWidget(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(360, 360);
    setAttribute(Qt::WA_OpaquePaintEvent);
    m_values.fill(0.0f, m_rows * m_cols);
    rebuildColorTable();
}

void Heatmap2DWidget::setFrame(const QVector<float> &values, int rows, int cols)
{
    if (rows <= 0 || cols <= 0 || values.size() != rows * cols) {
        return;
    }

    m_rows = rows;
    m_cols = cols;
    m_values = values;
    m_dirty = true;
    update();
}

void Heatmap2DWidget::clearFrame()
{
    m_values.fill(0.0f, m_rows * m_cols);
    m_dirty = true;
    update();
}

void Heatmap2DWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_dirty = true;
}

void Heatmap2DWidget::rebuildColorTable()
{
    m_colorTable.resize(256);

    const QVector<QColor> bands = {
        QColor(255, 255, 255),
        QColor(229, 249, 255),
        QColor(139, 232, 245),
        QColor(83, 207, 185),
        QColor(86, 216, 112),
        QColor(200, 231, 69),
        QColor(255, 211, 72),
        QColor(247, 140, 55),
        QColor(218, 57, 46)
    };

    for (int alpha = 0; alpha < m_colorTable.size(); ++alpha) {
        const float pos = float(alpha) / 255.0f * float(bands.size() - 1);
        const int left = qBound(0, int(std::floor(pos)), bands.size() - 1);
        const int right = qBound(0, left + 1, bands.size() - 1);
        const float t = pos - float(left);
        const QColor a = bands.at(left);
        const QColor b = bands.at(right);
        const QColor color(
            int(a.red() + (b.red() - a.red()) * t),
            int(a.green() + (b.green() - a.green()) * t),
            int(a.blue() + (b.blue() - a.blue()) * t));
        m_colorTable[alpha] = qRgb(color.red(), color.green(), color.blue());
    }
}

void Heatmap2DWidget::renderHeatmap()
{
    if (!m_dirty) {
        return;
    }

    const int side = qMin(width(), height());
    const QSize imageSize(side, side);
    if (imageSize.isEmpty() || m_values.size() != m_rows * m_cols) {
        m_heatmapImage = QImage();
        m_dirty = false;
        return;
    }

    QImage alphaImage(imageSize, QImage::Format_ARGB32_Premultiplied);
    alphaImage.fill(Qt::transparent);

    const float cellW = float(imageSize.width()) / float(m_cols);
    const float cellH = float(imageSize.height()) / float(m_rows);
    const float radius = qMax(cellW, cellH) * 1.45f;

    QPainter alphaPainter(&alphaImage);
    alphaPainter.setRenderHint(QPainter::Antialiasing, true);
    alphaPainter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    alphaPainter.setPen(Qt::NoPen);

    for (int row = 0; row < m_rows; ++row) {
        for (int col = 0; col < m_cols; ++col) {
            const float value = m_values.at(row * m_cols + col);
            if (value <= m_noiseFloor) {
                continue;
            }

            float t = 0.0f;
            if (m_maxValue > m_minValue) {
                t = (value - m_minValue) / (m_maxValue - m_minValue);
            }
            t = qBound(0.0f, std::pow(qBound(0.0f, t, 1.0f), 0.65f), 1.0f);

            int alpha = qBound(0, int(t * 255.0f), 255);
            if (alpha <= 0) {
                continue;
            }

            const QPointF center((float(col) + 0.5f) * cellW,
                                 (float(row) + 0.5f) * cellH);
            QRadialGradient gradient(center, radius);
            gradient.setColorAt(0.0, QColor(0, 0, 0, alpha));
            gradient.setColorAt(1.0, QColor(0, 0, 0, 0));

            alphaPainter.setBrush(gradient);
            alphaPainter.drawEllipse(center, radius, radius);
        }
    }
    alphaPainter.end();

    m_heatmapImage = QImage(imageSize, QImage::Format_RGB32);
    m_heatmapImage.fill(Qt::white);

    for (int y = 0; y < imageSize.height(); ++y) {
        const QRgb *alphaLine = reinterpret_cast<const QRgb *>(alphaImage.constScanLine(y));
        QRgb *outLine = reinterpret_cast<QRgb *>(m_heatmapImage.scanLine(y));

        for (int x = 0; x < imageSize.width(); ++x) {
            const int alpha = qAlpha(alphaLine[x]);
            outLine[x] = m_colorTable.at(qBound(0, alpha, 255));
        }
    }

    m_dirty = false;
}

void Heatmap2DWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    renderHeatmap();

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(rect(), Qt::white);

    if (!m_heatmapImage.isNull()) {
        const QPoint topLeft((width() - m_heatmapImage.width()) / 2,
                             (height() - m_heatmapImage.height()) / 2);
        painter.drawImage(topLeft, m_heatmapImage);
    }
}
