#include "app/screens/cartpanel.h"

#include "app/ui/controls.h"
#include "app/ui/theme.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

// Satu baris keranjang: nama, tombol kurang dan tambah, dan jumlah harganya.
class CartRow : public QWidget
{
    Q_OBJECT
public:
    CartRow(int index, CartPanel *panel) : QWidget(panel), m_name(makeLabel({}, nullptr, this)), m_note(makeLabel({}, "note", this)),
          m_minus(new Button(QString(QChar(0x2212)), this, Button::Kind::Step)), m_qty(new Button({}, this, Button::Kind::Number)),
          m_plus(new Button(u"+"_s, this, Button::Kind::Step)), m_amount(makeLabel({}, nullptr, this)), m_box(new QWidget(this))
    {
        m_name->setFont(theme::font(15, 600));
        m_name->setStyleSheet(u"font-weight: 600"_s);
        for (auto *label : {m_name, m_note}) { // yang panjang mengalah, supaya jumlah harganya selalu terlihat
            label->setWordWrap(true);
            label->setMinimumWidth(1);
        }
        m_amount->setFont(theme::numberFont(15, 700));
        m_amount->setStyleSheet(u"font-weight: 700"_s);
        m_amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_amount->setMinimumWidth(82);
        m_amount->setObjectName(u"cart.amount.%1"_s.arg(index));
        m_minus->setObjectName(u"cart.minus.%1"_s.arg(index));
        m_qty->setObjectName(u"cart.qty.%1"_s.arg(index));
        m_plus->setObjectName(u"cart.plus.%1"_s.arg(index));
        m_minus->setFixedWidth(38);
        m_plus->setFixedWidth(38);
        m_qty->setMinimumWidth(36);

        auto *box = new QHBoxLayout(m_box);
        box->setContentsMargins(0, 0, 0, 0);
        box->setSpacing(0);
        for (auto *b : {m_minus, m_qty, m_plus})
            box->addWidget(b);
        auto *texts = new QVBoxLayout;
        texts->setSpacing(0);
        texts->addWidget(m_name);
        texts->addWidget(m_note);
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(8, 5, 8, 5);
        layout->setSpacing(12);
        layout->addLayout(texts, 1);
        layout->addWidget(m_box, 0, Qt::AlignVCenter); // tidak ikut meninggi kalau namanya beberapa baris
        layout->addWidget(m_amount);

        connect(m_minus, &QPushButton::clicked, panel, [=] { emit panel->stepped(index, -1); });
        connect(m_plus, &QPushButton::clicked, panel, [=] { emit panel->stepped(index, 1); });
        connect(m_qty, &QPushButton::clicked, panel, [=] { emit panel->qtyRequested(index); });
    }

    void set(const PricedLine &line, bool highlighted)
    {
        m_highlighted = highlighted;
        m_name->setText(line.itemName);
        QString note = tr("%1 per %2").arg(formatRupiah(line.unitPrice), line.unitName);
        const bool wrong = !line.available || !line.enoughStock;
        if (!line.available)
            note = tr("Sudah diarsipkan, hapus dari keranjang");
        else if (!line.enoughStock)
            note = tr("Stok tinggal %1 %2").arg(formatQty(line.stockQty), line.baseUnitName);
        m_note->setText(note);
        m_note->setStyleSheet(wrong ? u"color: %1; font-weight: 600"_s.arg(theme::color(Token::Red).name()) : QString());
        m_qty->setLabel(formatQty(line.line.qty));
        m_qty->setAccessibleName(tr("Banyaknya %1: %2, ubah").arg(line.itemName, formatQty(line.line.qty)));
        m_minus->setAccessibleName(tr("Kurangi %1").arg(line.itemName));
        m_plus->setAccessibleName(tr("Tambah %1").arg(line.itemName));
        m_amount->setText(formatRupiah(line.amount));
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        if (m_highlighted) {
            p.setBrush(theme::color(Token::Selected));
            p.drawRoundedRect(rect().adjusted(0, 0, 0, -1), 12, 12);
        } else {
            p.fillRect(8, height() - 1, width() - 16, 1, theme::color(Token::Line));
        }
        p.setBrush(theme::color(m_highlighted ? Token::White : Token::Background));
        p.drawRoundedRect(m_box->geometry(), 11, 11);
    }

private:
    QLabel *m_name;
    QLabel *m_note;
    Button *m_minus;
    Button *m_qty;
    Button *m_plus;
    QLabel *m_amount;
    QWidget *m_box;
    bool m_highlighted = false;
};

