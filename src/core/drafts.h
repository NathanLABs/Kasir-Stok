#pragma once

#include "core/sales.h"

namespace ks {

struct HeldCart
{
    Cart cart;
    QDateTime at;
};

// Keranjang yang belum dibayar. Yang aktif disimpan setiap kali berubah, jadi muncul lagi setelah mati lampu.
class DraftService
{
public:
    DraftService(Database &db, const Clock &clock) : m_db(db), m_clock(clock) {}

    Result<void> saveActive(const Cart &cart); // keranjang kosong berarti tidak ada yang aktif
    std::optional<Cart> loadActive();
    Result<void> clearActive();

    Result<void> hold(const Cart &cart, const QString &label);
    QList<HeldCart> held(); // terbaru dulu
    // Jadikan keranjang yang ditahan sebagai yang aktif. Yang tadinya aktif bertukar menjadi ditahan.
    std::optional<Cart> resume(const QString &token);
    Result<void> discard(const QString &token);

private:
    Result<void> store(const Cart &cart, bool held);

    Database &m_db;
    const Clock &m_clock;
};

} // namespace ks
