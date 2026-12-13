#include "extremis/resources/game_lab.h"

#include "resource_io.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace game_lab {
namespace {

using Bytes = std::vector<std::uint8_t>;
constexpr std::size_t sectorCountOffset = 0x12;
constexpr std::size_t levelHeaderSize = sectorCountOffset + 2;
constexpr std::size_t sectorEntrySize = 6;

class Reader {
public:
    Reader(const Bytes& bytes, std::size_t begin,
           std::size_t end, std::string context)
        : bytes_(bytes), position_(begin), end_(end), context_(std::move(context))
    {
        if (begin > end || end > bytes.size()) {
            throw std::runtime_error(context_ + ": invalid bounds");
        }
    }

    void require(std::size_t count) const
    {
        if (count > end_ - position_) {
            throw std::runtime_error(context_ + ": truncated data at byte " +
                                     std::to_string(position_));
        }
    }

    std::uint16_t u16()
    {
        require(2);
        const auto value = static_cast<std::uint16_t>(
            bytes_[position_] | (std::uint16_t(bytes_[position_ + 1]) << 8));
        position_ += 2;
        return value;
    }

    std::uint32_t u32()
    {
        const std::uint32_t low = u16();
        return low | (std::uint32_t(u16()) << 16);
    }

    // Check the whole fixed-width table before allocating or decoding records.
    std::uint16_t recordCount(std::size_t stride)
    {
        const auto count = u16();
        require(std::size_t(count) * stride);
        return count;
    }

    std::vector<std::uint16_t> countedWords()
    {
        const auto count = recordCount(2);
        std::vector<std::uint16_t> words;
        words.reserve(count);
        for (unsigned i = 0; i < count; ++i) words.push_back(u16());
        return words;
    }

    std::size_t position() const { return position_; }
    std::size_t end() const { return end_; }
    const std::string& context() const { return context_; }

private:
    const Bytes& bytes_;
    std::size_t position_, end_;
    std::string context_;
};

std::vector<std::uint16_t> readConnectionStates(const Bytes& bytes,
                                              std::size_t begin, std::size_t end)
{
    Reader header(bytes, begin + 0x0a, end, "Connection state offset");
    const auto offset = header.u16();
    if (offset == 0) return {}; // Absent in older synthetic fixtures; infer no doors.
    if (offset < levelHeaderSize || offset > end - begin) {
        throw std::runtime_error("Invalid connection state table offset");
    }
    const auto nextOffset = header.u16(); // Following section at header +0x0c.
    if (nextOffset != 0 && (nextOffset <= offset || nextOffset > end - begin)) {
        throw std::runtime_error("Invalid connection state table boundary");
    }
    Reader table(bytes, begin + offset, nextOffset ? begin + nextOffset : end,
                 "Connection states");
    return table.countedWords();
}

Bytes readLab(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Cannot open GAME.LAB: " + path.string());
    }
    const auto size = file.tellg();
    if (size < 0 || static_cast<std::uintmax_t>(size) >
                        std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("Invalid GAME.LAB file size");
    }
    return extremis::resources::readContents(file, static_cast<std::size_t>(size), path,
                                               "Cannot read GAME.LAB");
}

// Offsets are relative to the table base. Bound the record by the next
// distinct offset without changing the order of the original indices.
std::size_t recordEnd(const std::vector<std::size_t>& sortedOffsets, std::size_t offset,
                      std::size_t base, std::size_t end)
{
    const auto next = std::upper_bound(sortedOffsets.begin(), sortedOffsets.end(), offset);
    return next == sortedOffsets.end() ? end : base + *next;
}

void readSectorGeometry(Reader& reader, Sector& sector, std::size_t sectorCount)
{
    const auto neighborCount = reader.recordCount(2);
    sector.neighbors.reserve(neighborCount);
    for (unsigned n = 0; n < neighborCount; ++n) {
        const auto neighbor = reader.u16();
        if (neighbor >= sectorCount) {
            throw std::runtime_error(reader.context() + ": invalid neighbor index");
        }
        sector.neighbors.push_back(neighbor);
    }
    const auto vertexCount = reader.recordCount(4);
    sector.vertices.reserve(vertexCount);
    for (unsigned n = 0; n < vertexCount; ++n) {
        sector.vertices.push_back({reader.u16(), reader.u16()});
    }
    const auto wallCount = reader.recordCount(8);
    sector.walls.reserve(wallCount);
    for (unsigned n = 0; n < wallCount; ++n) {
        Wall wall{reader.u16(), reader.u16(), reader.u16(), reader.u16()};
        if (!wall.verticesInRange(vertexCount)) {
            throw std::runtime_error(reader.context() + ": invalid wall vertex index");
        }
        sector.walls.push_back(wall);
    }
    const auto entityCount = reader.recordCount(8);
    sector.entitiesA.reserve(entityCount);
    for (unsigned n = 0; n < entityCount; ++n) {
        EntityA entity{reader.u16(), reader.u16(), reader.u16(), reader.u16()};
        if (entity.vertex >= vertexCount) {
            throw std::runtime_error(reader.context() + ": invalid entity vertex index");
        }
        sector.entitiesA.push_back(entity);
    }
}

