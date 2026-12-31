#include "WikipediaCore.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "WikipediaFold.h"

namespace wikipedia {

std::string fold(const std::string& title) {
  std::string out(title.size(), '\0');
  size_t outLen = 0;
  foldTitle(title.data(), title.size(), out.data(), out.size(), &outLen);
  out.resize(outLen);
  return out;
}

// ----------------------------------------------------------------- JSON
//
// Just enough JSON for two machine-written files: the manifest and the state.
// A value tree over std::string and std::vector; the inputs are a few KB.

namespace {

struct JsonValue {
  enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool boolean = false;
  double number = 0;
  std::string str;
  std::vector<JsonValue> items;                           // Array
  std::vector<std::pair<std::string, JsonValue>> fields;  // Object

  const JsonValue* get(const char* key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& f : fields) {
      if (f.first == key) return &f.second;
    }
    return nullptr;
  }
  uint64_t asU64() const { return type == Type::Number && number > 0 ? static_cast<uint64_t>(number) : 0; }
  int asInt() const { return type == Type::Number ? static_cast<int>(number) : 0; }
  const std::string& asStr() const {
    static const std::string kEmpty;
    return type == Type::String ? str : kEmpty;
  }
};

class JsonReader {
 public:
  JsonReader(const char* text, const size_t len) : text_(text), len_(len) {}

  bool parse(JsonValue& out) {
    skipSpace();
    if (!value(out, 0)) return false;
    skipSpace();
    return pos_ == len_;
  }

 private:
  static constexpr int kMaxDepth = 16;

  void skipSpace() {
    while (pos_ < len_ && (text_[pos_] == ' ' || text_[pos_] == '\n' || text_[pos_] == '\r' || text_[pos_] == '\t')) {
      ++pos_;
    }
  }
  bool consume(const char c) {
    if (pos_ < len_ && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }
  bool literal(const char* word) {
    const size_t n = strlen(word);
    if (pos_ + n <= len_ && memcmp(text_ + pos_, word, n) == 0) {
      pos_ += n;
      return true;
    }
    return false;
  }
  static void appendUtf8(std::string& s, const uint32_t cp) {
    if (cp < 0x80) {
      s.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
      s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }
  bool string(std::string& out) {
    if (!consume('"')) return false;
    while (pos_ < len_) {
      const char c = text_[pos_++];
      if (c == '"') return true;
      if (c != '\\') {
        out.push_back(c);
        continue;
      }
      if (pos_ >= len_) return false;
      const char e = text_[pos_++];
      switch (e) {
        case '"':
        case '\\':
        case '/':
          out.push_back(e);
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 'b':
        case 'f':
          break;
        case 'u': {
          if (pos_ + 4 > len_) return false;
          uint32_t cp = 0;
          for (int i = 0; i < 4; ++i) {
            const char h = text_[pos_++];
            cp <<= 4;
            if (h >= '0' && h <= '9') {
              cp |= static_cast<uint32_t>(h - '0');
            } else if (h >= 'a' && h <= 'f') {
              cp |= static_cast<uint32_t>(h - 'a' + 10);
            } else if (h >= 'A' && h <= 'F') {
              cp |= static_cast<uint32_t>(h - 'A' + 10);
            } else {
              return false;
            }
          }
          appendUtf8(out, cp);
          break;
        }
        default:
          return false;
      }
    }
    return false;
  }
  bool number(double& out) {
    const size_t start = pos_;
    if (consume('-')) {
    }
    while (pos_ < len_ && ((text_[pos_] >= '0' && text_[pos_] <= '9') || text_[pos_] == '.' || text_[pos_] == 'e' ||
                           text_[pos_] == 'E' || text_[pos_] == '+' || text_[pos_] == '-')) {
      ++pos_;
    }
    if (pos_ == start) return false;
    std::string s(text_ + start, pos_ - start);
    out = strtod(s.c_str(), nullptr);
    return true;
  }
  bool value(JsonValue& out, const int depth) {
    if (depth > kMaxDepth) return false;
    skipSpace();
    if (pos_ >= len_) return false;
    const char c = text_[pos_];
    if (c == '{') {
      ++pos_;
      out.type = JsonValue::Type::Object;
      skipSpace();
      if (consume('}')) return true;
      while (true) {
        skipSpace();
        std::string key;
        if (!string(key)) return false;
        skipSpace();
        if (!consume(':')) return false;
        JsonValue v;
        if (!value(v, depth + 1)) return false;
        out.fields.emplace_back(std::move(key), std::move(v));
        skipSpace();
        if (consume(',')) continue;
        return consume('}');
      }
    }
    if (c == '[') {
      ++pos_;
      out.type = JsonValue::Type::Array;
      skipSpace();
      if (consume(']')) return true;
      while (true) {
        JsonValue v;
        if (!value(v, depth + 1)) return false;
        out.items.push_back(std::move(v));
        skipSpace();
        if (consume(',')) continue;
        return consume(']');
      }
    }
    if (c == '"') {
      out.type = JsonValue::Type::String;
      return string(out.str);
    }
    if (literal("true")) {
      out.type = JsonValue::Type::Bool;
      out.boolean = true;
      return true;
    }
    if (literal("false")) {
      out.type = JsonValue::Type::Bool;
      return true;
    }
    if (literal("null")) return true;
    out.type = JsonValue::Type::Number;
    return number(out.number);
  }

  const char* text_;
  size_t len_;
  size_t pos_ = 0;
};

void readFile(const JsonValue* v, ManifestFile& out) {
  if (!v || v->type != JsonValue::Type::Object) return;
  if (const auto* f = v->get("file")) out.file = f->asStr();
  if (const auto* b = v->get("bytes")) out.bytes = static_cast<uint32_t>(b->asU64());
  if (const auto* t = v->get("tier")) out.tier = t->asInt();
  if (const auto* fb = v->get("firstBlock")) out.firstBlock = static_cast<uint32_t>(fb->asU64());
  if (const auto* bl = v->get("blocks")) out.blocks = static_cast<uint32_t>(bl->asU64());
}

uint16_t readU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t readU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

void jsonEscape(std::string& out, const std::string& s) {
  for (const char c : s) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\n':
        out += "\\n";
        break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          out += ' ';
        } else {
          out.push_back(c);
        }
    }
  }
}

}  // namespace

