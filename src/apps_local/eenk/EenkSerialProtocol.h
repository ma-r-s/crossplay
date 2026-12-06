#pragma once

// Freestanding implementation of the EENK USB serial file transfer protocol v2.
// Compatible with eenky, the eenk website Device Manager, deeplinks, and
// Showcase one-click installs.
//
// Zero Arduino / HalStorage / ESP32 dependencies so the entire protocol
// (sync greeting, LIST, MKDIR, UPLOAD with per-chunk CRC retry + atomic
// finalize, DOWNLOAD, DELETE, INFO, ABORT, DISCONNECT, USB unplug) is
// unit-tested directly in host-tests/eenk/.

#include <cstddef>
#include <cstdint>
#include <functional>

namespace eenkserial {

class ISerialTransport {
 public:
  virtual ~ISerialTransport() = default;
  virtual int available() = 0;
  virtual int readByte() = 0;
  virtual size_t readBytes(uint8_t* buf, size_t len) = 0;
  virtual size_t writeBytes(const uint8_t* buf, size_t len) = 0;
  virtual void flush() = 0;
  virtual void ensureTxDrained() {}
  virtual uint32_t nowMs() = 0;
  virtual void sleepMs(uint32_t ms) = 0;
  virtual bool isConnected() { return true; }
  virtual void onEnterSession() {}
  virtual void onExitSession() {}
  virtual size_t maxUploadChunk() const { return 2048; }
};

class ISerialFs {
 public:
  virtual ~ISerialFs() = default;
  virtual bool exists(const char* path) = 0;
  virtual bool isDirectory(const char* path) = 0;
  virtual bool listDirectory(const char* path,
                             const std::function<void(const char* baseName, bool isDir, uint32_t size)>& cb) = 0;
  virtual bool makeDirectory(const char* path) = 0;
  virtual bool removeFile(const char* path) = 0;
  virtual bool removeDirRecursive(const char* path) = 0;
  virtual bool renameFile(const char* oldPath, const char* newPath) = 0;
  virtual bool fileSize(const char* path, uint32_t& outSize) = 0;
  virtual void getSpace(uint64_t& total, uint64_t& used, uint64_t& freeBytes) = 0;

  virtual bool openWrite(const char* path) = 0;
  virtual bool writeChunk(const uint8_t* data, size_t len) = 0;
  virtual void closeWrite(bool flush) = 0;

  virtual bool openRead(const char* path, uint32_t& outSize) = 0;
  virtual size_t readChunk(uint8_t* data, size_t len) = 0;
  virtual void closeRead() = 0;
};

// Incremental IEEE 802.3 CRC-32 matching ESP-IDF crc32_le(prevCrc, data, len).
uint32_t crc32Update(uint32_t prevCrc, const uint8_t* data, size_t len);

class SerialProtocolServer {
 public:
  static constexpr const char* kProtocolVersion = "2";
  static constexpr const char* kSyncMagic = "EENK_SYNC";
  static constexpr const char* kFirmwareTag = "crossplay-eenk";
  static constexpr const char* kCapabilities = "host=crossplay fonts=ttf";
  static constexpr size_t kMaxUploadChunk = 2048;
  static constexpr size_t kDownloadChunk = 4096;
  static constexpr size_t kSdWriteBufSize = 4096;
  static constexpr uint32_t kCmdTimeoutMs = 10000;
  static constexpr uint32_t kUnplugTimeoutMs = 1500;

  SerialProtocolServer(ISerialTransport& transport, ISerialFs& fs);

  // Non-blocking poll. Returns true if an EENK_SYNC session ran and ended.
  // Replies with `OK EENK ...` BEFORE calling onConnect() so fast-timeout
  // clients complete the handshake even if onConnect() triggers an e-ink paint.
  bool poll(const std::function<void()>& onConnect = nullptr);

 private:
  void sendGreeting();
  void runCommandLoop();
  void handleList(const char* path);
  void handleDelete(const char* path);
  void handleUpload(const char* path, uint32_t totalSize);
  void handleDownload(const char* path);
  void handleMkdir(const char* path);
  void handleInfo();

  bool readLine(char* buf, size_t maxLen, uint32_t timeoutMs);
  bool readExact(uint8_t* buf, size_t len, uint32_t timeoutMs);
  void drainInput();
  void sendLine(const char* fmt, ...);
  void sendError(const char* code, const char* detail = nullptr);

  ISerialTransport& transport_;
  ISerialFs& fs_;
};

}  // namespace eenkserial