void readPolygons(const Bytes& bytes, Reader& reader, Level& level, std::size_t sectorIndex)
{
    auto& sector = level.sectors[sectorIndex];
    const auto& context = reader.context();
    const auto polygonBase = reader.position();
    const auto polygonCount = reader.recordCount(2);
    const auto polygonTableSize = 2 + std::size_t(polygonCount) * 2;
    std::vector<std::size_t> offsets;
    offsets.reserve(polygonCount);
    for (unsigned n = 0; n < polygonCount; ++n) {
        const auto offset = reader.u16();
        if (offset < polygonTableSize || offset >= reader.end() - polygonBase) {
            throw std::runtime_error(context + ": invalid polygon offset at index " +
                                     std::to_string(n));
        }
        offsets.push_back(offset);
    }
    auto sortedOffsets = offsets;
    std::sort(sortedOffsets.begin(), sortedOffsets.end());
    // Original level 3 sector 18 aliases polygon indices 2/3 (LAB 0x5420).
    // EXE 0xf502..0xf50f indexes offsets directly: preserve both indices.
    sector.polygons.reserve(polygonCount);
    for (std::size_t n = 0; n < offsets.size(); ++n) {
        const auto polygonEnd = recordEnd(sortedOffsets, offsets[n], polygonBase, reader.end());
        Reader polygonReader(bytes, polygonBase + offsets[n], polygonEnd,
                             context + " polygon " + std::to_string(n));
        Polygon polygon{};
        const auto count = polygonReader.u16();
        polygonReader.require(std::size_t(count) * 2 + 4);
        polygon.vertices.reserve(count);
        for (unsigned v = 0; v < count; ++v) {
            const auto index = polygonReader.u16();
            if (index >= sector.vertices.size()) {
                // Shipped LAB 0x3be74: level 28, sector 14, polygon 3 has
                // [0,1,2,19] despite having only 17 vertices. Keep the table
                // index and connections, without inventing a fourth vertex.
                const bool originalException = level.zoneIndex == 27 && sectorIndex == 14 && n == 3 &&
                    sector.vertices.size() == 17 && count == 4 && v == 3 && index == 19 &&
                    polygon.vertices == std::vector<std::uint16_t>{0, 1, 2};
                if (!originalException) throw std::runtime_error(polygonReader.context() + ": invalid vertex index");
                polygon.vertices.clear();
                break;
            }
            polygon.vertices.push_back(index);
        }
        polygon.extra = polygonReader.u16();
        const auto connectionCount = polygonReader.recordCount(6);
        polygon.connections.reserve(connectionCount);
        for (unsigned c = 0; c < connectionCount; ++c) {
            PolygonConnection connection{polygonReader.u16(), polygonReader.u16(),
                                         polygonReader.u16()};
            if (connection.polygon >= polygonCount) {
                throw std::runtime_error(polygonReader.context() + ": invalid destination polygon");
            }
            polygon.connections.push_back(connection);
        }
        sector.polygons.push_back(std::move(polygon));
    }
}

std::size_t readSectors(const Bytes& bytes, std::size_t begin, std::size_t end, Level& level)
{
    Reader table(bytes, begin + sectorCountOffset, end, "Level 1 sector table");
    const auto sectorCount = table.recordCount(sectorEntrySize);
    const std::size_t tableEnd = levelHeaderSize + std::size_t(sectorCount) * sectorEntrySize;
    level.sectors.resize(sectorCount);
    std::vector<std::size_t> sectorOffsets;
    sectorOffsets.reserve(sectorCount);
    for (auto& sector : level.sectors) {
        sector.localOffset = table.u16();
        sector.gx = table.u16();
        sector.gy = table.u16();
        if (sector.localOffset < tableEnd || sector.localOffset >= end - begin) {
            throw std::runtime_error("Invalid sector offset");
        }
        sectorOffsets.push_back(sector.localOffset);
    }
    std::sort(sectorOffsets.begin(), sectorOffsets.end());
    if (std::adjacent_find(sectorOffsets.begin(), sectorOffsets.end()) != sectorOffsets.end()) {
        throw std::runtime_error("Duplicate sector offsets");
    }

    for (std::size_t i = 0; i < level.sectors.size(); ++i) {
        auto& sector = level.sectors[i];
        const auto sectorEnd = recordEnd(sectorOffsets, sector.localOffset, begin, end);
        Reader reader(bytes, begin + sector.localOffset, sectorEnd,
                      "Level " + std::to_string(level.zoneIndex + 1) + " sector " + std::to_string(i));
        readSectorGeometry(reader, sector, sectorCount);
        readPolygons(bytes, reader, level, i);
    }
    return tableEnd;
}

