#include "EenkSerialServer.h"

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)

#include <Arduino.h>
#include <BoardConfig.h>
#include <HalStorage.h>
#include <Logging.h>
#include <SerialTransport.h>

#include <algorithm>
#include <cstring>

#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT && \
    !FREEINK_DEVICE_STICKY && defined(SOC_USB_SERIAL_JTAG_SUPPORTED) && SOC_USB_SERIAL_JTAG_SUPPORTED
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wvolatile"
#include "hal/usb_serial_jtag_ll.h"
#pragma GCC diagnostic pop
#define EENK_HAS_HWCDC_JTAG 1
#else
#define EENK_HAS_HWCDC_JTAG 0
#endif

#include "EenkSerialProtocol.h"

namespace eenkserial {

namespace {

constexpr const char* kTag = "EENKSER";
constexpr uint32_t kWriteStallTimeoutMs = 2000;

class EspSerialTransport final : public ISerialTransport {
 public:
  int available() override { return BoardConfig::serialTransport().available(); }
  int readByte() override { return BoardConfig::serialTransport().read(); }
  size_t readBytes(uint8_t* buf, const size_t len) override { return BoardConfig::serialTransport().read(buf, len); }

  size_t writeBytes(const uint8_t* buf, const size_t len) override {
    auto& tr = BoardConfig::serialTransport();
    size_t sent = 0;
    uint32_t stallStart = 0;

    // Pace writes off availableForWrite() and service TX via
    // BoardConfig::serviceSerialTx(), never HWCDC::flush() (which discards the
    // TX ring and flips connected=false on timeout; see DevSerialBridge.cpp).
    while (sent < len) {
      const int space = tr.availableForWrite();
      if (space > 0) {
        const size_t want = std::min(static_cast<size_t>(space), len - sent);
        const size_t n = tr.write(buf + sent, want);
        if (n > 0) {
          sent += n;
          stallStart = 0;
          BoardConfig::serviceSerialTx();
          continue;
        }
      } else if (!tr) {
        // After a 10 MHz SOF-watchdog flap HWCDC keeps connected=false until
        // a non-blocking write re-arms the TX interrupt (see Logging.cpp).
        const size_t want = std::min(static_cast<size_t>(64), len - sent);
        const size_t n = tr.write(buf + sent, want);
        if (n > 0) {
          sent += n;
          stallStart = 0;
          BoardConfig::serviceSerialTx();
          continue;
        }
      }

      BoardConfig::serviceSerialTx();
      if (stallStart == 0) {
        stallStart = millis();
      } else if (millis() - stallStart >= kWriteStallTimeoutMs) {
        break;
      }
      delay(2);
    }
    return sent;
  }

  void flush() override { BoardConfig::serviceSerialTx(); }

  void ensureTxDrained() override { BoardConfig::serviceSerialTx(); }

  uint32_t nowMs() override { return millis(); }
  void sleepMs(const uint32_t ms) override { delay(ms); }

  bool isConnected() override {
#if EENK_HAS_HWCDC_JTAG
    return HWCDC::isPlugged();
#else
    return true;
#endif
  }

  size_t maxUploadChunk() const override { return maxChunk_; }

  void onEnterSession() override {
    // Exit 10 MHz idle power-saving immediately so USB-Serial-JTAG does not
    // suffer SOF-watchdog flaps or slow transfers.
    prevCpuMhz_ = getCpuFrequencyMhz();
    if (prevCpuMhz_ > 0 && prevCpuMhz_ < 240) {
      setCpuFrequencyMhz(240);
    }
#if EENK_HAS_HWCDC_JTAG
    // CrossPlay starts HWCDC with Arduino's default 256-byte rx_queue, and the
    // HWCDC RX ISR silently drops bytes past 256. Mask RX briefly while growing
    // rx_queue to 4096 bytes so 2048-byte upload chunks fit with headroom.
    usb_serial_jtag_ll_disable_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_OUT_RECV_PKT);
    delay(1);
    if (logSerial.setRxBufferSize(4096) == 4096) {
      rxResized_ = true;
      maxChunk_ = 2048;
    } else {
      logSerial.setRxBufferSize(256);
      maxChunk_ = 192;
    }
    usb_serial_jtag_ll_ena_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_OUT_RECV_PKT);
#else
    // UART0 (Sticky) uses a 256-byte default RX ring; advertise a chunk size
    // that fits comfortably inside it with room for the CHUNK header line.
    maxChunk_ = 192;
#endif
#if EENK_HAS_HWCDC_JTAG && LOG_SERIAL_HAS_TX_TIMEOUT
    // Give host browser/Electron headroom during transfers without HWCDC
    // falsely declaring the USB link disconnected.
    logSerial.setTxTimeoutMs(1000);
#endif
  }

