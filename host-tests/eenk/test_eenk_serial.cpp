// Freestanding host tests for EenkSerialProtocol (no Arduino, no HalStorage).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../src/apps_local/eenk/EenkSerialProtocol.h"

namespace {

int checks = 0;
int failures = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checks;
  if (!cond) {
    ++failures;
    std::printf("FAIL test_eenk_serial.cpp:%d: %s\n", line, expr);
  }
}

#define CHECK(c) check((c), #c, __LINE__)

class FakeTransport final : public eenkserial::ISerialTransport {
 public:
  std::deque<uint8_t> rx;
  std::string tx;
  uint32_t clockMs = 100;
  bool plugged = true;
  int enterCount = 0;
  int exitCount = 0;
  bool enteredBeforeFirstWrite = false;
  bool sawFirstWrite = false;
  size_t maxChunk = 2048;
  std::string txAtOnConnect;

  void feed(const std::string& s) {
    for (unsigned char c : s) rx.push_back(c);
  }
  void feedBytes(const uint8_t* data, const size_t len) {
    for (size_t i = 0; i < len; ++i) rx.push_back(data[i]);
  }

  int available() override { return static_cast<int>(rx.size()); }
  int readByte() override {
    if (rx.empty()) return -1;
    const uint8_t b = rx.front();
    rx.pop_front();
    return b;
  }
  size_t readBytes(uint8_t* buf, const size_t len) override {
    const size_t n = std::min(len, rx.size());
    for (size_t i = 0; i < n; ++i) {
      buf[i] = rx.front();
      rx.pop_front();
    }
    return n;
  }
  size_t writeBytes(const uint8_t* buf, const size_t len) override {
    if (!sawFirstWrite) {
      sawFirstWrite = true;
      enteredBeforeFirstWrite = (enterCount > 0);
    }
    tx.append(reinterpret_cast<const char*>(buf), len);
    return len;
  }
  void flush() override {}
  uint32_t nowMs() override { return clockMs; }
  void sleepMs(const uint32_t ms) override { clockMs += ms; }
  bool isConnected() override { return plugged; }
  void onEnterSession() override { ++enterCount; }
  void onExitSession() override { ++exitCount; }
  size_t maxUploadChunk() const override { return maxChunk; }
};

class FakeFs final : public eenkserial::ISerialFs {
 public:
  std::set<std::string> dirs{"/"};
  std::map<std::string, std::vector<uint8_t>> files;
  uint64_t totalSpace = 1000000;
  uint64_t usedSpace = 200000;
  uint64_t freeSpace = 800000;

  std::string writePath;
  std::vector<uint8_t> writeBuf;
  bool writing = false;

  std::vector<uint8_t> readBuf;
  size_t readPos = 0;

  bool exists(const char* path) override { return dirs.count(path) > 0 || files.count(path) > 0; }
  bool isDirectory(const char* path) override { return dirs.count(path) > 0; }

  bool listDirectory(const char* path,
                     const std::function<void(const char* baseName, bool isDir, uint32_t size)>& cb) override {
    if (!isDirectory(path)) return false;
    std::string prefix(path);
    if (prefix.back() != '/') prefix += '/';

    for (const auto& d : dirs) {
      if (d.size() <= prefix.size() || d.compare(0, prefix.size(), prefix) != 0) continue;
      const std::string rest = d.substr(prefix.size());
      if (rest.find('/') == std::string::npos) {
        cb(rest.c_str(), true, 0);
      }
    }
    for (const auto& kv : files) {
      if (kv.first.size() <= prefix.size() || kv.first.compare(0, prefix.size(), prefix) != 0) continue;
      const std::string rest = kv.first.substr(prefix.size());
      if (rest.find('/') == std::string::npos) {
        cb(rest.c_str(), false, static_cast<uint32_t>(kv.second.size()));
      }
    }
    return true;
  }

  bool makeDirectory(const char* path) override {
    std::string cur;
    const std::string full(path);
    for (size_t i = 0; i < full.size(); ++i) {
      if (full[i] == '/' && !cur.empty()) dirs.insert(cur);
      cur.push_back(full[i]);
    }
    if (!cur.empty()) dirs.insert(cur);
    return true;
  }

  bool removeFile(const char* path) override { return files.erase(path) > 0; }

  bool removeDirRecursive(const char* path) override {
    if (!isDirectory(path)) return false;
    std::string prefix(path);
    if (prefix.back() != '/') prefix += '/';
    for (auto it = files.begin(); it != files.end();) {
      if (it->first.compare(0, prefix.size(), prefix) == 0) {
        it = files.erase(it);
      } else {
        ++it;
      }
    }
    for (auto it = dirs.begin(); it != dirs.end();) {
      if (*it == path || it->compare(0, prefix.size(), prefix) == 0) {
        it = dirs.erase(it);
      } else {
        ++it;
      }
    }
    return true;
  }

