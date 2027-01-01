#include "lines.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/DebugInfo/DWARF/DWARFContext.h"
#include "llvm/Object/ELFObjectFile.h"
#include "llvm/Object/MachO.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/LEB128.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"

#include <map>

using namespace llvm;
using namespace llvm::object;
using support::endian::read32le;
using support::endian::read64le;
using support::endian::write32le;
using support::endian::write64le;

namespace {

constexpr size_t HeaderBytes = 56, CheckAt = 16, PlacedAt = 24;
constexpr uint32_t Version = 1, NoAddress = INT32_MAX, MostNodes = 1u << 24;

struct Place {
  std::string name, file;
  uint32_t line;
};

// What shows a piece of code. A line of -1 is the one of the code itself; what
// is not shown has the line of its call in the one around it.
struct Shown {
  uint32_t node = 0;
  int64_t line = 0;
};

struct Node {
  uint32_t around, line, function;
};

struct Span {
  uint64_t low, high;
  unsigned depth;
  Shown shown;
};

struct Piece {
  uint64_t at;
  uint32_t node, line;
};

struct Function {
  uint64_t size;
  std::vector<Piece> pieces;
};

struct Reader {
  std::map<std::string, Place, std::less<>> places; // by the name in the objects
  std::map<std::string, uint32_t> numbers;
  std::vector<Place> functions;
  std::vector<Node> nodes{Node{0, 0, 0}};
  std::map<std::string, Function> found; // by symbol, so the order is always the same
  StringSet<> kept;
  bool keepsAll = true;
  std::string &said;

  explicit Reader(std::string &said) : said(said) {}

  bool wrong(StringRef path, Error error) {
    said += "error: " + path.str() + ": " + toString(std::move(error)) + "\n";
    return false;
  }

  int functionOf(const char *written) {
    StringRef name(written ? written : "");
    bool anonymous = name.consume_front("fn ");
    auto known = places.find(name);
    if (known == places.end())
      return -1;
    Place place = known->second;
    if (anonymous && place.name.find(", ") == std::string::npos)
      place.name += ", anonymous fn";
    auto [at, fresh] = numbers.try_emplace(place.name + "\t" + place.file + "\t" + std::to_string(place.line), functions.size());
    if (fresh)
      functions.push_back(place);
    return at->second;
  }

  Shown shownAs(const char *name, Shown around) {
    int function = functionOf(name);
    if (function < 0 || nodes.size() >= MostNodes)
      return around;
    nodes.push_back({around.node, uint32_t(around.line), uint32_t(function)});
    return {uint32_t(nodes.size() - 1), -1};
  }

  static Shown at(Shown shown, uint32_t line) { return shown.line < 0 ? Shown{shown.node, line} : shown; }

  void embedded(DWARFDie die, Shown around, unsigned depth, std::vector<Span> &spans) {
    for (DWARFDie child : die.children()) {
      Shown here = around;
      if (child.getTag() == dwarf::DW_TAG_inlined_subroutine) {
        uint32_t file = 0, line = 0, column = 0, mark = 0;
        child.getCallerFrame(file, line, column, mark);
        here = shownAs(child.getSubroutineName(DINameKind::ShortName), at(around, line));
        if (auto ranges = child.getAddressRanges()) {
          for (const DWARFAddressRange &range : *ranges)
            if (range.LowPC < range.HighPC)
              spans.push_back({range.LowPC, range.HighPC, depth, here});
        } else {
          consumeError(ranges.takeError());
        }
      }
      embedded(child, here, depth + 1, spans);
    }
  }

  // Only the address after a call is in a trace. The calls of arm64 are BL and
  // BLR; every call of x86-64 has the byte E8 or FF, so a piece with none of
  // them has no call, and one with them may have none.
  static bool calls(ArrayRef<uint8_t> code, bool arm) {
    if (!arm)
      return any_of(code, [](uint8_t byte) { return byte == 0xE8 || byte == 0xFF; });
    for (size_t i = 0; i + 4 <= code.size(); i += 4) {
      uint32_t word = read32le(code.data() + i);
      if (word >> 26 == 0x25 || (word & 0xFFFFFC1F) == 0xD63F0000)
        return true;
    }
    return false;
  }

