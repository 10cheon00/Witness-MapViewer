#pragma once
#include "Environmental.h"
#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <cstdint>

using Position = std::array<float, 3>;

struct Panel {
    int id;
    std::string name;
    Position position;
    bool operator==(const Panel&) const = default;
};

enum class Connection { Waiting, Loading, AccessDenied, Unavailable, Live };

struct MapState {
    Connection status = Connection::Waiting;
    std::optional<Position> player;
    std::shared_ptr<const std::vector<Panel>> remaining;
    size_t total = 0;
    size_t unknown = 0;
    Environment::State environment;
    bool operator==(const MapState&) const = default;
};

// Owned by the polling thread. Only immutable snapshots cross into the UI.
class GameReader {
public:
    GameReader() = default;
    GameReader(const GameReader&) = delete;
    GameReader& operator=(const GameReader&) = delete;
    ~GameReader();
    MapState Poll();

private:
    void* process = nullptr;
    uintptr_t globals = 0, lastManager = 0;
    int loadOffset = 0, solvedOffset = 0;
    std::chrono::steady_clock::time_point nextScan{};
    std::shared_ptr<const std::vector<Panel>> panels;
    size_t unknown = 0;

    Environment::State environment;
    std::filesystem::path gameArchive;
    std::chrono::steady_clock::time_point nextGlyphAttempt{};
    bool checkedSave = false;
    void LoadEnvironment();
    void ReadReports(uintptr_t entities);
    Connection Connect();
    bool FindLayout();
    bool Ready(uintptr_t& manager, uintptr_t& entities) const;
    bool Entity(uintptr_t entities, int id, uintptr_t& address, Position& position) const;
    void ReadPanels(uintptr_t entities);
    template<class T> bool Read(uintptr_t address, T& value) const;
};
