#pragma once

#include <QImage>
#include <QVector>
#include <QWidget>

class Heatmap2DWidget : public QWidget
{
    Q_OBJECT

public:
    explicit Heatmap2DWidget(QWidget *parent = nullptr);

    void setFrame(const QVector<float> &values, int rows = 40, int cols = 40);
    void clearFrame();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuildColorTable();
    void renderHeatmap();

    QVector<float> m_values;
    QVector<QRgb> m_colorTable;
    QImage m_heatmapImage;
    int m_rows = 40;
    int m_cols = 40;
    float m_minValue = 0.0f;
    float m_maxValue = 100.0f;
    float m_noiseFloor = 0.0f;
    bool m_dirty = true;
};
