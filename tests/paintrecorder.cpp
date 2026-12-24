#include "paintrecorder.h"

#include <QPaintEngine>
#include <QTextItem>

namespace {

class Engine : public QPaintEngine
{
public:
    explicit Engine(PaintRecorder &recorder) : QPaintEngine(AllFeatures), m_recorder(recorder) {}

    bool begin(QPaintDevice *) override { return true; }
    bool end() override { return true; }
    void updateState(const QPaintEngineState &) override {}
    Type type() const override { return User; }
    void drawPixmap(const QRectF &r, const QPixmap &, const QRectF &) override { m_recorder.drawing.images << map(r); }
    void drawImage(const QRectF &r, const QImage &, const QRectF &, Qt::ImageConversionFlags) override { m_recorder.drawing.images << map(r); }
    void drawPolygon(const QPointF *, int, PolygonDrawMode) override {}
    void drawPath(const QPainterPath &) override {}
    void drawTextItem(const QPointF &p, const QTextItem &item) override
    {
        m_recorder.drawing.texts << PaintRecorder::Text{item.text(), map({p.x(), p.y() - item.ascent(), item.width(), item.ascent() + item.descent()})};
    }

private:
    QRectF map(const QRectF &r) const { return state->transform().mapRect(r); }

    PaintRecorder &m_recorder;
};

} // namespace

PaintRecorder::PaintRecorder() : m_engine(std::make_unique<Engine>(*this)) {}

PaintRecorder::~PaintRecorder() = default;

QPaintEngine *PaintRecorder::paintEngine() const
{
    return m_engine.get();
}

QStringList PaintRecorder::Drawing::words() const
{
    QStringList all;
    for (const auto &t : texts)
        all << t.text;
    return all;
}

int PaintRecorder::metric(PaintDeviceMetric which) const
{
    switch (which) {
    case PdmWidth:
    case PdmHeight:
        return 20'000;
    case PdmDpiX:
    case PdmDpiY:
    case PdmPhysicalDpiX:
    case PdmPhysicalDpiY:
        return 203;
    case PdmDevicePixelRatio:
        return 1;
    case PdmDevicePixelRatioScaled:
        return int(devicePixelRatioFScale());
    default:
        return QPaintDevice::metric(which);
    }
}