CartPanel::CartPanel(QWidget *parent)
    : QFrame(parent), m_title(makeLabel({}, "title", this)), m_hold(new Button({}, this)), m_heldButton(new Button({}, this)),
      m_list(new QWidget), m_listLayout(new QVBoxLayout(m_list)), m_scroll(makeScroll(m_list, this)), m_empty(new QWidget(this)),
      m_emptyTitle(makeLabel({}, nullptr, m_empty)), m_emptyText(makeLabel({}, "soft", m_empty)), m_discountRow(new QWidget(this)),
      m_discount(new Button({}, m_discountRow)), m_discountValue(makeLabel({}, "strong", m_discountRow)),
      m_totalLabel(makeLabel({}, "strong", this)), m_total(new FitLabel(44, 800, this)), m_pay(new Button({}, this, Button::Kind::Go))
{
    setProperty("panel", "sheet");
    m_hold->setObjectName(u"cart.hold"_s);
    m_hold->setKeyHint(u"F6"_s);
    m_heldButton->setObjectName(u"cart.held"_s);
    m_scroll->setObjectName(u"cart.rows"_s);
    m_discount->setObjectName(u"cart.discount"_s);
    m_discount->setKeyHint(u"F4"_s);
    m_total->setObjectName(u"cart.total"_s);
    m_total->setAlignment(Qt::AlignRight | Qt::AlignBottom);
    m_pay->setObjectName(u"cart.pay"_s);
    m_pay->setKeyHint(u"F12"_s);

    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    head->addWidget(m_title);
    head->addStretch();
    head->addWidget(m_hold);
    head->addWidget(m_heldButton);

    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(0);
    m_listLayout->addStretch();

    m_emptyTitle->setStyleSheet(u"font-size: 18px; font-weight: 700"_s);
    auto *empty = new QVBoxLayout(m_empty);
    empty->addStretch();
    for (auto *label : {m_emptyTitle, m_emptyText}) {
        label->setAlignment(Qt::AlignHCenter);
        label->setWordWrap(true);
        empty->addWidget(label);
    }
    empty->addStretch();

    auto *discount = new QHBoxLayout(m_discountRow);
    discount->setContentsMargins(0, 0, 0, 0);
    discount->addWidget(m_discount);
    discount->addStretch();
    discount->addWidget(m_discountValue);

    auto *total = new QHBoxLayout;
    total->addWidget(m_totalLabel, 0, Qt::AlignBottom);
    total->addWidget(m_total, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 18, 14, 20);
    layout->setSpacing(8);
    const auto inset = [&](QLayout *inner) {
        inner->setContentsMargins(8, 0, 8, 0);
        layout->addLayout(inner);
    };
    inset(head);
    layout->addWidget(m_scroll, 1);
    layout->addWidget(m_empty, 1);
    auto *discountHolder = new QHBoxLayout;
    discountHolder->addWidget(m_discountRow);
    inset(discountHolder);
    inset(total);
    auto *pay = new QHBoxLayout;
    pay->addWidget(m_pay);
    inset(pay);

    connect(m_hold, &QPushButton::clicked, this, &CartPanel::holdRequested);
    connect(m_heldButton, &QPushButton::clicked, this, &CartPanel::heldRequested);
    connect(m_discount, &QPushButton::clicked, this, &CartPanel::discountRequested);
    connect(m_pay, &QPushButton::clicked, this, &CartPanel::payRequested);
    retranslate();
}

void CartPanel::retranslate()
{
    m_title->setText(tr("Keranjang"));
    m_hold->setLabel(tr("Tahan"));
    m_emptyTitle->setText(tr("Keranjang masih kosong"));
    m_emptyText->setText(tr("Scan barcode atau klik barang di rak untuk mulai.") + u"\n\n"_s + tr("Tekan F1 untuk melihat pintasan."));
    m_discount->setLabel(tr("Diskon"));
    m_pay->setLabel(tr("Bayar"));
    show(m_cart, m_last, m_held);
}

void CartPanel::show(const PricedCart &cart, int last, int heldCount)
{
    m_cart = cart;
    m_last = last;
    m_held = heldCount;
    const bool empty = cart.lines.isEmpty();
    while (m_rows.size() > cart.lines.size())
        delete m_rows.takeLast();
    for (int i = 0; i < cart.lines.size(); ++i) {
        if (i == m_rows.size()) {
            m_rows << new CartRow(i, this);
            m_listLayout->insertWidget(i, m_rows.last());
            m_rows.last()->show();
        }
        m_rows[i]->set(cart.lines[i], i == last);
    }
    m_scroll->setVisible(!empty);
    m_empty->setVisible(empty);
    m_discountRow->setVisible(!empty);
    m_discountValue->setText(cart.discount > 0 ? formatRupiah(-cart.discount) : tr("Belum ada"));
    m_heldButton->setLabel(tr("Ditahan %1").arg(heldCount));
    m_totalLabel->setText(tr("Total, %1 barang").arg(cart.lines.size()));
    m_total->setText(formatRupiah(cart.total, true));
    m_hold->setEnabled(!empty);
    m_pay->setEnabled(!empty);
    if (last >= 0 && last < m_rows.size()) {
        m_listLayout->activate();
        m_list->adjustSize();
        m_scroll->ensureWidgetVisible(m_rows[last], 0, 4);
    }
}

} // namespace ks

#include "cartpanel.moc"