bool parseManifest(const char* json, const size_t len, Manifest& out) {
  out = Manifest{};
  JsonValue root;
  JsonReader reader(json, len);
  if (!reader.parse(root) || root.type != JsonValue::Type::Object) return false;
  if (const auto* f = root.get("format")) out.format = f->asInt();
  if (out.format != 1) return false;
  if (const auto* v = root.get("pack")) out.pack = v->asStr();
  if (const auto* v = root.get("lang")) out.lang = v->asStr();
  if (const auto* v = root.get("name")) out.name = v->asStr();
  if (const auto* v = root.get("facts")) out.facts = v->asStr();
  if (const auto* v = root.get("snapshot")) out.snapshot = v->asStr();
  if (const auto* v = root.get("built")) out.built = v->asStr();
  if (const auto* v = root.get("articles")) out.articles = static_cast<uint32_t>(v->asU64());
  if (const auto* v = root.get("entries")) out.entries = static_cast<uint32_t>(v->asU64());
  if (const auto* v = root.get("blocks")) out.blocks = static_cast<uint32_t>(v->asU64());
  readFile(root.get("dict"), out.dict);
  readFile(root.get("blocksdir"), out.blocksdir);
  if (const auto* t = root.get("titles"); t && t->type == JsonValue::Type::Array) {
    for (const auto& item : t->items) {
      ManifestFile f;
      readFile(&item, f);
      out.titles.push_back(std::move(f));
    }
  }
  if (const auto* s = root.get("shards"); s && s->type == JsonValue::Type::Array) {
    for (const auto& item : s->items) {
      ManifestFile f;
      readFile(&item, f);
      out.shards.push_back(std::move(f));
    }
  }
  if (const auto* t = root.get("tiers"); t && t->type == JsonValue::Type::Array) {
    for (const auto& item : t->items) {
      ManifestTier tier;
      if (const auto* n = item.get("name")) tier.name = n->asStr();
      if (const auto* n = item.get("shards")) tier.shards = n->asInt();
      if (const auto* n = item.get("articles")) tier.articles = static_cast<uint32_t>(n->asU64());
      if (const auto* n = item.get("bytes")) tier.bytes = n->asU64();
      out.tiers.push_back(std::move(tier));
    }
  }
  out.valid = !out.dict.file.empty() && !out.blocksdir.file.empty() && !out.titles.empty() && !out.shards.empty();
  return out.valid;
}