  bool renameFile(const char* oldPath, const char* newPath) override {
    auto it = files.find(oldPath);
    if (it == files.end()) return false;
    files[newPath] = std::move(it->second);
    files.erase(it);
    return true;
  }

  bool fileSize(const char* path, uint32_t& outSize) override {
    auto it = files.find(path);
    if (it == files.end()) return false;
    outSize = static_cast<uint32_t>(it->second.size());
    return true;
  }

  void getSpace(uint64_t& total, uint64_t& used, uint64_t& freeBytes) override {
    total = totalSpace;
    used = usedSpace;
    freeBytes = freeSpace;
  }

  bool openWrite(const char* path) override {
    writePath = path;
    writeBuf.clear();
    writing = true;
    return true;
  }
  bool writeChunk(const uint8_t* data, const size_t len) override {
    if (!writing) return false;
    writeBuf.insert(writeBuf.end(), data, data + len);
    return true;
  }
  void closeWrite(bool) override {
    if (writing) {
      files[writePath] = writeBuf;
      writing = false;
    }
  }

  bool openRead(const char* path, uint32_t& outSize) override {
    auto it = files.find(path);
    if (it == files.end()) return false;
    readBuf = it->second;
    readPos = 0;
    outSize = static_cast<uint32_t>(readBuf.size());
    return true;
  }
  size_t readChunk(uint8_t* data, const size_t len) override {
    const size_t avail = readBuf.size() - readPos;
    const size_t n = std::min(len, avail);
    if (n > 0) {
      std::memcpy(data, readBuf.data() + readPos, n);
      readPos += n;
    }
    return n;
  }
  void closeRead() override {
    readBuf.clear();
    readPos = 0;
  }
};

void testCrc32Vector() {
  const auto* vec = reinterpret_cast<const uint8_t*>("123456789");
  CHECK(eenkserial::crc32Update(0, vec, 9) == 0xCBF43926u);
  // Streaming across two chunks must equal single-shot.
  const uint32_t part1 = eenkserial::crc32Update(0, vec, 4);
  const uint32_t part2 = eenkserial::crc32Update(part1, vec + 4, 5);
  CHECK(part2 == 0xCBF43926u);
}

void testNoiseIgnored() {
  FakeTransport tr;
  FakeFs fs;
  tr.feed("random host debug noise\n");
  eenkserial::SerialProtocolServer srv(tr, fs);
  CHECK(!srv.poll());
  CHECK(tr.tx.empty());
  CHECK(tr.rx.empty());
  CHECK(tr.enterCount == 0 && tr.exitCount == 0);
}