  void onExitSession() override {
#if EENK_HAS_HWCDC_JTAG && LOG_SERIAL_HAS_TX_TIMEOUT
    // Restore CrossPlay's load-bearing 1 ms CDC TX timeout (see src/main.cpp).
    logSerial.setTxTimeoutMs(1);
#endif
#if EENK_HAS_HWCDC_JTAG
    if (rxResized_) {
      usb_serial_jtag_ll_disable_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_OUT_RECV_PKT);
      delay(1);
      logSerial.setRxBufferSize(256);
      usb_serial_jtag_ll_ena_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_OUT_RECV_PKT);
      rxResized_ = false;
    }
#endif
    if (prevCpuMhz_ > 0 && prevCpuMhz_ < 240) {
      setCpuFrequencyMhz(prevCpuMhz_);
    }
    prevCpuMhz_ = 0;
    maxChunk_ = 192;
  }

 private:
  uint32_t prevCpuMhz_ = 0;
  size_t maxChunk_ = 192;
  bool rxResized_ = false;
};

class HalStorageFs final : public ISerialFs {
 public:
  bool exists(const char* path) override { return Storage.exists(path); }

  bool isDirectory(const char* path) override {
    HalFile f = Storage.open(path);
    const bool dir = f && f.isDirectory();
    if (f) f.close();
    return dir;
  }

  bool listDirectory(const char* path,
                     const std::function<void(const char* baseName, bool isDir, uint32_t size)>& cb) override {
    HalFile dir = Storage.open(path);
    if (!dir || !dir.isDirectory()) {
      if (dir) dir.close();
      return false;
    }

    char name[128];
    for (auto entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
      if (entry.getName(name, sizeof(name)) > 0) {
        const char* lastSlash = std::strrchr(name, '/');
        const char* baseName = lastSlash ? lastSlash + 1 : name;
        const bool isDir = entry.isDirectory();
        const uint32_t sz = isDir ? 0u : static_cast<uint32_t>(entry.fileSize());
        cb(baseName, isDir, sz);
      }
      entry.close();
    }
    dir.close();
    return true;
  }

  bool makeDirectory(const char* path) override { return Storage.ensureDirectoryExists(path); }
  bool removeFile(const char* path) override { return Storage.remove(path); }
  bool removeDirRecursive(const char* path) override { return Storage.removeDir(path); }
  bool renameFile(const char* oldPath, const char* newPath) override { return Storage.rename(oldPath, newPath); }

  bool fileSize(const char* path, uint32_t& outSize) override {
    HalFile f;
    if (!Storage.openFileForRead(kTag, path, f)) return false;
    outSize = static_cast<uint32_t>(f.fileSize());
    f.close();
    return true;
  }

  void getSpace(uint64_t& total, uint64_t& used, uint64_t& freeBytes) override {
    total = Storage.sdTotalBytes();
    used = 0;
    freeBytes = 0;
    if (Storage.freeBytes(freeBytes)) {
      used = (total > freeBytes) ? (total - freeBytes) : 0;
    } else if (Storage.sdUsedBytes(used)) {
      freeBytes = (total > used) ? (total - used) : 0;
    }
  }

  bool openWrite(const char* path) override {
    if (writeFile_) writeFile_.close();
    return Storage.openFileForWrite(kTag, path, writeFile_);
  }

  bool writeChunk(const uint8_t* data, const size_t len) override {
    if (!writeFile_) return false;
    return writeFile_.write(data, len) == len;
  }

  void closeWrite(const bool doFlush) override {
    if (writeFile_) {
      if (doFlush) writeFile_.flush();
      writeFile_.close();
    }
  }

  bool openRead(const char* path, uint32_t& outSize) override {
    if (readFile_) readFile_.close();
    if (!Storage.openFileForRead(kTag, path, readFile_)) return false;
    outSize = static_cast<uint32_t>(readFile_.fileSize());
    return true;
  }

  size_t readChunk(uint8_t* data, const size_t len) override {
    if (!readFile_) return 0;
    const int n = readFile_.read(data, len);
    return n > 0 ? static_cast<size_t>(n) : 0;
  }

  void closeRead() override {
    if (readFile_) readFile_.close();
  }

 private:
  HalFile writeFile_;
  HalFile readFile_;
};

}  // namespace

bool EenkSerialServer::poll(const std::function<void()>& onConnect) {
  if (BoardConfig::serialTransport().available() <= 0) {
    return false;
  }
  EspSerialTransport transport;
  HalStorageFs fs;
  SerialProtocolServer proto(transport, fs);
  return proto.poll(onConnect);
}

}  // namespace eenkserial

#else

namespace eenkserial {

bool EenkSerialServer::poll(const std::function<void()>&) { return false; }

}  // namespace eenkserial

#endif