std::string packName(const Manifest& manifest) {
  if (!manifest.name.empty()) return manifest.name;
  if (manifest.pack == "en" || manifest.pack.empty()) return "English";
  std::string code = manifest.pack;
  for (char& c : code) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return code;
}

std::string factsHeading(const Manifest& manifest) {
  return manifest.facts.empty() ? std::string("Quick facts") : manifest.facts;
}

std::string packLanguage(const Manifest& manifest) { return manifest.lang.empty() ? manifest.pack : manifest.lang; }

// ------------------------------------------------------------ many packs

std::string packPath(const std::string& dir) { return dir.empty() ? std::string("/wikipedia") : "/wikipedia/" + dir; }

bool isPackDirName(const char* name) {
  if (!name || !*name) return false;
  if (std::strcmp(name, "shards") == 0 || std::strcmp(name, "overlay") == 0) return false;
  // a letter first: the root pack's cache names its articles by number
  if (name[0] < 'a' || name[0] > 'z') return false;
  size_t n = 0;
  for (const char* p = name; *p; ++p, ++n) {
    const char c = *p;
    if (n >= 15) return false;
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  }
  return true;
}

namespace {

size_t decodeUtf8(const std::string& s, const size_t pos, uint32_t& cp) {
  const uint8_t c = static_cast<uint8_t>(s[pos]);
  if (c < 0x80) {
    cp = c;
    return 1;
  }
  size_t n = 0;
  uint32_t v = 0;
  if ((c & 0xE0) == 0xC0) {
    n = 2;
    v = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    n = 3;
    v = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    n = 4;
    v = c & 0x07;
  } else {
    cp = 0xFFFD;
    return 1;
  }
  if (pos + n > s.size()) {
    cp = 0xFFFD;
    return 1;
  }
  for (size_t k = 1; k < n; ++k) {
    const uint8_t cc = static_cast<uint8_t>(s[pos + k]);
    if ((cc & 0xC0) != 0x80) {
      cp = 0xFFFD;
      return 1;
    }
    v = (v << 6) | (cc & 0x3F);
  }
  cp = v;
  return n;
}

bool isLookupSpace(const uint32_t cp) {
  return cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == '\v' || cp == '\f' || cp == 0x00A0 ||
         cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200B) || cp == 0x202F || cp == 0x205F || cp == 0x3000 || cp == 0xFEFF;
}

uint32_t matchingOpenBracket(const uint32_t closeCp) {
  switch (closeCp) {
    case ')':
      return '(';
    case ']':
      return '[';
    case '}':
      return '{';
    case 0xFF09:
      return 0xFF08;
    case 0x3009:
      return 0x3008;
    case 0x300B:
      return 0x300A;
    case 0x300D:
      return 0x300C;
    case 0x300F:
      return 0x300E;
    case 0x3011:
      return 0x3010;
    default:
      return 0;
  }
}

