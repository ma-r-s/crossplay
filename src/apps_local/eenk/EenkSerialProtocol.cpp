#include "EenkSerialProtocol.h"

#include <algorithm>
#include <cctype>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

namespace eenkserial {

namespace {

bool equalsIgnoreCase(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
      return false;
    }
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

struct SessionGuard {
  ISerialTransport& t;
  explicit SessionGuard(ISerialTransport& transport) : t(transport) { t.onEnterSession(); }
  ~SessionGuard() { t.onExitSession(); }
};

}  // namespace

uint32_t crc32Update(const uint32_t prevCrc, const uint8_t* data, const size_t len) {
  uint32_t crc = ~prevCrc;
  if (data) {
    for (size_t i = 0; i < len; ++i) {
      crc ^= data[i];
      for (int bitIdx = 0; bitIdx < 8; ++bitIdx) {
        crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
      }
    }
  }
  return ~crc;
}

SerialProtocolServer::SerialProtocolServer(ISerialTransport& transport, ISerialFs& fs)
    : transport_(transport), fs_(fs) {}

void SerialProtocolServer::drainInput() {
  while (transport_.available() > 0) {
    if (transport_.readByte() < 0) break;
  }
}

void SerialProtocolServer::sendGreeting() {
  const size_t chunkCap = std::clamp(transport_.maxUploadChunk(), size_t(128), kMaxUploadChunk);
  sendLine("OK EENK %s %llu %s %u %s", kProtocolVersion, 0ULL, kFirmwareTag, static_cast<unsigned>(chunkCap),
           kCapabilities);
}

bool SerialProtocolServer::poll(const std::function<void()>& onConnect) {
  if (transport_.available() <= 0) {
    return false;
  }

  char buf[128];
  if (readLine(buf, sizeof(buf), 50)) {
    const size_t bufLen = std::strlen(buf);
    const size_t magicLen = std::strlen(kSyncMagic);
    const bool isSync = (bufLen >= magicLen && std::strcmp(buf + (bufLen - magicLen), kSyncMagic) == 0);
    if (isSync) {
      // Enter session BEFORE sending the greeting so TX timeout and CPU clock
      // are raised before a single byte hits HWCDC.
      SessionGuard guard(transport_);
      sendGreeting();
      if (onConnect) {
        onConnect();
      }
      runCommandLoop();
      return true;
    }
  }

  drainInput();
  return false;
}

void SerialProtocolServer::runCommandLoop() {
  char line[512];
  uint32_t unpluggedSince = 0;

  while (true) {
    if (transport_.available() <= 0) {
      transport_.ensureTxDrained();
      if (!transport_.isConnected()) {
        if (unpluggedSince == 0) {
          unpluggedSince = transport_.nowMs();
          if (unpluggedSince == 0) unpluggedSince = 1;
        } else if (transport_.nowMs() - unpluggedSince >= kUnplugTimeoutMs) {
          break;
        }
      } else {
        unpluggedSince = 0;
      }
      transport_.sleepMs(5);
      continue;
    }
    unpluggedSince = 0;

    if (!readLine(line, sizeof(line), kCmdTimeoutMs)) {
      continue;
    }

    if (line[0] == '\0') {
      continue;
    }

    char* space = std::strchr(line, ' ');
    const char* cmd = line;
    const char* args = nullptr;
    if (space) {
      *space = '\0';
      args = space + 1;
    }

    if (std::strcmp(cmd, "DISCONNECT") == 0) {
      sendLine("OK BYE");
      transport_.flush();
      break;
    } else if (std::strcmp(cmd, "LIST") == 0 && args) {
      handleList(args);
    } else if (std::strcmp(cmd, "DELETE") == 0 && args) {
      handleDelete(args);
    } else if (std::strcmp(cmd, "UPLOAD") == 0 && args) {
      const char* space2 = std::strrchr(args, ' ');
      if (space2 && space2 > args) {
        char path[256];
        size_t pathLen = static_cast<size_t>(space2 - args);
        if (pathLen >= sizeof(path)) pathLen = sizeof(path) - 1;
        std::memcpy(path, args, pathLen);
        path[pathLen] = '\0';
        const uint32_t size = static_cast<uint32_t>(std::strtoul(space2 + 1, nullptr, 10));
        handleUpload(path, size);
      } else {
        sendError("INVALID_CMD", "UPLOAD missing size");
      }
    } else if (std::strcmp(cmd, "DOWNLOAD") == 0 && args) {
      handleDownload(args);
    } else if (std::strcmp(cmd, "MKDIR") == 0 && args) {
      handleMkdir(args);
    } else if (std::strcmp(cmd, "INFO") == 0) {
      handleInfo();
    } else if (std::strcmp(cmd, "ABORT") == 0) {
      sendLine("OK ABORT");
    } else if (std::strcmp(cmd, kSyncMagic) == 0) {
      sendGreeting();
    } else {
      sendError("INVALID_CMD", cmd);
    }
  }
}

void SerialProtocolServer::handleList(const char* path) {
  if (!fs_.isDirectory(path)) {
    sendError("NOT_FOUND", path);
    return;
  }

  fs_.listDirectory(path, [this](const char* baseName, const bool isDir, const uint32_t size) {
    if (!baseName || baseName[0] == '\0' || baseName[0] == '.') return;
    if (equalsIgnoreCase(baseName, "System Volume Information")) return;
    sendLine("FILE %s %u %s", isDir ? "D" : "F", static_cast<unsigned>(isDir ? 0u : size), baseName);
  });
  sendLine("END");
}

void SerialProtocolServer::handleDelete(const char* path) {
  if (!path || path[0] == '\0' || std::strcmp(path, "/") == 0) {
    sendError("INVALID_CMD", "Cannot delete root");
    return;
  }
  if (!fs_.exists(path)) {
    sendLine("ERR_NOT_FOUND File does not exist");
    return;
  }

  const bool isDir = fs_.isDirectory(path);
  const bool ok = isDir ? fs_.removeDirRecursive(path) : fs_.removeFile(path);
  if (ok) {
    sendLine("OK DELETE");
  } else {
    sendError("IO_ERROR");
  }
}

void SerialProtocolServer::handleUpload(const char* path, const uint32_t totalSize) {
  char parentPath[256];
  std::strncpy(parentPath, path, sizeof(parentPath) - 1);
  parentPath[sizeof(parentPath) - 1] = '\0';
  char* lastSlash = std::strrchr(parentPath, '/');
  const bool hasParentDir = (lastSlash != nullptr && lastSlash != parentPath);
  if (hasParentDir) {
    *lastSlash = '\0';
    fs_.makeDirectory(parentPath);
  }

  uint64_t total = 0;
  uint64_t used = 0;
  uint64_t freeBytes = 0;
  fs_.getSpace(total, used, freeBytes);
  if (total > 0 && static_cast<uint64_t>(totalSize) > freeBytes) {
    sendLine("ERR_NOSPACE Not enough storage space");
    return;
  }

  char tmpPath[280];
  if (hasParentDir) {
    std::snprintf(tmpPath, sizeof(tmpPath), "%s/.eenk_upload.tmp", parentPath);
  } else {
    std::snprintf(tmpPath, sizeof(tmpPath), "/.eenk_upload.tmp");
  }
  if (fs_.exists(tmpPath)) {
    fs_.removeFile(tmpPath);
  }

  std::unique_ptr<uint8_t[]> chunkBuf(new (std::nothrow) uint8_t[kMaxUploadChunk]);
  std::unique_ptr<uint8_t[]> writeBuf(new (std::nothrow) uint8_t[kSdWriteBufSize]);
  if (!chunkBuf || !writeBuf) {
    sendError("OOM", "Failed to allocate upload buffers");
    return;
  }

  if (!fs_.openWrite(tmpPath)) {
    sendError("IO_ERROR", "Failed to open temp file for write");
    return;
  }

  auto abortTempFile = [&]() {
    fs_.closeWrite(false);
    fs_.removeFile(tmpPath);
  };

  size_t writeBufUsed = 0;
  auto flushWriteBuf = [&]() -> bool {
    if (writeBufUsed == 0) return true;
    if (!fs_.writeChunk(writeBuf.get(), writeBufUsed)) return false;
    writeBufUsed = 0;
    return true;
  };

  sendLine("OK READY");

  uint32_t bytesReceivedTotal = 0;
  uint32_t runningCrc = 0;
  char line[96];

  while (bytesReceivedTotal < totalSize) {
    if (!readLine(line, sizeof(line), kCmdTimeoutMs)) {
      sendError("TIMEOUT", "Waiting for CHUNK line");
      abortTempFile();
      return;
    }

    if (line[0] == '\0') continue;

    if (std::strcmp(line, "ABORT") == 0) {
      abortTempFile();
      sendLine("OK ABORT");
      return;
    }

    uint32_t chunkSize = 0;
    uint32_t expectedChunkCrc = 0;
    const int parsed = std::sscanf(line, "CHUNK %" SCNu32 " %" SCNx32, &chunkSize, &expectedChunkCrc);
    if (parsed < 1) {
      sendError("INVALID_CMD", "Expected CHUNK <size>");
      abortTempFile();
      return;
    }

    if (chunkSize == 0 || chunkSize > kMaxUploadChunk || chunkSize > (totalSize - bytesReceivedTotal)) {
      sendError("INVALID_CMD", "Invalid chunk size");
      abortTempFile();
      return;
    }

    if (!readExact(chunkBuf.get(), chunkSize, kCmdTimeoutMs)) {
      sendError("TIMEOUT", "Chunk read incomplete");
      abortTempFile();
      return;
    }

    if (parsed >= 2) {
      const uint32_t actualChunkCrc = crc32Update(0, chunkBuf.get(), chunkSize);
      if (actualChunkCrc != expectedChunkCrc) {
        sendLine("ERR CHUNK_CRC %08" PRIx32 " %08" PRIx32, expectedChunkCrc, actualChunkCrc);
        continue;
      }
    }

    size_t offset = 0;
    while (offset < chunkSize) {
      const size_t space = kSdWriteBufSize - writeBufUsed;
      const size_t toCopy = std::min(space, static_cast<size_t>(chunkSize) - offset);
      std::memcpy(writeBuf.get() + writeBufUsed, chunkBuf.get() + offset, toCopy);
      writeBufUsed += toCopy;
      offset += toCopy;
      if (writeBufUsed == kSdWriteBufSize) {
        if (!flushWriteBuf()) {
          sendError("IO_ERROR", "Disk write failed");
          abortTempFile();
          return;
        }
      }
    }

    runningCrc = crc32Update(runningCrc, chunkBuf.get(), chunkSize);
    bytesReceivedTotal += chunkSize;
    sendLine("OK CHUNK %" PRIu32, bytesReceivedTotal);
  }

  if (!flushWriteBuf()) {
    sendError("IO_ERROR", "Disk write failed on flush");
    abortTempFile();
    return;
  }

  bool gotEndLine = false;
  while (readLine(line, sizeof(line), kCmdTimeoutMs)) {
    if (line[0] == '\0') continue;
    gotEndLine = true;
    break;
  }
  if (!gotEndLine) {
    sendError("TIMEOUT", "Waiting for END");
    abortTempFile();
    return;
  }
  if (std::strcmp(line, "ABORT") == 0) {
    abortTempFile();
    sendLine("OK ABORT");
    return;
  }

  uint32_t expectedCrc = 0;
  if (std::sscanf(line, "END %" SCNx32, &expectedCrc) != 1) {
    sendError("INVALID_CMD", "Expected END <crc_hex>");
    abortTempFile();
    return;
  }

  fs_.closeWrite(true);

  if (runningCrc != expectedCrc) {
    fs_.removeFile(tmpPath);
    sendLine("ERR CRC_MISMATCH %08" PRIx32 " %08" PRIx32, expectedCrc, runningCrc);
    return;
  }

  uint32_t actualSize = 0;
  if (!fs_.fileSize(tmpPath, actualSize) || actualSize != totalSize) {
    fs_.removeFile(tmpPath);
    sendError("IO_ERROR", "Written file size mismatch");
    return;
  }

  if (fs_.exists(path)) {
    if (!fs_.removeFile(path)) {
      fs_.removeFile(tmpPath);
      sendError("IO_ERROR", "Failed to replace existing file");
      return;
    }
  }
  if (!fs_.renameFile(tmpPath, path)) {
    fs_.removeFile(tmpPath);
    sendError("IO_ERROR", "Failed to finalize uploaded file");
    return;
  }

  sendLine("OK UPLOAD %08" PRIx32, runningCrc);
}

void SerialProtocolServer::handleDownload(const char* path) {
  if (!fs_.exists(path)) {
    sendError("NOT_FOUND", path);
    return;
  }
  if (fs_.isDirectory(path)) {
    sendError("IO_ERROR", "Path is a directory");
    return;
  }

  uint32_t totalSize = 0;
  if (!fs_.openRead(path, totalSize)) {
    sendError("NOT_FOUND", path);
    return;
  }

  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[kDownloadChunk]);
  if (!buf) {
    fs_.closeRead();
    sendError("OOM", "Failed to allocate download buffer");
    return;
  }