void testFullTransferSession() {
  FakeTransport tr;
  FakeFs fs;
  fs.makeDirectory("/stories/demo");
  fs.files["/stories/demo/.hidden"] = {'x'};
  fs.files["/stories/demo/System Volume Information"] = {'y'};

  const std::string payload = "Hello CrossPlay EENK serial transfer!";
  const uint32_t c1Len = 16;
  const uint32_t c2Len = static_cast<uint32_t>(payload.size() - c1Len);
  const uint32_t c1Crc = eenkserial::crc32Update(0, reinterpret_cast<const uint8_t*>(payload.data()), c1Len);
  const uint32_t c2Crc = eenkserial::crc32Update(0, reinterpret_cast<const uint8_t*>(payload.data() + c1Len), c2Len);
  const uint32_t fullCrc = eenkserial::crc32Update(0, reinterpret_cast<const uint8_t*>(payload.data()), payload.size());

  // Prefix garbage before EENK_SYNC must still sync.
  tr.feed("noise_EENK_SYNC\n");
  tr.feed("INFO\n");
  tr.feed("MKDIR /stories/demo\n");

  // Upload with intentional bad CRC on chunk 1, then retry chunk 1 + chunk 2 + END.
  char hdr[128];
  std::snprintf(hdr, sizeof(hdr), "UPLOAD /stories/demo/story.bin %u\n", static_cast<unsigned>(payload.size()));
  tr.feed(hdr);
  std::snprintf(hdr, sizeof(hdr), "CHUNK %u %08x\n", c1Len, c1Crc ^ 0xFFu);
  tr.feed(hdr);
  tr.feedBytes(reinterpret_cast<const uint8_t*>(payload.data()), c1Len);
  std::snprintf(hdr, sizeof(hdr), "CHUNK %u %08x\n", c1Len, c1Crc);
  tr.feed(hdr);
  tr.feedBytes(reinterpret_cast<const uint8_t*>(payload.data()), c1Len);
  std::snprintf(hdr, sizeof(hdr), "CHUNK %u %08x\n", c2Len, c2Crc);
  tr.feed(hdr);
  tr.feedBytes(reinterpret_cast<const uint8_t*>(payload.data() + c1Len), c2Len);
  std::snprintf(hdr, sizeof(hdr), "END %08x\n", fullCrc);
  tr.feed(hdr);

  // Bad final CRC overwrite must fail and preserve existing story.bin.
  tr.feed("UPLOAD /stories/demo/story.bin 4\n");
  const uint32_t badChunkCrc = eenkserial::crc32Update(0, reinterpret_cast<const uint8_t*>("ABCD"), 4);
  std::snprintf(hdr, sizeof(hdr), "CHUNK 4 %08x\n", badChunkCrc);
  tr.feed(hdr);
  tr.feed("ABCD");
  tr.feed("END deadbeef\n");

  // Oversized upload must fail with ERR_NOSPACE.
  tr.feed("UPLOAD /stories/demo/huge.bin 9999999\n");

  // List, download, root-delete guard, recursive delete, disconnect.
  tr.feed("LIST /stories/demo\n");
  tr.feed("DOWNLOAD /stories/demo/story.bin\n");
  tr.feed("DELETE /\n");
  tr.feed("DELETE /stories/demo\n");
  tr.feed("DISCONNECT\n");

  eenkserial::SerialProtocolServer srv(tr, fs);
  bool onConnectCalled = false;
  const bool ran = srv.poll([&]() {
    onConnectCalled = true;
    tr.txAtOnConnect = tr.tx;
  });

  CHECK(ran);
  CHECK(onConnectCalled);
  CHECK(tr.enteredBeforeFirstWrite);
  CHECK(tr.enterCount == 1 && tr.exitCount == 1);

  // Greeting MUST have been written BEFORE onConnect() ran.
  CHECK(tr.txAtOnConnect.find("OK EENK 2 0 crossplay-eenk 2048 host=crossplay fonts=ttf\n") == 0);
  CHECK(tr.tx.find("OK INFO 1000000 200000 800000\n") != std::string::npos);
  CHECK(tr.tx.find("OK MKDIR\n") != std::string::npos);
  CHECK(tr.tx.find("ERR CHUNK_CRC ") != std::string::npos);
  CHECK(tr.tx.find("OK CHUNK 16\n") != std::string::npos);

  char expectedUploadOk[64];
  std::snprintf(expectedUploadOk, sizeof(expectedUploadOk), "OK UPLOAD %08x\n", fullCrc);
  CHECK(tr.tx.find(expectedUploadOk) != std::string::npos);
  CHECK(tr.tx.find("ERR CRC_MISMATCH deadbeef ") != std::string::npos);
  CHECK(tr.tx.find("ERR_NOSPACE ") != std::string::npos);

  // LIST must include story.bin and skip dotfiles / System Volume Information.
  CHECK(tr.tx.find("FILE F 37 story.bin\n") != std::string::npos);
  CHECK(tr.tx.find(".hidden") == std::string::npos);
  CHECK(tr.tx.find("System Volume Information") == std::string::npos);

  // DOWNLOAD must have returned the original uncorrupted payload + matching CRC.
  CHECK(tr.tx.find("OK DOWNLOAD 37\nCHUNK 37\n" + payload) != std::string::npos);
  char expectedDlEnd[64];
  std::snprintf(expectedDlEnd, sizeof(expectedDlEnd), "END %08x\n", fullCrc);
  CHECK(tr.tx.find(expectedDlEnd) != std::string::npos);

  // Root delete refused, /stories/demo deleted, DISCONNECT acknowledged.
  CHECK(tr.tx.find("ERR INVALID_CMD Cannot delete root\n") != std::string::npos);
  CHECK(tr.tx.find("OK DELETE\n") != std::string::npos);
  CHECK(!fs.exists("/stories/demo"));
  CHECK(!fs.exists("/stories/demo/story.bin"));
  CHECK(tr.tx.find("OK BYE\n") != std::string::npos);
}

void testUsbUnplugExitsAndRestoresSession() {
  FakeTransport tr;
  FakeFs fs;
  tr.maxChunk = 192;
  tr.feed("EENK_SYNC\n");
  eenkserial::SerialProtocolServer srv(tr, fs);
  const bool ran = srv.poll([&]() { tr.plugged = false; });
  CHECK(ran);
  CHECK(tr.tx.find("OK EENK 2 0 crossplay-eenk 192 host=crossplay fonts=ttf\n") == 0);
  CHECK(tr.enterCount == 1 && tr.exitCount == 1);
  CHECK(tr.clockMs >= 100 + eenkserial::SerialProtocolServer::kUnplugTimeoutMs);
}

}  // namespace

int main() {
  testCrc32Vector();
  testNoiseIgnored();
  testFullTransferSession();
  testUsbUnplugExitsAndRestoresSession();

  if (failures > 0) {
    std::printf("%d of %d serial check(s) failed\n", failures, checks);
    return 1;
  }
  std::printf("eenk serial: %d checks passed\n", checks);
  return 0;
}