bool isLookupTrimPunct(const uint32_t cp) {
  if (cp < 0x80) {
    switch (static_cast<char>(cp)) {
      case '.':
      case ',':
      case ';':
      case ':':
      case '!':
      case '?':
      case '\'':
      case '"':
      case '`':
      case '-':
      case '/':
      case '\\':
      case '*':
      case '_':
      case '~':
      case '|':
      case '<':
      case '>':
      case '(':
      case ')':
      case '[':
      case ']':
      case '{':
      case '}':
        return true;
      default:
        return false;
    }
  }
  if (cp == 0x00A1 || cp == 0x00AB || cp == 0x00B7 || cp == 0x00BB || cp == 0x00BF) return true;
  if ((cp >= 0x2010 && cp <= 0x2027) || cp == 0x2039 || cp == 0x203A) return true;
  if ((cp >= 0x3001 && cp <= 0x3002) || (cp >= 0x3008 && cp <= 0x3011)) return true;
  if (cp == 0xFF01 || cp == 0xFF02 || cp == 0xFF07 || cp == 0xFF08 || cp == 0xFF09 || cp == 0xFF0C || cp == 0xFF0E ||
      cp == 0xFF1A || cp == 0xFF1B || cp == 0xFF1F) {
    return true;
  }
  return false;
}

bool hasUnmatchedClose(const std::string& s, const size_t start, const size_t end, const uint32_t openCp,
                       const uint32_t closeCp) {
  int openCount = 0;
  int closeCount = 0;
  size_t pos = start;
  while (pos < end) {
    uint32_t cp = 0;
    const size_t n = decodeUtf8(s, pos, cp);
    if (cp == openCp) {
      ++openCount;
    } else if (cp == closeCp) {
      ++closeCount;
    }
    pos += n;
  }
  return closeCount > openCount;
}

std::string normalizeLangCode(const std::string& raw) {
  size_t start = 0;
  while (start < raw.size() && (raw[start] == ' ' || raw[start] == '\t' || raw[start] == '\r' || raw[start] == '\n')) {
    ++start;
  }
  size_t end = raw.size();
  while (end > start && (raw[end - 1] == ' ' || raw[end - 1] == '\t' || raw[end - 1] == '\r' || raw[end - 1] == '\n')) {
    --end;
  }
  std::string out;
  out.reserve(end - start);
  for (size_t i = start; i < end; ++i) {
    char c = raw[i];
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    } else if (c == '_') {
      c = '-';
    }
    out.push_back(c);
  }
  return out;
}

std::string mapIso639TwoToOne(const std::string& primary) {
  if (primary.size() != 3) return primary;
  struct MapEntry {
    const char* three;
    const char* two;
  };
  static constexpr MapEntry kMap[] = {
      {"ara", "ar"}, {"ces", "cs"}, {"chi", "zh"}, {"cze", "cs"}, {"deu", "de"}, {"dut", "nl"},
      {"eng", "en"}, {"fra", "fr"}, {"fre", "fr"}, {"ger", "de"}, {"ita", "it"}, {"jpn", "ja"},
      {"kor", "ko"}, {"nld", "nl"}, {"pol", "pl"}, {"por", "pt"}, {"rus", "ru"}, {"spa", "es"},
      {"swe", "sv"}, {"tur", "tr"}, {"ukr", "uk"}, {"zho", "zh"},
  };
  for (const auto& entry : kMap) {
    if (primary == entry.three) return entry.two;
  }
  return primary;
}

std::string primarySubtag(const std::string& tag) {
  const size_t dash = tag.find('-');
  return dash == std::string::npos ? tag : tag.substr(0, dash);
}

}  // namespace