  // Goes over the addresses of a function in order: where a line starts, where
  // an embedded function starts and where it ends.
  std::vector<Piece> pieces(const std::vector<Span> &spans, const DWARFDebugLine::LineTable &lines, ArrayRef<uint32_t> rows, uint64_t low, uint64_t high) {
    std::vector<Piece> made;
    std::vector<const Span *> open;
    size_t span = 0, row = 0;
    uint32_t line = 0;
    auto start = [&](uint32_t index) { return std::max(lines.Rows[index].Address.Address, low); };
    while (true) {
      uint64_t next = open.empty() ? high : open.back()->high;
      if (span < spans.size())
        next = std::min(next, spans[span].low);
      if (row < rows.size())
        next = std::min(next, start(rows[row]));
      if (next >= high)
        return made;
      while (!open.empty() && open.back()->high <= next)
        open.pop_back();
      while (span < spans.size() && spans[span].low <= next)
        open.push_back(&spans[span++]);
      while (row < rows.size() && start(rows[row]) <= next)
        line = lines.Rows[rows[row++]].Line;
      Shown shown = open.empty() ? Shown{} : at(open.back()->shown, line);
      made.push_back({next, shown.node, uint32_t(shown.line)});
    }
  }

  void function(DWARFDie die, const DWARFDebugLine::LineTable &lines, StringRef symbol, DWARFAddressRange whole, ArrayRef<uint8_t> code, bool arm) {
    std::vector<Span> spans{{whole.LowPC, whole.HighPC, 0, shownAs(die.getSubroutineName(DINameKind::ShortName), {})}};
    embedded(die, spans[0].shown, 1, spans);
    llvm::stable_sort(spans, [](const Span &a, const Span &b) { return std::tie(a.low, a.depth) < std::tie(b.low, b.depth); });
    std::vector<uint32_t> rows;
    lines.lookupAddressRange({whole.LowPC, whole.SectionIndex}, whole.HighPC - whole.LowPC, rows);
    // In an object with a section for each function LLVM 23 also gives rows of the ones after it.
    llvm::erase_if(rows, [&](uint32_t row) { return lines.Rows[row].Address.SectionIndex != whole.SectionIndex; });

    std::vector<Piece> all = pieces(spans, lines, rows, whole.LowPC, whole.HighPC), chosen;
    Piece last{0, 0, 0};
    for (size_t i = 0; i < all.size(); i++) {
      Piece piece = all[i];
      uint64_t stop = i + 1 < all.size() ? all[i + 1].at : whole.HighPC;
      bool same = piece.node == last.node && piece.line == last.line;
      if (same || !calls(code.slice(piece.at - whole.LowPC, stop - piece.at), arm))
        continue;
      last = piece;
      piece.at -= whole.LowPC;
      chosen.push_back(piece);
    }
    if (!chosen.empty())
      found.try_emplace(symbol.str(), Function{whole.HighPC - whole.LowPC, std::move(chosen)});
  }

  bool file(StringRef path) {
    auto buffer = MemoryBuffer::getFile(path);
    if (!buffer)
      return wrong(path, errorCodeToError(buffer.getError()));
    auto object = ObjectFile::createObjectFile((*buffer)->getMemBufferRef());
    if (!object)
      return wrong(path, object.takeError());

    // Each section of an ELF object starts at 0, so there an address needs its section.
    bool sections = (*object)->isELF() && (*object)->isRelocatableObject();
    bool arm = (*object)->getArch() == Triple::aarch64;
    std::map<std::pair<uint64_t, uint64_t>, StringRef> symbols;
    for (const SymbolRef &symbol : (*object)->symbols()) {
      auto type = symbol.getType();
      auto section = symbol.getSection();
      auto address = symbol.getAddress();
      auto name = symbol.getName();
      if (type && section && address && name) {
        if (*type == SymbolRef::ST_Function && *section != (*object)->section_end())
          symbols[{sections ? (*section)->getIndex() : 0, *address}] = *name;
        continue;
      }
      consumeError(joinErrors(joinErrors(type.takeError(), section.takeError()), joinErrors(address.takeError(), name.takeError())));
    }
    std::map<uint64_t, std::pair<uint64_t, StringRef>> texts;
    for (const SectionRef &section : (*object)->sections()) {
      if (!section.isText())
        continue;
      auto bytes = section.getContents();
      if (!bytes)
        return wrong(path, bytes.takeError());
      texts[sections ? section.getIndex() : section.getAddress()] = {section.getAddress(), *bytes};
    }
    auto codeOf = [&](const DWARFAddressRange &range) -> ArrayRef<uint8_t> {
      auto after = texts.upper_bound(sections ? range.SectionIndex : range.LowPC);
      if (after == texts.begin())
        return {};
      auto [start, bytes] = std::prev(after)->second;
      if (range.LowPC < start || range.HighPC > start + bytes.size() || range.HighPC <= range.LowPC)
        return {};
      return arrayRefFromStringRef(bytes.substr(range.LowPC - start, range.HighPC - range.LowPC));
    };

    Error faults = Error::success();
    auto fault = [&](Error error) { faults = joinErrors(std::move(faults), std::move(error)); };
    auto context = DWARFContext::create(**object, DWARFContext::ProcessDebugRelocations::Process, nullptr, "", fault, fault);
    for (auto &unit : context->compile_units()) {
      const DWARFDebugLine::LineTable *lines = context->getLineTableForUnit(unit.get());
      if (!lines)
        continue;
      for (DWARFDie die : unit->getUnitDIE(false).children()) {
        if (die.getTag() != dwarf::DW_TAG_subprogram)
          continue;
        auto ranges = die.getAddressRanges();
        if (!ranges) {
          fault(ranges.takeError());
          continue;
        }
        for (const DWARFAddressRange &whole : *ranges) {
          auto symbol = symbols.find({sections ? whole.SectionIndex : 0, whole.LowPC});
          ArrayRef<uint8_t> code = codeOf(whole);
          if (symbol != symbols.end() && !code.empty() && (keepsAll || kept.contains(symbol->second)))
            function(die, *lines, symbol->second, whole, code, arm);
        }
      }
    }
    return faults ? wrong(path, std::move(faults)) : true;
  }

