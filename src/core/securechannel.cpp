#include "core/securechannel.h"

#include <cstring>
#include <limits>
#include <utility>

namespace nazar::core {

SecureChannel::SecureChannel(Bytes txKey, Bytes rxKey)
    : m_tx(std::move(txKey)), m_rx(std::move(rxKey))
{
}

SecureChannel::~SecureChannel()
{
    secureWipe(m_tx);
    secureWipe(m_rx);
}

SecureChannel::SecureChannel(SecureChannel&& other) noexcept
    : m_tx(std::move(other.m_tx)), m_rx(std::move(other.m_rx)),
      m_txCounter(other.m_txCounter), m_rxCounter(other.m_rxCounter), m_broken(other.m_broken)
{
    other.m_tx.clear();
    other.m_rx.clear();
}

SecureChannel& SecureChannel::operator=(SecureChannel&& other) noexcept
{
    if (this != &other) {
        secureWipe(m_tx);
        secureWipe(m_rx);
        m_tx = std::move(other.m_tx);
        m_rx = std::move(other.m_rx);
        m_txCounter = other.m_txCounter;
        m_rxCounter = other.m_rxCounter;
        m_broken = other.m_broken;
        other.m_tx.clear();
        other.m_rx.clear();
    }
    return *this;
}

void SecureChannel::makeNonce(uint64_t counter, uint8_t nonce[kAeadNonceLen])
{
    std::memset(nonce, 0, kAeadNonceLen);
    for (int i = 0; i < 8; ++i)
        nonce[4 + i] = static_cast<uint8_t>(counter >> (8 * i));
}

bool SecureChannel::seal(const uint8_t* data, size_t len, Bytes& out)
{
    if (!valid() || m_broken || m_txCounter == std::numeric_limits<uint64_t>::max())
        return false;
    uint8_t nonce[kAeadNonceLen];
    makeNonce(m_txCounter, nonce);
    if (!aeadSeal(m_tx, nonce, data, len, out))
        return false;
    ++m_txCounter;
    return true;
}

bool SecureChannel::open(const uint8_t* data, size_t len, Bytes& out)
{
    if (!valid() || m_broken || m_rxCounter == std::numeric_limits<uint64_t>::max())
        return false;
    uint8_t nonce[kAeadNonceLen];
    makeNonce(m_rxCounter, nonce);
    if (!aeadOpen(m_rx, nonce, data, len, out)) {
        m_broken = true; // bitta soxta paketdan keyin kanal yopiladi
        return false;
    }
    ++m_rxCounter;
    return true;
}

} // namespace nazar::core