std::string cleanLookupTitle(const std::string& raw) {
  std::string collapsed;
  collapsed.reserve(raw.size());
  bool pendingSpace = false;
  size_t pos = 0;
  while (pos < raw.size()) {
    uint32_t cp = 0;
    const size_t n = decodeUtf8(raw, pos, cp);
    if (cp == 0x00AD) {
      pos += n;
      continue;
    }
    if (isLookupSpace(cp)) {
      if (!collapsed.empty()) pendingSpace = true;
      pos += n;
      continue;
    }
    if (pendingSpace) {
      collapsed.push_back(' ');
      pendingSpace = false;
    }
    collapsed.append(raw, pos, n);
    pos += n;
  }

  size_t start = 0;
  size_t end = collapsed.size();
  bool changed = true;
  while (changed && start < end) {
    changed = false;
    while (start < end) {
      uint32_t cp = 0;
      const size_t n = decodeUtf8(collapsed, start, cp);
      if (isLookupSpace(cp) || isLookupTrimPunct(cp)) {
        start += n;
        changed = true;
      } else {
        break;
      }
    }
    while (start < end) {
      size_t lastStart = end - 1;
      while (lastStart > start && (static_cast<uint8_t>(collapsed[lastStart]) & 0xC0) == 0x80) --lastStart;
      uint32_t cp = 0;
      const size_t n = decodeUtf8(collapsed, lastStart, cp);
      if (lastStart + n != end) break;
      if (isLookupSpace(cp)) {
        end = lastStart;
        changed = true;
        continue;
      }
      if (!isLookupTrimPunct(cp)) break;
      const uint32_t openCp = matchingOpenBracket(cp);
      if (openCp != 0 && !hasUnmatchedClose(collapsed, start, end, openCp, cp)) break;
      end = lastStart;
      changed = true;
    }
  }
  return collapsed.substr(start, end - start);
}

int matchPackForLanguage(const std::vector<PackSummary>& packs, const std::string& preferredLanguage) {
  if (packs.empty()) return -1;
  std::string full = normalizeLangCode(preferredLanguage);
  if (full.empty()) return -1;
  std::string primary = primarySubtag(full);
  const std::string mappedPrimary = mapIso639TwoToOne(primary);
  if (mappedPrimary != primary) {
    const size_t dash = full.find('-');
    full = dash == std::string::npos ? mappedPrimary : mappedPrimary + full.substr(dash);
    primary = mappedPrimary;
  }

  int bestIndex = -1;
  int bestScore = 0;
  for (size_t i = 0; i < packs.size(); ++i) {
    const PackSummary& p = packs[i];
    std::string code = normalizeLangCode(p.pack);
    if (code.empty()) code = p.dir.empty() ? std::string("en") : normalizeLangCode(p.dir);
    const std::string lang = p.lang.empty() ? code : normalizeLangCode(p.lang);
    const std::string langPrimary = mapIso639TwoToOne(primarySubtag(lang));
    const std::string codePrimary = mapIso639TwoToOne(primarySubtag(code));

    int score = 0;
    if (code == full) {
      score = 5;
    } else if (lang == full) {
      score = 4;
    } else if (code == primary) {
      score = 3;
    } else if (lang == primary) {
      score = 2;
    } else if (langPrimary == primary || codePrimary == primary) {
      score = 1;
    }
    if (score > bestScore) {
      bestScore = score;
      bestIndex = static_cast<int>(i);
    }
  }
  return bestIndex;
}

std::string snapshotMonth(const std::string& snapshot) {
  static const char* const kMonths[] = {"January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December"};
  int year = 0;
  int month = 0;
  if (std::sscanf(snapshot.c_str(), "%d-%d", &year, &month) == 2 && month >= 1 && month <= 12) {
    return std::string(kMonths[month - 1]) + " " + std::to_string(year);
  }
  return snapshot;
}

std::string installLine(const std::vector<PackSummary>& packs, const PackSummary* open, const std::string& failed) {
  if (open) return "On the card: " + open->name + ", " + snapshotMonth(open->snapshot) + ".";
  if (!failed.empty()) {
    std::string name = failed;
    for (const auto& p : packs) {
      if (p.pack == failed) name = p.name;
    }
    return name + " on the card is not complete. The page copies what is missing.";
  }
  if (!packs.empty()) {
    std::string line = "On the card:";
    for (size_t i = 0; i < packs.size(); ++i) line += (i ? ", " : " ") + packs[i].name;
    return line + ". The page lists the languages you can add.";
  }
  return "Choose the language on the page.";
}

