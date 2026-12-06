#pragma once

#include <functional>

namespace eenkserial {

// Hardware-backed EENK v2 USB serial file server over CrossPlay's logSerial
// and HalStorage. Active only while EenkActivity is on the Library screen.
// No-op on SIMULATOR builds (protocol behavior is covered by host-tests/eenk/).
class EenkSerialServer {
 public:
  // Non-blocking poll called from EenkActivity::loop().
  // Returns true if a client connected, ran a session, and disconnected.
  bool poll(const std::function<void()>& onConnect = nullptr);
};

}  // namespace eenkserial