  sendLine("OK DOWNLOAD %" PRIu32, totalSize);

  uint32_t bytesSentTotal = 0;
  uint32_t runningCrc = 0;

  while (bytesSentTotal < totalSize) {
    const uint32_t chunkSize = std::min(static_cast<uint32_t>(kDownloadChunk), totalSize - bytesSentTotal);
    const size_t readCount = fs_.readChunk(buf.get(), chunkSize);
    if (readCount != chunkSize) {
      fs_.closeRead();
      sendError("IO_ERROR", "File read failed");
      return;
    }

    sendLine("CHUNK %" PRIu32, chunkSize);
    size_t sent = 0;
    while (sent < chunkSize) {
      const size_t n = transport_.writeBytes(buf.get() + sent, chunkSize - sent);
      if (n == 0) {
        fs_.closeRead();
        return;
      }
      sent += n;
    }
    transport_.ensureTxDrained();

    runningCrc = crc32Update(runningCrc, buf.get(), chunkSize);
    bytesSentTotal += chunkSize;
    transport_.sleepMs(1);
  }

  fs_.closeRead();
  sendLine("END %08" PRIx32, runningCrc);
}

void SerialProtocolServer::handleMkdir(const char* path) {
  if (fs_.makeDirectory(path)) {
    sendLine("OK MKDIR");
  } else {
    sendError("IO_ERROR", "Mkdir failed");
  }
}