std::string installJson(const std::vector<PackSummary>& packs, const char* want, const char* firmware,
                        const char* device) {
  std::string s = "{\"device\":\"";
  jsonEscape(s, device ? device : "");
  s += "\",\"firmware\":\"";
  jsonEscape(s, firmware ? firmware : "");
  s += "\",\"free\":null,";
  const PackSummary* root = nullptr;
  for (const auto& p : packs) {
    if (p.dir.empty()) root = &p;
  }
  if (root) {
    s += "\"pack\":\"";
    jsonEscape(s, root->pack);
    s += "\",\"snapshot\":\"";
    jsonEscape(s, root->snapshot);
    s += "\",\"shardsPresent\":" + std::to_string(root->shardsPresent) +
         ",\"shardsTotal\":" + std::to_string(root->shardsTotal) + ",";
  } else {
    s += "\"pack\":null,\"snapshot\":null,\"shardsPresent\":0,\"shardsTotal\":0,";
  }
  s += "\"want\":";
  if (want && *want) {
    s += '"';
    jsonEscape(s, want);
    s += '"';
  } else {
    s += "null";
  }
  s += ",\"packs\":[";
  for (size_t i = 0; i < packs.size(); ++i) {
    if (i) s += ',';
    s += "{\"pack\":\"";
    jsonEscape(s, packs[i].pack);
    s += "\",\"dir\":\"";
    jsonEscape(s, packs[i].dir);
    s += "\",\"snapshot\":\"";
    jsonEscape(s, packs[i].snapshot);
    s += "\",\"shardsPresent\":" + std::to_string(packs[i].shardsPresent) +
         ",\"shardsTotal\":" + std::to_string(packs[i].shardsTotal) + "}";
  }
  s += "]}\n";
  return s;
}

// ------------------------------------------------------------- blocks.dir

bool BlocksDir::open(ByteSource& source) {
  source_ = nullptr;
  count_ = 0;
  cachedBlock_ = kNoBlock;
  uint8_t header[12];
  if (source.size() < sizeof(header) || !source.read(0, header, sizeof(header))) return false;
  if (memcmp(header, "WKBD", 4) != 0 || header[4] != 1) return false;
  const uint32_t count = readU32(header + 8);
  if (static_cast<uint64_t>(count) * 16 + sizeof(header) > source.size()) return false;
  source_ = &source;
  count_ = count;
  return true;
}

bool BlocksDir::record(const uint32_t block, BlockRecord& out) const {
  if (!source_ || block >= count_) return false;
  if (block == cachedBlock_) {
    out = cached_;
    return true;
  }
  uint8_t p[16];
  if (!source_->read(12 + block * 16, p, sizeof(p))) return false;
  out.shard = readU16(p);
  out.slots = readU16(p + 2);
  out.offset = readU32(p + 4);
  out.csize = readU32(p + 8);
  out.usize = readU32(p + 12);
  cached_ = out;
  cachedBlock_ = block;
  return true;
}

// ------------------------------------------------------------ titles.N.idx

bool TitleIndex::open(ByteSource& source) {
  source_ = nullptr;
  sampler_.clear();
  uint8_t header[kHeaderBytes];
  if (source.size() < kHeaderBytes || !source.read(0, header, kHeaderBytes)) return false;
  if (memcmp(header, "WKTI", 4) != 0 || header[4] != 1) return false;
  entries_ = readU32(header + 8);
  blocks_ = readU32(header + 12);
  blockBytes_ = readU32(header + 16);
  const uint32_t samplerOffset = readU32(header + 20);
  const uint32_t samplerBytes = readU32(header + 24);
  if (blockBytes_ < 64 || blockBytes_ > 65536 || blocks_ == 0) return false;
  if (static_cast<uint64_t>(samplerOffset) + samplerBytes > source.size() || samplerBytes < 4) return false;
  std::vector<uint8_t> sampler(samplerBytes);
  if (!source.read(samplerOffset, sampler.data(), samplerBytes)) return false;
  const uint32_t count = readU32(sampler.data());
  if (count != blocks_) return false;
  sampler_.reserve(count);
  size_t pos = 4;
  for (uint32_t i = 0; i < count; ++i) {
    if (pos >= sampler.size()) return false;
    const uint8_t len = sampler[pos++];
    if (pos + len > sampler.size()) return false;
    sampler_.emplace_back(reinterpret_cast<const char*>(sampler.data() + pos), len);
    pos += len;
  }
  source_ = &source;
  return true;
}

