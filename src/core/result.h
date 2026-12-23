#pragma once

#include "core/errors.h"

#include <optional>
#include <utility>
#include <variant>

namespace ks {

// Hasil yang berisi nilai atau kesalahan. Tidak boleh diabaikan pemanggilnya.
template <class T>
class [[nodiscard]] Result
{
public:
    Result(T value) : m_state(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : m_state(std::in_place_index<1>, std::move(error)) {}
    Result(ErrorCode code, QStringList args = {}, QString detail = {})
        : m_state(std::in_place_index<1>, Error{code, std::move(args), std::move(detail)})
    {
    }

    bool ok() const { return m_state.index() == 0; }
    const T &value() const { return std::get<0>(m_state); }
    T take() { return std::move(std::get<0>(m_state)); }
    const Error &error() const { return std::get<1>(m_state); }

private:
    std::variant<T, Error> m_state;
};

template <>
class [[nodiscard]] Result<void>
{
public:
    Result() = default;
    Result(Error error) : m_error(std::move(error)) {}
    Result(ErrorCode code, QStringList args = {}, QString detail = {})
        : m_error(Error{code, std::move(args), std::move(detail)})
    {
    }

    bool ok() const { return !m_error.has_value(); }
    const Error &error() const { return *m_error; }

private:
    std::optional<Error> m_error;
};

} // namespace ks
