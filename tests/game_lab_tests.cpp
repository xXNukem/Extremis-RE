#include "resource_fixture.h"
#include "test_check.h"
#include "extremis/resources/game_lab.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <vector>

namespace {
using extremis_test::Bytes;
using extremis_test::put16;
using extremis_test::put32;
using extremis_test::check;
using extremis_test::writeFixture;

void updateLevelOffsets(Bytes& bytes, std::uint32_t endOfFirstLevel)
{
    // The remaining 29 levels only have headers. Entry 30 points past the last one.
    for (unsigned i = 1; i <= 30; ++i)
        put32(bytes, 2 + i * 4, endOfFirstLevel + (i - 1) * 20);
}

Bytes fixture()
{
    // Entirely synthetic: one sector with one neighbor, vertex, wall and entity.
    Bytes bytes(126 + 100 + 29 * 20, 0);
    put16(bytes, 0, 30);
    put32(bytes, 2, 126);
    updateLevelOffsets(bytes, 126 + 100);
    put16(bytes, 126, 0x1234);
    put16(bytes, 126 + 0x12, 1);
    put16(bytes, 146, 26);
    put16(bytes, 148, 65000);
    put16(bytes, 150, 64000);
    put16(bytes, 152, 1); // neighbor count; neighbor 0
    put16(bytes, 156, 1); // vertex count
    put16(bytes, 158, 1000);
    put16(bytes, 160, 2000);
    put16(bytes, 162, 1); // wall count; both indices 0
    put16(bytes, 168, 0x4321); // wall type
    put16(bytes, 172, 1); // entity count; vertex 0
    put16(bytes, 176, 0x4007);
    put16(bytes, 178, 256);
    put16(bytes, 180, 7);
    put16(bytes, 182, 2); // Table B: two polygons, offsets relative to 182.
    put16(bytes, 184, 6);
    put16(bytes, 186, 20);
    for (const auto start : {188u, 202u}) {
        put16(bytes, start, 1); // One vertex: index 0.
        put16(bytes, start + 4, 0xabcd); // Unknown field.
        put16(bytes, start + 6, 1); // One connection.
        put16(bytes, start + 8, start == 188 ? 1 : 0);
        put16(bytes, start + 10, 1234);
        put16(bytes, start + 12, 5678);
    }
    return bytes;
}

void checkBankTable(const std::filesystem::path& path, const Bytes& valid)
{
    // A bank-only scan must not decode sector records or initialize a start.
    auto banksOnly = valid;
    put16(banksOnly, 146, 0xffff);
    put16(banksOnly, banksOnly.size() - 20 + 6, 0x1234);
    writeFixture(path, banksOnly);
    const auto banks = game_lab::loadBankTable(path);
    check(banks.size() == 30 && banks.front().palBank == 0x1234 &&
          banks.front().sectors.empty() && !banks.front().playerStart &&
          banks.back().zoneIndex == 29 && banks.back().monsBank == 0x1234,
          "Bank scan mixed up directory entries or loaded geometry");
}

Bytes checkAdjacentSections(const std::filesystem::path& path, const Bytes& valid)
{
    // Insert four adjacent sections between the directory and sector 0.
    auto sections = valid;
    sections.insert(sections.begin() + 152, 24, 0);
    updateLevelOffsets(sections, 250);
    put16(sections, 146, 50);
    put16(sections, 126 + 0x10, 26); // Generator count, health and sector.
    put16(sections, 152, 1);
    put16(sections, 154, 87);
    put16(sections, 126 + 0x08, 32); // Route table, relative link, count and waypoint.
    put16(sections, 158, 2);
    put16(sections, 160, 1);
    put16(sections, 164, 500);
    put16(sections, 166, 600);
    put16(sections, 126 + 0x0a, 42); // Empty connection state table.
    put16(sections, 126 + 0x0e, 44); // Access code and one target.
    put16(sections, 170, 321);
    put16(sections, 172, 1);
    put16(sections, 174, 13);
    writeFixture(path, sections);
    const auto level = game_lab::loadLevel1(path).level;
    check(level.generatorHealth == 87 && level.generatorSectors == std::vector<std::uint16_t>{0},
          "Generator table crossed its section boundary");
    const auto& routes = level.sectors.at(0).routes;
    check(routes.size() == 1 && routes.front().sector == 0 && routes.front().x == 500 &&
          routes.front().y == 600 && level.connectionStates.empty(),
          "Route offsets or connection states changed");
    check(level.accessCode == 321 && level.codeTargets == std::vector<std::uint16_t>{13},
          "Access code and targets not decoded together");
    return sections;
}

void checkEnemyRecords(const std::filesystem::path& path, const Bytes& valid)
{
    auto withEnemy = valid;
    withEnemy.insert(withEnemy.begin() + 226, 34, 0);
    updateLevelOffsets(withEnemy, 126 + 134);
    put16(withEnemy, 126 + 0x0c, 100);
    put16(withEnemy, 126 + 0x0e, 130);
    put16(withEnemy, 226, 1);
    put16(withEnemy, 228, 4);
    put16(withEnemy, 232, 6);
    put16(withEnemy, 248, 0x8000);
    writeFixture(path, withEnemy);
    const auto enemies = game_lab::loadLevel1(path).level.enemies;
    check(enemies.size() == 1 && enemies[0].health == 4 && enemies[0].state == 6 &&
          enemies[0].sprite == 0x8000, "Enemy record decoding failed");
    for (const bool badCount : {false, true}) {
        auto malformed = withEnemy;
        put16(malformed, badCount ? 226 : 236, 2);
        writeFixture(path, malformed);
        extremis_test::expectRejection([&] { game_lab::loadLevel1(path); },
                                       "Malformed enemy record accepted");
    }
}

Bytes checkConnectionStates(const std::filesystem::path& path, const Bytes& valid)
{
    auto withStates = valid;
    put16(withStates, 126 + 0x0a, 90);
    put16(withStates, 216, 2);
    put16(withStates, 218, 0);
    put16(withStates, 220, 0x0400);
    writeFixture(path, withStates);
    check(game_lab::loadLevel1(path).level.connectionStates ==
          std::vector<std::uint16_t>({0, 0x0400}), "Connection states decoding failed");
    return withStates;
}

void checkGeometry(const game_lab::Level1& data)
{
    const auto& sector = data.level.sectors.at(0);
    check(data.header.levelCount == 30 && data.level.palBank == 0x1234,
          "Header / little-endian decoding failed");
    check(sector.neighbors.size() == 1 && sector.walls.at(0).type == 0x4321,
          "Neighbor / wall decoding failed");
    check(sector.entitiesA.at(0).type == 0x4007 &&
          sector.entitiesA.at(0).param1 == 256 && sector.entitiesA.at(0).param2 == 7,
          "Entity decoding failed");
    check(std::uint32_t(sector.gx) + sector.vertices.at(0).x == 66000 &&
          std::uint32_t(sector.gy) + sector.vertices.at(0).y == 66000,
          "Global coordinates overflowed");
    check(sector.polygons.size() == 2 &&
          sector.polygons.at(0).vertices.at(0) == 0 &&
          sector.polygons.at(0).extra == 0xabcd &&
          sector.polygons.at(0).connections.at(0).polygon == 1 &&
          sector.polygons.at(0).connections.at(0).x == 1234 &&
          sector.polygons.at(0).connections.at(0).y == 5678 &&
          sector.polygons.at(1).connections.at(0).polygon == 0,
          "Polygon / connection decoding failed");
}

unsigned checkBounds(const std::filesystem::path& path, const Bytes& valid,
                     const Bytes& sections, const Bytes& withStates)
{
    unsigned rejected = 0;
    const auto reject = [&](const Bytes& bytes) {
        writeFixture(path, bytes);
        extremis_test::expectRejection([&] { game_lab::loadLevel1(path); },
                                       "Malformed fixture was accepted");
        ++rejected;
    };
    const auto rejectWord = [&](const Bytes& source, std::size_t offset, std::uint16_t value) {
        auto bytes = source;
        put16(bytes, offset, value);
        reject(bytes);
    };

    // Check the section-specific bounds before testing the full directory.
    for (const auto at : {156u, 158u, 162u, 172u})
        rejectWord(sections, at, 0xffff);
    rejectWord(withStates, 216, 0xffff);
    rejectWord(withStates, 126 + 0x0c, 94); // Table would overlap following section.
    rejectWord(withStates, 126 + 0x0a, 0xffff);
    // Every truncation inside the parsed header/sector must fail.
    for (std::size_t length = 0; length < 182; ++length) {
        reject(Bytes(valid.begin(), valid.begin() + length));
    }
    for (const auto at : {0u, 146u, 154u, 164u, 166u, 174u})
        rejectWord(valid, at, 0xffff);
    for (const auto at : {2u, 6u, 122u}) {
        auto bytes = valid;
        put32(bytes, at, 0xffffffff);
        reject(bytes);
    }
    auto bytes = valid;
    put32(bytes, 6, 181); // Sector records cross the level boundary.
    reject(bytes);
    bytes = valid;
    put32(bytes, 6, 126); // Repeated level offsets.
    reject(bytes);
    rejectWord(valid, 152, 0xffff); // Count exceeds sector bounds.
    for (const auto at : {182u, 184u, 188u, 190u, 194u, 196u})
        rejectWord(valid, at, 0xffff);

    bytes = valid;
    put16(bytes, 186, 6); // Two original indices may share one polygon record.
    writeFixture(path, bytes);
    const auto aliases = game_lab::loadLevel1(path).level.sectors.at(0).polygons;
    check(aliases.size() == 2 && aliases[0].vertices == aliases[1].vertices &&
          aliases[0].connections.at(0).polygon == aliases[1].connections.at(0).polygon,
          "Shared polygon records lost their original indices");
    rejectWord(valid, 184, 2);  // Offset points inside table B header.
    rejectWord(valid, 186, 18); // First record overlaps the next polygon.
    // Keep the file/header valid while truncating level 1's polygon records.
    for (unsigned end = 182; end < 216; ++end) {
        bytes = valid;
        put32(bytes, 6, end);
        reject(bytes);
    }
    // Unsorted, distinct offsets are valid; indices follow table order.
    bytes = valid;
    put16(bytes, 184, 20);
    put16(bytes, 186, 6);
    writeFixture(path, bytes);
    check(game_lab::loadLevel1(path).level.sectors.at(0).polygons.at(0)
              .connections.at(0).polygon == 0,
          "Unsorted polygon offset table failed");
    bytes = valid;
    put16(bytes, 182, 0); // A sector may have an empty table B.
    writeFixture(path, bytes);
    check(game_lab::loadLevel1(path).level.sectors.at(0).polygons.empty(),
          "Empty polygon table failed");
    return rejected;
}
} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2) return 1;
    const std::filesystem::path path = argv[1];
    try {
        game_lab::Level empty;
        check(empty.palBank == 0 && empty.dalleBank == 0 && empty.objetBank == 0 && empty.monsBank == 0,
              "An empty level must start with the same bank IDs as a value-initialized level");
        const auto valid = fixture();
        writeFixture(path, valid);
        const auto data = game_lab::loadLevel1(path);
        checkBankTable(path, valid);
        const auto sections = checkAdjacentSections(path, valid);
        checkEnemyRecords(path, valid);
        const auto withStates = checkConnectionStates(path, valid);
        checkGeometry(data);
        const auto rejected = checkBounds(path, valid, sections, withStates);
        std::filesystem::remove(path);
        std::cout << "Synthetic decoding passed; rejected " << rejected
                  << " malformed inputs.\n";
    } catch (const std::exception& error) {
        std::filesystem::remove(path);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
