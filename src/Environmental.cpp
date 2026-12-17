#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <span>
#include <string>
#include <unordered_map>
#include "Environmental.h"

#pragma comment(lib, "advapi32.lib")

namespace Environment {
namespace fs = std::filesystem;
namespace {
using Bytes = std::vector<uint8_t>;
using View = std::span<const uint8_t>;

uint32_t U16(View b, size_t i) { return b[i] | (b[i+1] << 8); }
uint32_t U32(View b, size_t i) { return U16(b,i) | (U16(b,i+2) << 16); }

struct Entry { uint64_t offset, length; };

// The PC edition stores packages as nested, uncompressed ZIP entries. Only
// read the directories and the requested glyphs, never the entire game file.
class Archive {
    std::ifstream file;
public:
    explicit Archive(const fs::path& path) : file(path, std::ios::binary) {}
    Bytes Read(Entry entry) {
        if (!entry.length || entry.length > 16*1024*1024) return {};
        file.clear();
        file.seekg(entry.offset);
        Bytes data(entry.length);
        if (!file.read(reinterpret_cast<char*>(data.data()), entry.length)) return {};
        return data;
    }
    Entry Root() {
        file.seekg(0, std::ios::end);
        auto end = file.tellg();
        return {0, end > 0 ? uint64_t(end) : 0};
    }
    template<class Visitor>
    void Visit(Entry zip, Visitor visit) {
        if (zip.length < 22) return;
        auto end = Read({zip.offset + zip.length - 22,22});
        if (end.empty() || U32(end,0) != 0x06054b50) return;
        uint32_t size = U32(end,12), offset = U32(end,16);
        if (uint64_t(offset) + size > zip.length) return;
        auto table = Read({zip.offset + offset,size});
        for (size_t i = 0; i+46 <= table.size();) {
            if (U32(table,i) != 0x02014b50) return;
            size_t n = U16(table,i+28);
            size_t next = i + 46 + n + U16(table,i+30) + U16(table,i+32);
            if (next > table.size()) return;
            uint64_t loc = U32(table,i+42), length = U32(table,i+24);
            std::string_view name(reinterpret_cast<char*>(table.data()+i+46), n);
            if (U16(table,i+10) == 0 && loc+30 <= zip.length &&
                (name.ends_with(".pkg") || (name.starts_with("env_") && name.ends_with(".texture")))) {
                auto local = Read({zip.offset+loc,30});
                if (local.empty() || U32(local,0) != 0x04034b50) return;
                loc += 30 + U16(local,26) + U16(local,28);
                if (loc + length <= zip.length) visit(name, Entry{zip.offset+loc,length});
            }
            i = next;
        }
    }
};

// A Witness header precedes one raw LZ4 block. Bound both input and output
// to the expected 256px DXT1 glyph, including its smaller mip levels.
Bytes Unpack(View src) {
    constexpr size_t size = 43736;
    if (src.size() < 12 || U32(src,0) != 0) return {};
    if (U16(src,4) == 0 && src.size() == 12+size) return {src.begin()+12,src.end()};
    if (U16(src,4) != 1 || U32(src,8) != size) return {};
    Bytes data;
    data.reserve(size);
    size_t i = 12;
    auto length = [&](size_t n) {
        if (n == 15) {
            while (i < src.size()) {
                uint8_t b = src[i++];
                n += b;
                if (b < 255) break;
            }
        }
        return n;
    };
    while (i < src.size()) {
        uint8_t token = src[i++];
        size_t n = length(token >> 4);
        if (n > src.size()-i || n > size-data.size()) return {};
        data.insert(data.end(),src.begin()+i,src.begin()+i+n);
        i += n;
        if (i == src.size()) break;
        if (i+2 > src.size()) return {};
        size_t back = U16(src,i);
        i += 2;
        n = length(token & 15)+4;
        if (!back || back > data.size() || n > size-data.size()) return {};
        while (n--) data.push_back(data[data.size()-back]);
    }
    if (data.size() != size) return {};
    return data;
}

std::vector<uint32_t> Decode(View data) {
    if (data.size() < 32+32768 || U16(data,0) != 256 || U16(data,2) != 256 ||
        U32(data,28) != 0x31545844) return {};
    std::vector<uint32_t> pixels(iconSize*iconSize);
    // The glyphs are monochrome. Use the green channel of RGB565 as
    // coverage, flip vertically, and average each 2x2 group once at load.
    for (int y = 0; y < 256; y += 4) for (int x = 0; x < 256; x += 4) {
        size_t i = 32 + (y/4*64 + x/4)*8;
        uint32_t a = U16(data,i), b = U16(data,i+2), codes = U32(data,i+4);
        auto green = [](uint32_t v) { return ((v >> 5) & 63)*255/63; };
        uint32_t p = green(a), q = green(b);
        uint32_t colors[] = {p, q, a>b ? (2*p+q)/3 : (p+q)/2, a>b ? (p+2*q)/3 : 0};
        for (int k = 0; k < 16; ++k) {
            int row = iconSize-1-(y+k/4)/2, col = (x+k%4)/2;
            pixels[row*iconSize+col] += colors[codes & 3];
            codes >>= 2;
        }
    }
    for (auto& v : pixels) v = ((v+2)/4)*0x01010101u;
    return pixels;
}

fs::path Variable(const wchar_t* name) {
    wchar_t value[32768];
    auto n = GetEnvironmentVariableW(name,value,DWORD(std::size(value)));
    return n && n < std::size(value) ? fs::path(value) : fs::path{};
}

// The game opens data-pc.zip exclusively. Keep only the decoded monochrome
// coverage locally so that the viewer also works when launched after the game.
constexpr size_t glyphPixels = iconSize * iconSize;
constexpr size_t cacheSize = total * (4 + glyphPixels) + 4;

fs::path CachePath() {
    auto root = Variable(L"LOCALAPPDATA");
    return root.empty() ? root : root/L"WitnessMap"/L"glyphs-v1.bin";
}

uint32_t Checksum(View bytes) {
    uint32_t sum = 2166136261u;
    for (auto b : bytes) sum = (sum ^ b) * 16777619u;
    return sum;
}

std::shared_ptr<const Glyphs> ReadCache(const fs::path& path) {
    if (path.empty()) return {};
    Archive file(path);
    auto entry = file.Root();
    if (entry.length != cacheSize) return {};
    auto bytes = file.Read(entry);
    if (bytes.size() != cacheSize ||
        U32(bytes,cacheSize-4) != Checksum(View(bytes).first(cacheSize-4))) return {};
    auto icons = std::make_shared<Glyphs>();
    size_t pos = 0;
    for (int i = 0; i < total; ++i) {
        if (U32(bytes,pos) != uint32_t(reports[i].id)) return {};
        pos += 4;
        auto& icon = (*icons)[i];
        icon.resize(glyphPixels);
        for (auto& pixel : icon) pixel = bytes[pos++] * 0x01010101u;
    }
    return icons;
}

void WriteCache(const fs::path& path, const Glyphs& icons) {
    if (path.empty()) return;
    Bytes bytes;
    bytes.reserve(cacheSize);
    auto append = [&](uint32_t n) {
        for (int k = 0; k < 32; k += 8) bytes.push_back(uint8_t(n >> k));
    };
    for (int i = 0; i < total; ++i) {
        append(reports[i].id);
        for (uint32_t pixel : icons[i]) bytes.push_back(uint8_t(pixel >> 24));
    }
    append(Checksum(bytes));
    std::error_code ec;
    fs::create_directories(path.parent_path(),ec);
    if (ec) return;
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp,std::ios::binary | std::ios::trunc);
    if (!out) return;
    out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    out.close();
    if (!out || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
        fs::remove(temp,ec);
}
} // namespace

fs::path DefaultArchive() {
    wchar_t steam[1024];
    DWORD bytes = sizeof steam;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath",
            RRF_RT_REG_SZ,nullptr,steam,&bytes) == ERROR_SUCCESS) {
        fs::path archive = fs::path(steam)/L"steamapps/common/The Witness/data-pc.zip";
        std::error_code ec;
        if (fs::is_regular_file(archive,ec)) return archive;
    }
    auto path = Variable(L"ProgramFiles(x86)");
    return path.empty() ? path : path/L"Steam/steamapps/common/The Witness/data-pc.zip";
}