Header readDirectory(const Bytes& bytes)
{
    Header result{};
    Reader header(bytes, 0, bytes.size(), "Header");
    result.levelCount = header.u16();
    if (result.levelCount != 30) {
        throw std::runtime_error("GAME.LAB must contain 30 levels");
    }
    const std::size_t offsetCount = std::size_t(result.levelCount) + 1;
    header.require(offsetCount * 4);
    const std::size_t headerEnd = 2 + offsetCount * 4;
    result.offsets.reserve(offsetCount);
    for (std::size_t i = 0; i < offsetCount; ++i) {
        const auto offset = header.u32();
        if (offset < headerEnd || offset > bytes.size() ||
            (i > 0 && offset <= result.offsets.back())) {
            throw std::runtime_error("Invalid level offset at index " + std::to_string(i));
        }
        result.offsets.push_back(offset);
    }
    return result;
}

Level readBanks(const Bytes& bytes, const Header& header, unsigned zoneIndex)
{
    if (zoneIndex >= header.levelCount) throw std::runtime_error("Invalid level index");
    Reader banks(bytes, header.offsets[zoneIndex], header.offsets[zoneIndex + 1], "Level 1 banks");
    Level level{};
    level.palBank = banks.u16();
    level.dalleBank = banks.u16();
    level.objetBank = banks.u16();
    level.monsBank = banks.u16();
    level.zoneIndex = zoneIndex;
    return level;
}

void readAccessCode(const Bytes& bytes, std::size_t begin, std::size_t end,
                    std::size_t offset, Level& level)
{
    if (!offset) return;
    if (offset < levelHeaderSize || offset > end - begin - 2)
        throw std::runtime_error("Invalid zone access code offset");
    Reader code(bytes, begin + offset, end, "Zone access code");
    level.accessCode = code.u16();
    level.codeTargets = code.countedWords();
}

void readGenerators(const Bytes& bytes, std::size_t begin, std::size_t end,
                    std::size_t tableEnd, std::size_t generatorOffset, Level& level)
{
    if (!generatorOffset) return;
    std::size_t firstSector = end - begin;
    for (const auto& sector : level.sectors)
        firstSector = std::min<std::size_t>(firstSector, sector.localOffset);
    if (generatorOffset < tableEnd || generatorOffset >= firstSector)
        throw std::runtime_error("Invalid generator table offset");
    Reader generators(bytes, begin + generatorOffset, begin + firstSector, "Generator table");
    const auto count = generators.u16();
    if (count) {
        level.generatorHealth = generators.u16();
        generators.require(2u * count);
        level.generatorSectors.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            const auto sector = generators.u16();
            if (sector >= level.sectors.size()) throw std::runtime_error("Invalid generator sector");
            level.generatorSectors.push_back(sector);
        }
    }
}

void readTrailingOrigins(const Bytes& bytes, const Header& header, std::size_t tableEnd, Level& level)
{
    const auto begin = header.offsets[level.zoneIndex];
    const auto end = header.offsets[level.zoneIndex + 1];
    // The DOS bomb retains the source sector number after travel. Keep only
    // the pseudo-origin words reachable from a valid sector in this LAB.
    std::size_t maxSectors = level.sectors.size();
    for (unsigned zone = 0; zone < header.levelCount; ++zone) {
        const auto start = header.offsets[zone];
        const auto stop = header.offsets[zone + 1];
        if (stop - start >= levelHeaderSize) {
            const auto n = extremis::resources::littleEndian<2>(bytes, start + sectorCountOffset,
                                                                  "Truncated sector count");
            maxSectors = std::max<std::size_t>(maxSectors, n);
        }
    }
    Reader trailing(bytes, begin + tableEnd, end, "Cross-level bomb coordinates");
    for (auto i = level.sectors.size(); i < maxSectors && end - trailing.position() >= sectorEntrySize; ++i) {
        trailing.u16();
        level.trailingOrigins.push_back({trailing.u16(), trailing.u16()});
    }
}