uint32_t TitleIndex::blockFor(const std::string& foldedKey) const {
  // Last sampler key <= foldedKey; the first block when nothing is.
  const auto it = std::upper_bound(sampler_.begin(), sampler_.end(), foldedKey);
  if (it == sampler_.begin()) return 0;
  return static_cast<uint32_t>((it - sampler_.begin()) - 1);
}

bool TitleIndex::readBlock(const uint32_t block, std::vector<uint8_t>& buf) const {
  if (!source_ || block >= blocks_) return false;
  buf.resize(blockBytes_);
  return source_->read(kHeaderBytes + block * blockBytes_, buf.data(), blockBytes_);
}

template <typename Fn>
bool TitleIndex::scan(const uint32_t block, Fn&& fn) const {
  std::vector<uint8_t> buf;
  if (!readBlock(block, buf)) return false;
  const uint16_t count = readU16(buf.data());
  size_t pos = 2;
  std::string prev;
  for (uint16_t i = 0; i < count; ++i) {
    if (pos + 8 > buf.size()) return false;
    const uint8_t shared = buf[pos];
    const uint8_t suffixLen = buf[pos + 1];
    const uint8_t flags = buf[pos + 2];
    const uint32_t locator = readU32(buf.data() + pos + 4);
    pos += 8;
    if (pos + suffixLen > buf.size() || shared > prev.size()) return false;
    IndexEntry entry;
    entry.title.assign(prev, 0, shared);
    entry.title.append(reinterpret_cast<const char*>(buf.data() + pos), suffixLen);
    pos += suffixLen;
    entry.locator = locator;
    entry.redirect = (flags & 1) != 0;
    prev = entry.title;
    if (!fn(entry, fold(entry.title))) return false;
  }
  return true;
}

bool TitleIndex::find(const std::string& title, IndexEntry& out) const {
  if (!source_) return false;
  const std::string key = fold(title);
  if (key.empty()) return false;
  bool found = false;
  bool past = false;
  for (uint32_t block = blockFor(key); block < blocks_ && !found && !past; ++block) {
    scan(block, [&](const IndexEntry& entry, const std::string& folded) {
      if (folded == key) {
        out = entry;
        found = true;
        return false;
      }
      if (folded > key) {
        past = true;
        return false;
      }
      return true;
    });
  }
  return found;
}

int TitleIndex::prefix(const std::string& query, const int max, std::vector<IndexEntry>& out) const {
  if (!source_ || max <= 0) return 0;
  const std::string key = fold(query);
  if (key.empty()) return 0;
  int added = 0;
  bool past = false;
  for (uint32_t block = blockFor(key); block < blocks_ && added < max && !past; ++block) {
    scan(block, [&](const IndexEntry& entry, const std::string& folded) {
      if (folded.compare(0, key.size(), key) == 0) {
        out.push_back(entry);
        ++added;
        return added < max;
      }
      if (folded > key) {
        past = true;
        return false;
      }
      return true;
    });
  }
  return added;
}

bool TitleIndex::entryAt(const uint32_t block, const uint32_t ordinal, IndexEntry& out) const {
  bool found = false;
  uint32_t i = 0;
  scan(block, [&](const IndexEntry& entry, const std::string&) {
    if (i++ == ordinal) {
      out = entry;
      found = true;
      return false;
    }
    return true;
  });
  return found;
}

void oneRowPerArticle(std::vector<IndexEntry>& entries, const size_t max) {
  std::vector<IndexEntry> kept;
  kept.reserve(std::min(entries.size(), max));
  for (auto& e : entries) {
    bool merged = false;
    for (auto& k : kept) {
      if (k.locator != e.locator) continue;
      // the article's own title wins over a redirect's, in the redirect's place
      if (k.redirect && !e.redirect) k = e;
      merged = true;
      break;
    }
    if (!merged && kept.size() < max) kept.push_back(std::move(e));
  }
  entries = std::move(kept);
}

