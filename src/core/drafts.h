#pragma once

#include "core/sales.h"

namespace ks {

struct HeldCart
{
    Cart cart;
    QDateTime at;
};

// disimpan tiap berubah, jadi aman kalau mati lampu
class DraftService
{
public:
    DraftService(Database &db, const Clock &clock) : m_db(db), m_clock(clock) {}

    Result<void> saveActive(const Cart &cart);
    std::optional<Cart> loadActive();
    Result<void> clearActive();

    Result<void> hold(const Cart &cart, const QString &label);
    QList<HeldCart> held();
    std::optional<Cart> resume(const QString &token);
    Result<void> discard(const QString &token);

private:
    Result<void> store(const Cart &cart, bool held);

    Database &m_db;
    const Clock &m_clock;
};

} // namespace ks