struct TableRange {
    std::size_t begin, end;
};

// For routes and enemies, the next header word is the exclusive end
// of the table. Both offsets are relative to the start of the level.
std::optional<TableRange> readTableRange(Reader header, std::size_t levelStart,
                                         std::size_t directoryEnd, const char* error)
{
    const auto offset = header.u16();
    const auto limit = header.u16();
    if (offset == 0) return {};
    if (offset < directoryEnd || limit <= offset || limit > header.end() - levelStart)
        throw std::runtime_error(error);
    return TableRange{levelStart + offset, levelStart + limit};
}

void readRoutes(const Bytes& bytes, std::size_t begin, std::size_t end,
                std::size_t tableEnd, Level& level)
{
    const auto table = readTableRange({bytes, begin + 0x08, end, "Sector route offsets"},
                                      begin, tableEnd, "Invalid sector route table bounds");
    if (!table) return;
    Reader offsets(bytes, table->begin, table->end, "Sector routes");
    const auto directorySize = level.sectors.size() * 2;
    offsets.require(directorySize);
    for (auto& sector : level.sectors) {
        const auto offset = offsets.u16();
        if (offset < directorySize || offset >= table->end - table->begin)
            throw std::runtime_error("Invalid sector route offset");
        Reader links(bytes, table->begin + offset, table->end, "Sector route links");
        const auto count = links.recordCount(6);
        sector.routes.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            SectorRoute route{links.u16(), links.u16(), links.u16()};
            if (route.sector >= level.sectors.size()) throw std::runtime_error("Invalid sector route target");
            sector.routes.push_back(route);
        }
    }
}

void readEnemies(const Bytes& bytes, std::size_t begin, std::size_t end,
                 std::size_t tableEnd, Level& level)
{
    const auto table = readTableRange({bytes, begin + 0x0c, end, "Enemy table offset"},
                                      begin, tableEnd, "Invalid enemy table bounds");
    if (!table) return;
    Reader enemies(bytes, table->begin, table->end, "Enemies");
    const auto count = enemies.recordCount(28);
    level.enemies.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        EnemyRecord record{enemies.u16(), enemies.u16(), enemies.u16(), enemies.u16(),
            enemies.u16(), enemies.u16(), enemies.u16(), enemies.u16(),
            enemies.u16(), enemies.u16(), enemies.u16(), enemies.u16(),
            enemies.u16(), enemies.u16()};
        if (record.sector >= level.sectors.size())
            throw std::runtime_error("Invalid enemy sector");
        level.enemies.push_back(record);
    }
}
} // namespace

Level1 loadLevel1(const std::filesystem::path& path) { return loadLevel(path, 0); }

Level1 loadLevel(const std::filesystem::path& path, unsigned zoneIndex)
{
    const auto bytes = readLab(path);
    Level1 result{};
    result.header = readDirectory(bytes);
    auto& level = result.level;
    level = readBanks(bytes, result.header, zoneIndex);
    const std::size_t begin = result.header.offsets[zoneIndex];
    const std::size_t end = result.header.offsets[zoneIndex + 1];
    if (end - begin < levelHeaderSize) throw std::runtime_error("Truncated level 1 header");

    // EXTREMIS.EXE new-game template, file 0x1d8a0, loaded at 0x1de72.
    if (zoneIndex == 0) level.playerStart = PlayerStart{0, 300, 320, 180};
    level.connectionStates = readConnectionStates(bytes, begin, end);
    Reader offsets(bytes, begin + 0x0e, end, "Zone access code offset");
    readAccessCode(bytes, begin, end, offsets.u16(), level);
    const auto tableEnd = readSectors(bytes, begin, end, level);
    readGenerators(bytes, begin, end, tableEnd, offsets.u16(), level);
    readTrailingOrigins(bytes, result.header, tableEnd, level);
    readRoutes(bytes, begin, end, tableEnd, level);
    readEnemies(bytes, begin, end, tableEnd, level);
    return result;
}

std::vector<Level> loadBankTable(const std::filesystem::path& path)
{
    const auto bytes = readLab(path);
    const auto header = readDirectory(bytes);
    std::vector<Level> levels;
    levels.reserve(header.levelCount);
    for (unsigned i = 0; i < header.levelCount; ++i)
        levels.push_back(readBanks(bytes, header, i));
    return levels;
}

} // namespace game_lab
