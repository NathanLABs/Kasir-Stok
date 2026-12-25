#pragma once

#include "core/money.h"
#include "core/paymethod.h"

#include <QWidget>

#include <array>

namespace ks {

class MethodBar : public QWidget
{
public:
    explicit MethodBar(QWidget *parent = nullptr);

    static QColor colorOf(PayMethod method);
    void setAmounts(const std::array<Rupiah, 4> &amounts);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    std::array<Rupiah, 4> m_amounts{};
};

} // namespace ks
