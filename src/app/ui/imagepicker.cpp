#include "app/ui/imagepicker.h"

#include "app/images.h"
#include "app/ui/controls.h"
#include "app/ui/theme.h"
#include "core/errors.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QPainter>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr int kSide = 104;
}

ImagePicker::ImagePicker(const QString &title, QWidget *parent)
    : QWidget(parent),
      m_title(makeLabel(title, "caption", this)),
      m_preview(new QLabel(this)),
      m_error(makeLabel({}, "error", this)),
      m_choose(new Button({}, this)),
      m_remove(new Button({}, this, Button::Kind::Danger))
{
    m_preview->setFixedSize(kSide, kSide);
    m_preview->setAlignment(Qt::AlignCenter);
    m_error->setWordWrap(true);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addWidget(m_choose);
    buttons->addWidget(m_remove);
    buttons->addStretch();
    auto *side = new QVBoxLayout;
    side->setSpacing(6);
    side->addWidget(m_title);
    side->addLayout(buttons);
    side->addWidget(m_error);
    side->addStretch();
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addWidget(m_preview, 0, Qt::AlignTop);
    layout->addLayout(side, 1);
    connect(m_choose, &QPushButton::clicked, this, &ImagePicker::choose);
    connect(m_remove, &QPushButton::clicked, this, [this] {
        setImage({});
        emit changed();
    });
    retranslate();
    show({});
}

void ImagePicker::setTitle(const QString &title)
{
    m_title->setText(title);
}

void ImagePicker::retranslate()
{
    m_choose->setLabel(tr("Pilih gambar"));
    m_remove->setLabel(tr("Hapus gambar"));
    show(m_error->text());
}

void ImagePicker::setImage(const QByteArray &png)
{
    m_png = png;
    show({});
}

bool ImagePicker::load(const QString &file)
{
    const auto png = normalizedPng(file);
    if (png.isEmpty()) {
        show(errorText({ErrorCode::InvalidImage}));
        return false;
    }
    setImage(png);
    return true;
}

void ImagePicker::choose()
{
    const auto file = QFileDialog::getOpenFileName(this, m_title->text(), preparationDir(), tr("Gambar") + u" (*.png *.jpg *.jpeg)"_s);
    if (!file.isEmpty() && load(file))
        emit changed();
}

void ImagePicker::show(const QString &error)
{
    m_error->setText(error);
    m_error->setVisible(!error.isEmpty());
    m_remove->setVisible(!m_png.isEmpty());

    const qreal ratio = devicePixelRatioF();
    QPixmap canvas(QSize(kSide, kSide) * ratio);
    canvas.setDevicePixelRatio(ratio);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.setPen(QPen(theme::color(theme::Token::Border), 2, m_png.isEmpty() ? Qt::DashLine : Qt::SolidLine));
    p.setBrush(theme::color(theme::Token::White));
    p.drawRoundedRect(QRectF(1, 1, kSide - 2, kSide - 2), 14, 14);
    if (m_png.isEmpty()) {
        p.setPen(theme::color(theme::Token::Soft));
        p.setFont(theme::font(14, 500));
        p.drawText(QRect(8, 8, kSide - 16, kSide - 16), Qt::AlignCenter | Qt::TextWordWrap, tr("Belum diisi"));
    } else {
        const auto image = QImage::fromData(m_png, "PNG");
        const QSizeF size = QSizeF(image.size()).scaled(kSide - 16, kSide - 16, Qt::KeepAspectRatio);
        p.drawImage(QRectF(QPointF((kSide - size.width()) / 2, (kSide - size.height()) / 2), size), image);
    }
    p.end();
    m_preview->setPixmap(canvas);
}

} // namespace ks
