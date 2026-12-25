#pragma once

#include <QPaintDevice>
#include <QRectF>
#include <QStringList>

#include <memory>

class PaintRecorder : public QPaintDevice
{
public:
    struct Text
    {
        QString text;
        QRectF box;
    };

    struct Drawing
    {
        QStringList words() const;
        QList<Text> texts;
        QList<QRectF> images;
    };

    PaintRecorder();
    ~PaintRecorder() override;

    QPaintEngine *paintEngine() const override;

    Drawing drawing;

protected:
    int metric(PaintDeviceMetric which) const override;

private:
    std::unique_ptr<QPaintEngine> m_engine;
};