  bool functionsFrom(StringRef path) {
    auto buffer = MemoryBuffer::getFile(path);
    if (!buffer)
      return wrong(path, errorCodeToError(buffer.getError()));
    SmallVector<StringRef> rows;
    (*buffer)->getBuffer().split(rows, '\n', -1, false);
    for (StringRef row : rows) {
      SmallVector<StringRef> fields;
      uint32_t line;
      row.split(fields, '\t');
      if (fields.size() == 4 && !fields[3].getAsInteger(10, line))
        places[fields[0].str()] = {fields[1].str(), fields[2].str(), line};
    }
    return true;
  }

  bool keptFrom(StringRef path) {
    auto binary = createBinary(path);
    if (!binary)
      return wrong(path, binary.takeError());
    auto *program = dyn_cast<ObjectFile>(binary->getBinary());
    if (!program)
      return true;
    keepsAll = false;
    for (const SymbolRef &symbol : program->symbols()) {
      if (auto name = symbol.getName())
        kept.insert(*name);
      else
        consumeError(name.takeError());
    }
    return true;
  }
};

void put32(std::string &out, uint32_t value) {
  char bytes[4];
  write32le(bytes, value);
  out.append(bytes, 4);
}

void putGroups(std::string &out, uint64_t value) {
  raw_string_ostream stream(out);
  encodeULEB128(value, stream);
}

// A small difference takes one byte, up or down.
void putDifference(std::string &out, uint32_t value, uint32_t before) {
  int64_t difference = int64_t(value) - int64_t(before);
  putGroups(out, difference < 0 ? uint64_t(-difference) * 2 - 1 : uint64_t(difference) * 2);
}

// Each step can be undone, so a table with one word changed never has the same check.
uint64_t checkOf(const uint8_t *table, size_t size) {
  uint64_t check = 1469598103934665603;
  for (size_t at = 0; at + 8 <= size; at += 8) {
    check = (check ^ (at == CheckAt ? 0 : read64le(table + at))) * 1099511628211;
    check ^= check >> 29;
  }
  return check;
}

// Only the nodes that an entry leads to are written, still each one after the one around it.
std::vector<uint32_t> usedNodes(Reader &reader) {
  std::vector<uint32_t> fresh(reader.nodes.size(), 0);
  for (auto &[symbol, function] : reader.found)
    for (const Piece &piece : function.pieces)
      for (uint32_t node = piece.node; node && !fresh[node]; node = reader.nodes[node].around)
        fresh[node] = 1;
  std::vector<Node> nodes{Node{0, 0, 0}};
  for (size_t i = 1; i < fresh.size(); i++) {
    if (!fresh[i])
      continue;
    Node node = reader.nodes[i];
    fresh[i] = nodes.size();
    nodes.push_back({fresh[node.around], node.line, node.function});
  }
  reader.nodes = std::move(nodes);
  return fresh;
}

void write(Reader &reader, LineTable &made) {
  std::vector<uint32_t> fresh = usedNodes(reader);
  std::string slots, nodes, functions, entries, texts;
  std::map<std::string, uint32_t> known;
  auto text = [&](const std::string &wanted) {
    auto [at, first] = known.try_emplace(wanted, texts.size());
    if (first)
      texts += wanted + '\0';
    return at->second;
  };
  for (auto &[symbol, function] : reader.found) {
    put32(slots, NoAddress);
    put32(slots, entries.size());
    made.names.push_back(symbol);
    putGroups(entries, function.size);
    putGroups(entries, function.pieces.size());
    Piece last{0, 0, 0};
    for (Piece piece : function.pieces) {
      piece.node = fresh[piece.node];
      putGroups(entries, piece.at - last.at);
      putDifference(entries, piece.node, last.node);
      putDifference(entries, piece.line, last.line);
      last = piece;
    }
  }
  for (const Node &node : reader.nodes) {
    uint32_t line = std::min<uint32_t>(node.line, UINT16_MAX);
    put32(nodes, node.around | (line & 255) << 24);
    put32(nodes, line >> 8 | node.function << 8);
  }
  for (const Place &place : reader.functions) {
    put32(functions, text(place.name));
    put32(functions, text(place.file));
    put32(functions, place.line);
  }
  uint32_t nodesAt = HeaderBytes + slots.size(), functionsAt = nodesAt + nodes.size();
  uint32_t entriesAt = functionsAt + functions.size(), textsAt = entriesAt + entries.size();
  texts.resize(alignTo(textsAt + texts.size(), 8) - textsAt);
  made.bytes = "zysuline";
  for (uint32_t number : {Version, uint32_t(textsAt + texts.size()), 0u, 0u, 0u, nodesAt, uint32_t(reader.nodes.size()), functionsAt,
                          uint32_t(reader.functions.size()), entriesAt, textsAt, 0u})
    put32(made.bytes, number);
  made.bytes += slots + nodes + functions + entries + texts;
}

} // namespace

