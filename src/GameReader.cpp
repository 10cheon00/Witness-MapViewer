#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>
#include "GameReader.h"
#include "Panels.h"

using namespace std::chrono_literals;

GameReader::~GameReader() {
    if (process) CloseHandle(process);
}

template<class T>
bool GameReader::Read(uintptr_t address, T& value) const {
    return ReadProcessMemory(process, reinterpret_cast<const void*>(address), &value, sizeof value, nullptr) != 0;
}

Connection GameReader::Connect() {
    if (process && WaitForSingleObject(process, 0) != WAIT_TIMEOUT) {
        CloseHandle(process);
        process = nullptr;
        globals = lastManager = loadOffset = solvedOffset = 0;
    }
    if (!process) {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return Connection::Unavailable;
        PROCESSENTRY32W entry{sizeof entry};
        DWORD pid = 0;
        for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) {
            if (_wcsicmp(entry.szExeFile, L"witness64_d3d11.exe") == 0) {
                pid = entry.th32ProcessID;
                break;
            }
        }
        CloseHandle(snapshot);
        if (!pid) return Connection::Waiting;
        process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | SYNCHRONIZE, FALSE, pid);
        if (!process) return Connection::AccessDenied;
    }
    if (!globals && !FindLayout()) return Connection::Unavailable;
    return Connection::Live;
}

// Locate the three fields used by the original game's panel and loading checks.
// Keep offsets local until the entire layout is known.
bool GameReader::FindLayout() {
    HMODULE mainModule{};
    DWORD bytes = 0;
    MODULEINFO module{};
    if (!EnumProcessModules(process, &mainModule, sizeof mainModule, &bytes) || !mainModule ||
        !GetModuleInformation(process, mainModule, &module, sizeof module)) return false;
    const auto base = reinterpret_cast<uintptr_t>(module.lpBaseOfDll);
    constexpr size_t chunk = 64 * 1024;
    std::vector<BYTE> buffer(chunk + 64);
    uintptr_t managerPtr = 0;
    int load = 0, solved = 0;
    for (size_t offset = 0; offset < module.SizeOfImage; offset += chunk) {
        const size_t length = std::min(buffer.size(), module.SizeOfImage - offset);
        if (length < 32 || !ReadProcessMemory(process, reinterpret_cast<void*>(base + offset),
            buffer.data(), length, nullptr)) continue;

        auto find = [&](std::initializer_list<BYTE> bytes, int field, auto& result) {
            if (result) return;
            auto start = buffer.begin() + 1;
            auto end = buffer.begin() + length;
            auto it = std::search(start, end, bytes.begin(), bytes.end());
            if (it == end || end - it < field + 4) return;
            int value;
            std::memcpy(&value, &it[field], sizeof value);
            if constexpr (std::is_same_v<decltype(result), uintptr_t&>)
                result = base + offset + (it - buffer.begin()) + field + 4 + value;
            else if (value >= 4 && value < 0x10000)
                result = value;
        };
        find({0x74,0x41,0x48,0x85,0xC0,0x74,0x04,0x48,0x8B,0x48,0x10}, 0x14, managerPtr);
        find({0x01,0x00,0x00,0x66,0xC7,0x87}, -1, load);
        find({0x84,0xC0,0x74,0x19,0x0F,0x2F,0xB7}, 7, solved);
        if (managerPtr && load && solved) {
            globals = managerPtr;
            loadOffset = load;
            solvedOffset = solved;
            return true;
        }
    }
    return false;
}

bool GameReader::Ready(uintptr_t& manager, uintptr_t& entities) const {
    int count;
    BYTE loading;
    return Read(globals, manager) && manager &&
        Read(manager + 0x10, count) && count >= 400000 &&
        Read(manager + loadOffset - 4, loading) && !loading &&
        Read(manager + 0x18, entities) && entities;
}

bool GameReader::Entity(uintptr_t entities, int id, uintptr_t& address, Position& position) const {
    int actual;
    return Read(entities + 8ull * id, address) && address &&
        Read(address + 0x10, actual) && actual == id + 1 &&
        Read(address + 0x24, position) &&
        std::all_of(position.begin(), position.end(), [](float n) { return std::isfinite(n); });
}

void GameReader::ReadPanels(uintptr_t entities) {
    std::vector<Panel> remaining;
    unknown = 0;
    for (const auto& [id, name] : PANELS) {
        uintptr_t address;
        Position position;
        struct { float target; int everSolved; } solved;
        if (!Entity(entities, id, address, position) || !Read(address + solvedOffset, solved)) {
            ++unknown;
            continue;
        }
        if (solved.everSolved || solved.target == 1.f) continue;
        if (position == Position{}) ++unknown;
        else remaining.push_back({id, name, position});
    }
    if (!panels || remaining != *panels)
        panels = std::make_shared<const std::vector<Panel>>(std::move(remaining));
}

void GameReader::LoadEnvironment() {
    if (environment.glyphs) return;
    const auto now = std::chrono::steady_clock::now();
    if (now < nextGlyphAttempt) return;
    nextGlyphAttempt = now + 3s;
    if (process) {
        wchar_t exe[32768];
        DWORD size = DWORD(std::size(exe));
        if (QueryFullProcessImageNameW(process,0,exe,&size))
            gameArchive = std::filesystem::path(exe).parent_path()/L"data-pc.zip";
    }
    // Remember custom Steam library paths across disconnects. The game
    // releases its exclusive archive lock only after it has exited.
    if (gameArchive.empty()) gameArchive = Environment::DefaultArchive();
    environment.glyphs = Environment::LoadGlyphs(gameArchive);
}

void GameReader::ReadReports(uintptr_t entities) {
    using Environment::Status;
    for (int i = 0; i < Environment::total; ++i) {
        const int id = Environment::reports[i].id;
        auto& result = environment.progress[i];
        result = Status::Unknown;
        uintptr_t address;
        Position position;
        int lit;
        // Obelisk_Report has its own lit flag, independent of panel progress.
        if (Entity(entities,id,address,position) && Read(address+0xD8,lit) && (lit==0 || lit==1))
            result = lit ? Status::Solved : Status::Unsolved;
    }
}

MapState GameReader::Poll() {
    auto status = Connect();
    if (status == Connection::Waiting && !checkedSave) nextGlyphAttempt = {};
    LoadEnvironment();
    if (process) checkedSave = false;
    auto offline = [&](Connection reason) {
        panels.reset();
        if (reason != Connection::Waiting || !checkedSave) {
            environment.progress.fill(Environment::Status::Unknown);
            environment.fromSave = false;
            if (reason == Connection::Waiting) {
                environment.fromSave = Environment::ReadLatest(environment.progress);
                checkedSave = true;
            }
        }
        MapState state{reason};
        state.environment = environment;
        return state;
    };
    if (status != Connection::Live) return offline(status);
    uintptr_t manager, entities;
    if (!Ready(manager, entities)) return offline(Connection::Loading);

    auto now = std::chrono::steady_clock::now();
    if (!panels || manager != lastManager || now >= nextScan) {
        ReadPanels(entities);
        environment.fromSave = false;
        ReadReports(entities);
        lastManager = manager;
        nextScan = now + 1s;
    }
    MapState state{Connection::Live, {}, panels, std::size(PANELS), unknown, environment};
    uintptr_t address;
    Position player;
    if (Entity(entities, 0x1E465, address, player) && player != Position{}) state.player = player;

    // Discard a sample if a save was loaded while we were reading.
    uintptr_t after, table;
    if (!Ready(after, table) || after != manager || table != entities) return offline(Connection::Loading);
    return state;
}