std::shared_ptr<const Glyphs> LoadGlyphs(const fs::path& archive) {
    auto cache = CachePath();
    if (auto icons = ReadCache(cache)) return icons;
    Archive zip(archive);
    if (!zip.Root().length) return {};
    auto icons = std::make_shared<Glyphs>();
    std::unordered_map<std::string,int> names;
    for (int i=0; i<total; ++i) names.emplace("env_" + std::string(reports[i].texture) + ".texture",i);
    auto load = [&](std::string_view name, Entry e) {
        auto it = names.find(std::string(name));
        if (it != names.end() && e.length <= 65536)
            (*icons)[it->second] = Decode(Unpack(zip.Read(e)));
    };
    zip.Visit(zip.Root(), [&](std::string_view name, Entry e) {
        if (name.ends_with(".pkg")) zip.Visit(e,load);
        else load(name,e);
    });
    for (const auto& icon : *icons) {
        if (icon.size() != glyphPixels ||
            std::none_of(icon.begin(),icon.end(),[](uint32_t pixel) { return pixel != 0; })) return {};
    }
    WriteCache(cache,*icons);
    return icons;
}

// Version 18 stores changes relative to the base game. Untouched reports
// can be absent. Accept the result only when the save's solved count agrees.
bool ReadCampaign(const fs::path& path, Progress& result) {
    Archive save(path);
    auto data = save.Read(save.Root());
    if (data.size()<100 || U32(data,0)!=18 || U32(data,37)!=total) return false;
    uint32_t expected = U32(data,33);
    if (expected > total) return false;
    std::unordered_map<uint32_t,int> index;
    for (int i=0; i<total; ++i) index.emplace(reports[i].id+1,i);
    Progress progress;
    progress.fill(Status::Unsolved);
    uint32_t solved = 0;
    for (size_t i=100; i+14<=data.size(); ++i) {
        if (data[i+4]!=34 || data[i+9]!=3) continue; // Obelisk_Report, entity flags
        auto it = index.find(U32(data,i));
        if (it == index.end()) continue;
        if (U32(data,i+5)==2 && i+16<=data.size() && data[i+14]==0x15 && data[i+15]==1) {
            auto& value = progress[it->second];
            if (value != Status::Solved) ++solved;
            value = Status::Solved;
        }
    }
    if (solved != expected) return false;
    result = progress;
    return true;
}

bool ReadLatest(Progress& result) {
    auto root = Variable(L"APPDATA");
    if (root.empty()) return false;
    fs::path latest;
    std::error_code ec;
    fs::file_time_type newest = fs::file_time_type::min();
    for (fs::directory_iterator it(root/L"The Witness",ec), end; !ec && it!=end; it.increment(ec)) {
        if (it->path().extension()!=L".witness_campaign" || !it->is_regular_file(ec)) continue;
        auto time = it->last_write_time(ec);
        if (!ec && time > newest) {
            newest = time;
            latest = it->path();
        }
    }
    return !ec && !latest.empty() && ReadCampaign(latest,result);
}
} // namespace Environment