bool linesRead(StringRef functions, StringRef kept, ArrayRef<const char *> files, LineTable &made, std::string &said) {
  Reader reader(said);
  if (!reader.functionsFrom(functions) || (!kept.empty() && !reader.keptFrom(kept)))
    return false;
  for (const char *file : files)
    if (!reader.file(file))
      return false;
  write(reader, made);
  return true;
}

bool linesPlaced(StringRef program, StringRef names, std::string &said) {
  auto wrong = [&](const Twine &why) {
    said = ("error: " + program + ": " + why + "\n").str();
    return false;
  };
  auto buffer = WritableMemoryBuffer::getFile(program);
  auto listed = MemoryBuffer::getFile(names);
  if (!buffer || !listed)
    return wrong("cannot be read");
  auto object = ObjectFile::createObjectFile((*buffer)->getMemBufferRef());
  if (!object)
    return wrong(toString(object.takeError()));

  uint64_t address = 0, offset = 0, size = 0;
  for (const SectionRef &section : (*object)->sections()) {
    auto name = section.getName();
    auto bytes = section.getContents();
    if (name && bytes) {
      if (*name == "__zysu_lines" || *name == ".zysu.lines") {
        address = section.getAddress();
        size = bytes->size();
        offset = bytes->data() - (*buffer)->getBufferStart();
      }
      continue;
    }
    consumeError(joinErrors(name.takeError(), bytes.takeError()));
  }
  uint8_t *table = reinterpret_cast<uint8_t *>((*buffer)->getBufferStart()) + offset;
  SmallVector<StringRef> symbols;
  (*listed)->getBuffer().split(symbols, '\n', -1, false);
  size_t changed = HeaderBytes + symbols.size() * 8;
  if (size < changed || memcmp(table, "zysuline", 8) || read32le(table + 12) != size)
    return wrong("the table of the lines is not in it");

  StringMap<uint64_t> addresses;
  for (const SymbolRef &symbol : (*object)->symbols()) {
    auto name = symbol.getName();
    auto at = symbol.getAddress();
    if (name && at)
      addresses[*name] = *at;
    else
      consumeError(joinErrors(name.takeError(), at.takeError()));
  }
  std::vector<std::pair<int32_t, uint32_t>> slots;
  uint32_t placed = 0;
  for (size_t i = 0; i < symbols.size(); i++) {
    int64_t distance = int64_t(addresses.lookup(symbols[i])) - int64_t(address);
    bool here = addresses.lookup(symbols[i]) != 0 && isInt<32>(distance);
    placed += here;
    slots.push_back({here ? int32_t(distance) : int32_t(NoAddress), read32le(table + HeaderBytes + i * 8 + 4)});
  }
  llvm::sort(slots);
  for (size_t i = 0; i < slots.size(); i++) {
    write32le(table + HeaderBytes + i * 8, slots[i].first);
    write32le(table + HeaderBytes + i * 8 + 4, slots[i].second);
  }
  write32le(table + PlacedAt, placed);
  write64le(table + CheckAt, checkOf(table, size));

  int file;
  if (std::error_code error = sys::fs::openFileForReadWrite(program, file, sys::fs::CD_OpenExisting, sys::fs::OF_None))
    return wrong(error.message());
  raw_fd_ostream out(file, true);
  out.pwrite(reinterpret_cast<char *>(table), changed, offset);
  out.close();
  if (out.has_error()) {
    std::error_code error = out.error();
    out.clear_error();
    return wrong(error.message());
  }
  said = std::to_string(offset) + " " + std::to_string(changed);
  return true;
}