void SerialProtocolServer::handleInfo() {
  uint64_t total = 0;
  uint64_t used = 0;
  uint64_t freeBytes = 0;
  fs_.getSpace(total, used, freeBytes);
  if (total == 0) total = 1000000000ULL;
  sendLine("OK INFO %llu %llu %llu", static_cast<unsigned long long>(total), static_cast<unsigned long long>(used),
           static_cast<unsigned long long>(freeBytes));
}

bool SerialProtocolServer::readLine(char* buf, const size_t maxLen, const uint32_t timeoutMs) {
  const uint32_t start = transport_.nowMs();
  size_t idx = 0;

  while (transport_.nowMs() - start < timeoutMs) {
    if (transport_.available() > 0) {
      const int ch = transport_.readByte();
      if (ch < 0) continue;
      if (ch == '\n') {
        buf[idx] = '\0';
        if (idx > 0 && buf[idx - 1] == '\r') {
          buf[idx - 1] = '\0';
        }
        return true;
      }
      if (idx + 1 < maxLen) {
        buf[idx++] = static_cast<char>(ch);
      }
    } else {
      transport_.sleepMs(1);
    }
  }
  return false;
}

bool SerialProtocolServer::readExact(uint8_t* buf, const size_t len, const uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t lastActivity = transport_.nowMs();

  while (got < len) {
    const int avail = transport_.available();
    if (avail > 0) {
      const size_t toRead = std::min(static_cast<size_t>(avail), len - got);
      const size_t n = transport_.readBytes(buf + got, toRead);
      if (n > 0) {
        got += n;
        lastActivity = transport_.nowMs();
        continue;
      }
    }
    if (transport_.nowMs() - lastActivity >= timeoutMs) {
      return false;
    }
    transport_.sleepMs(1);
  }
  return true;
}

void SerialProtocolServer::sendLine(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  char buf[256];
  const int n = std::vsnprintf(buf, sizeof(buf) - 1, fmt, args);
  va_end(args);
  if (n < 0) return;

  size_t len = static_cast<size_t>(n);
  if (len > sizeof(buf) - 2) {
    len = sizeof(buf) - 2;
  }
  buf[len++] = '\n';
  transport_.writeBytes(reinterpret_cast<const uint8_t*>(buf), len);
  transport_.ensureTxDrained();
}

void SerialProtocolServer::sendError(const char* code, const char* detail) {
  if (detail) {
    sendLine("ERR %s %s", code, detail);
  } else {
    sendLine("ERR %s", code);
  }
}

}  // namespace eenkserial