// ------------------------------------------------------- a decoded block

uint16_t blockSlots(const uint8_t* data, const size_t len) {
  if (!data || len < 4) return 0;
  const uint16_t slots = readU16(data);
  if (len < 4 + static_cast<size_t>(slots + 1) * 4) return 0;
  return slots;
}

bool blockArticle(const uint8_t* data, const size_t len, const uint32_t slot, ArticleView& out) {
  const uint16_t slots = blockSlots(data, len);
  if (slot >= slots) return false;
  const uint32_t start = readU32(data + 4 + slot * 4);
  const uint32_t end = readU32(data + 4 + (slot + 1) * 4);
  if (start > end || end > len) return false;
  const uint8_t* p = data + start;
  size_t remaining = end - start;
  if (remaining < 2) return false;
  const uint16_t titleLen = readU16(p);
  p += 2;
  remaining -= 2;
  if (remaining < titleLen + 2u) return false;
  out.title.assign(reinterpret_cast<const char*>(p), titleLen);
  p += titleLen;
  remaining -= titleLen;
  const uint16_t sections = readU16(p);
  p += 2;
  remaining -= 2;
  out.headings.clear();
  out.headings.reserve(sections);
  for (uint16_t i = 0; i < sections; ++i) {
    if (remaining < 1) return false;
    const uint8_t hl = *p++;
    remaining -= 1;
    if (remaining < hl) return false;
    out.headings.emplace_back(reinterpret_cast<const char*>(p), hl);
    p += hl;
    remaining -= hl;
  }
  if (remaining < 4) return false;
  const uint32_t xhtmlLen = readU32(p);
  p += 4;
  remaining -= 4;
  if (xhtmlLen > remaining) return false;
  out.xhtml = p;
  out.xhtmlLen = xhtmlLen;
  return true;
}

// ----------------------------------------------------------------- state

void State::touch(const RecentEntry& entry) {
  for (auto it = recent.begin(); it != recent.end();) {
    if (it->locator == entry.locator) {
      it = recent.erase(it);
    } else {
      ++it;
    }
  }
  recent.insert(recent.begin(), entry);
  if (recent.size() > kMaxRecent) recent.resize(kMaxRecent);
}

std::string State::toJson() const {
  std::string s = "{\"continue\":{\"locator\":" + std::to_string(current.locator) +
                  ",\"page\":" + std::to_string(currentPage) + ",\"title\":\"";
  jsonEscape(s, current.title);
  s += "\"},\"recent\":[";
  for (size_t i = 0; i < recent.size(); ++i) {
    if (i) s += ',';
    s += "{\"locator\":" + std::to_string(recent[i].locator) + ",\"title\":\"";
    jsonEscape(s, recent[i].title);
    s += "\"}";
  }
  s += "]}";
  return s;
}

bool State::fromJson(const char* json, const size_t len) {
  JsonValue root;
  JsonReader reader(json, len);
  if (!reader.parse(root) || root.type != JsonValue::Type::Object) return false;
  *this = State{};
  if (const auto* c = root.get("continue"); c && c->type == JsonValue::Type::Object) {
    if (const auto* v = c->get("locator")) current.locator = static_cast<uint32_t>(v->asU64());
    if (const auto* v = c->get("page")) currentPage = v->asInt();
    if (const auto* v = c->get("title")) current.title = v->asStr();
  }
  if (const auto* r = root.get("recent"); r && r->type == JsonValue::Type::Array) {
    for (const auto& item : r->items) {
      RecentEntry e;
      if (const auto* v = item.get("locator")) e.locator = static_cast<uint32_t>(v->asU64());
      if (const auto* v = item.get("title")) e.title = v->asStr();
      if (!e.title.empty()) recent.push_back(std::move(e));
      if (recent.size() >= kMaxRecent) break;
    }
  }
  return true;
}

}  // namespace wikipedia
