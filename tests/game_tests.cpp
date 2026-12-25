#include "../src/game.hpp"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <set>

static std::unique_ptr<naval::Match> matchWithClearShips(const std::vector<int>& sizes, bool enemyFleet) {
    for (int attempt = 0; attempt < 200; ++attempt) {
        auto candidate = std::make_unique<naval::Match>(15);
        const auto& board = enemyFleet ? candidate->enemyBoard() : candidate->playerBoard();
        std::map<int, int> needed, available;
        for (const int wanted : sizes) ++needed[wanted];
        for (const auto& ship : board.ships) {
            bool clear = true;
            for (const auto cell : ship.cells)
                clear = clear && !(enemyFleet ? candidate->enemyFog(cell) : candidate->playerFog(cell));
            if (clear) ++available[ship.size];
        }
        bool allFound = true;
        for (const auto& item : needed)
            allFound = allFound && available[item.first] >= item.second;
        if (allFound) return candidate;
    }
    return nullptr;
}

static void verifyFleet(const naval::Board& board, int size, bool extended) {
    const std::vector<int> expected = extended
        ? std::vector<int>{5,4,4,3,3,3,2,2,2,2,1,1,1,1,1}
        : std::vector<int>{4,3,3,2,2,2,1,1,1,1};
    assert(board.ships.size() == expected.size());
    std::set<int> occupied;
    std::map<int, std::size_t> owner;
    for (std::size_t i = 0; i < board.ships.size(); ++i) {
        const auto& ship = board.ships[i];
        assert(ship.size == expected[i]);
        assert(static_cast<int>(ship.cells.size()) == ship.size);
        const bool horizontal = ship.cells.size() < 2 ||
            ship.cells.front().row == ship.cells.back().row;
        for (std::size_t j = 0; j < ship.cells.size(); ++j) {
            const auto p = ship.cells[j];
            assert(p.row >= 0 && p.col >= 0 && p.row < size && p.col < size);
            assert(board.cells[p.row][p.col] == 1);
            if (j > 0) {
                const auto prev = ship.cells[j - 1];
                assert(horizontal ? (p.row == prev.row && p.col == prev.col + 1)
                                  : (p.col == prev.col && p.row == prev.row + 1));
            }
            const int key = p.row * size + p.col;
            assert(occupied.insert(key).second);
            owner[key] = i;
        }
    }
    for (const auto& ship : board.ships) {
        for (const auto p : ship.cells) {
            for (int dr = -1; dr <= 1; ++dr) {
                for (int dc = -1; dc <= 1; ++dc) {
                    const int r = p.row + dr, c = p.col + dc;
                    if (r < 0 || c < 0 || r >= size || c >= size) continue;
                    if (r == p.row && c == p.col) continue;
                    const int neighbor = r * size + c;
                    if (owner.count(neighbor)) assert(owner.at(neighbor) == owner.at(p.row * size + p.col));
                }
            }
        }
    }
}

int main() {
    for (int iteration = 0; iteration < 40; ++iteration) {
        naval::Match classic(10);
        naval::Match extended(15);
        verifyFleet(classic.playerBoard(), 10, false);
        verifyFleet(classic.enemyBoard(), 10, false);
        verifyFleet(extended.playerBoard(), 15, true);
        verifyFleet(extended.enemyBoard(), 15, true);
    }


    // Manual placement rejects overlap, adjacency and out-of-bounds positions.
    naval::Match manual(10, true);
    assert(!manual.playerPlacementComplete());
    assert(manual.nextPlayerShipSize() == 4);
    assert(manual.remainingPlayerShips() == 10);
    assert(!manual.canPlacePlayerShip({8,8}, true));
    assert(manual.placePlayerShip({0,0}, true));
    assert(manual.nextPlayerShipSize() == 3);
    assert(!manual.canPlacePlayerShip({1,0}, true));
    assert(!manual.canPlacePlayerShip({0,3}, true));
    assert(manual.canPlacePlayerShip({3,0}, true));
    assert(manual.placePlayerShip({3,0}, true));
    assert(manual.remainingPlayerShips() == 8);
    manual.autoPlaceRemainingPlayerShips();
    assert(manual.playerPlacementComplete());
    verifyFleet(manual.playerBoard(), 10, false);

    naval::Match manualExtended(15, true);
    assert(manualExtended.nextPlayerShipSize() == 5);
    manualExtended.autoPlaceRemainingPlayerShips();
    assert(manualExtended.playerPlacementComplete());
    verifyFleet(manualExtended.playerBoard(), 15, true);

    // Network matches keep our outgoing shots separate from incoming enemy shots.
    naval::Match networkMatch(10, true);
    networkMatch.autoPlaceRemainingPlayerShips();
    networkMatch.networkSetEnemyFleet({{"4_0", 4}}, {});
    networkMatch.networkSetTurn(true);
    networkMatch.networkApplyPlayerShot({0, 0}, false, false, "", {}, false, false);
    assert(networkMatch.enemyHasShot({0, 0}));
    assert(!networkMatch.enemyHasShot({9, 9}));
    networkMatch.networkSetTurn(false);
    const auto incomingNetworkShot = networkMatch.networkReceiveShot({9, 9});
    assert(incomingNetworkShot.valid);
    assert(!networkMatch.enemyHasShot({9, 9}));

    // A mine triggered on the opponent's field grants the opponent three turns.
    naval::Match networkBonus(10, true);
    networkBonus.autoPlaceRemainingPlayerShips();
    networkBonus.networkSetEnemyFleet({{"4_0", 4}}, {});
    networkBonus.networkSetTurn(true);
    networkBonus.networkApplyPlayerShot({0, 0}, false, false, "", {}, false, true);
    assert(networkBonus.aiMineBonusTurns() == 3);
    naval::Cell opponentMiss{-1, -1};
    for (int r = 0; r < 10 && opponentMiss.row < 0; ++r)
        for (int c = 0; c < 10 && opponentMiss.row < 0; ++c)
            if (networkBonus.playerBoard().cells[r][c] == 0 && !networkBonus.playerFog({r,c}))
                opponentMiss = {r,c};
    assert(opponentMiss.row >= 0);
    networkBonus.networkSetTurn(false);
    const auto opponentMissResult = networkBonus.networkReceiveShot(opponentMiss);
    assert(opponentMissResult.valid && !opponentMissResult.hit);
    assert(!networkBonus.playerTurn() && networkBonus.aiMineBonusTurns() == 2);

    naval::Match extendedFog(15);
    assert(extendedFog.playerFogCount() == 12);
    assert(extendedFog.enemyFogCount() == 12);
    naval::Cell fogTarget{-1, -1};
    for (int r = 0; r < 15 && fogTarget.row < 0; ++r)
        for (int c = 0; c < 15 && fogTarget.row < 0; ++c)
            if (extendedFog.enemyFog({r, c})) fogTarget = {r, c};
    assert(fogTarget.row >= 0);
    const auto fogShot = extendedFog.playerShoot(fogTarget);
    assert(fogShot.valid && fogShot.fogAbsorbed && !fogShot.hit);
    assert(!extendedFog.enemyFog(fogTarget));
    assert(!extendedFog.playerTurn());
    assert(!extendedFog.playerHasShot(fogTarget));
    naval::Cell aiWater{-1, -1};
    for (int r = 0; r < 15 && aiWater.row < 0; ++r)
        for (int c = 0; c < 15 && aiWater.row < 0; ++c)
            if (extendedFog.playerBoard().cells[r][c] == 0 && !extendedFog.playerFog({r,c}))
                aiWater = {r,c};
    assert(aiWater.row >= 0);
    const auto aiTurn = extendedFog.aiShoot(aiWater);
    assert(aiTurn.valid && extendedFog.playerTurn());
    const auto retarget = extendedFog.playerShoot(fogTarget);
    assert(retarget.valid && !retarget.fogAbsorbed);


    auto mineTestPtr = matchWithClearShips({3}, true);
    assert(mineTestPtr != nullptr);
    auto& mineTest = *mineTestPtr;
    const naval::Ship* mineAwardShip = nullptr;
    for (const auto& ship : mineTest.enemyBoard().ships) if (ship.size == 3) {
        bool clearOfFog = true;
        for (const auto cell : ship.cells) clearOfFog = clearOfFog && !mineTest.enemyFog(cell);
        if (clearOfFog) { mineAwardShip = &ship; break; }
    }
    assert(mineAwardShip != nullptr);
    for (const auto cell : mineAwardShip->cells) {
        const auto hit = mineTest.playerShoot(cell);
        assert(hit.valid && hit.hit);
    }
    assert(mineTest.playerMinesAvailable() == 1);
    naval::Cell mineSpot{-1, -1};
    for (int r = 0; r < 15 && mineSpot.row < 0; ++r)
        for (int c = 0; c < 15 && mineSpot.row < 0; ++c)
            if (mineTest.playerBoard().cells[r][c] == 0 && !mineTest.playerFog({r,c}))
                mineSpot = {r,c};
    assert(mineSpot.row >= 0);
    assert(mineTest.placePlayerMine(mineSpot));
    assert(mineTest.playerMine(mineSpot));
    assert(mineTest.playerMinesAvailable() == 0);
    naval::Cell missTarget{-1, -1};
    for (int r = 0; r < 15 && missTarget.row < 0; ++r)
        for (int c = 0; c < 15 && missTarget.row < 0; ++c)
            if (mineTest.enemyBoard().cells[r][c] == 0 && !mineTest.enemyFog({r,c}))
                missTarget = {r,c};
    assert(missTarget.row >= 0);
    const auto missBeforeMine = mineTest.playerShoot(missTarget);
    assert(missBeforeMine.valid && !missBeforeMine.hit && !mineTest.playerTurn());
    const auto mineHit = mineTest.aiShoot(mineSpot);
    assert(mineHit.valid && mineHit.mineTriggered && !mineHit.hit);
    assert(!mineTest.playerMine(mineSpot) && mineTest.playerCrater(mineSpot));
    assert(mineTest.playerMineBonusTurns() == 3 && mineTest.playerTurn());

    naval::Cell bonusMiss{-1, -1};
    for (int r = 0; r < 15 && bonusMiss.row < 0; ++r)
        for (int c = 0; c < 15 && bonusMiss.row < 0; ++c)
            if (mineTest.enemyBoard().cells[r][c] == 0 && !mineTest.enemyFog({r,c}) &&
                !mineTest.playerBoard().fired.count(r * 15 + c)) bonusMiss = {r,c};
    assert(bonusMiss.row >= 0);
    const auto bonusShot = mineTest.playerShoot(bonusMiss);
    assert(bonusShot.valid && !bonusShot.hit);
    assert(mineTest.playerTurn() && mineTest.playerMineBonusTurns() == 2);

    auto aiMineTestPtr = matchWithClearShips({3}, false);
    assert(aiMineTestPtr != nullptr);
    auto& aiMineTest = *aiMineTestPtr;
    const naval::Ship* aiMineTarget = nullptr;
    for (const auto& ship : aiMineTest.playerBoard().ships) if (ship.size == 3) {
        bool clearOfFog = true;
        for (const auto cell : ship.cells) clearOfFog = clearOfFog && !aiMineTest.playerFog(cell);
        if (clearOfFog) { aiMineTarget = &ship; break; }
    }
    assert(aiMineTarget != nullptr);
    naval::Cell passTurn{-1, -1};
    for (int r = 0; r < 15 && passTurn.row < 0; ++r)
        for (int c = 0; c < 15 && passTurn.row < 0; ++c)
            if (aiMineTest.enemyBoard().cells[r][c] == 0 && !aiMineTest.enemyFog({r,c}))
                passTurn = {r,c};
    assert(passTurn.row >= 0);
    assert(aiMineTest.playerShoot(passTurn).valid && !aiMineTest.playerTurn());
    for (const auto cell : aiMineTarget->cells) {
        const auto hit = aiMineTest.aiShoot(cell);
        assert(hit.valid && hit.hit);
    }
    bool aiMinePlaced = false;
    for (int r = 0; r < 15; ++r)
        for (int c = 0; c < 15; ++c)
            aiMinePlaced = aiMinePlaced || aiMineTest.enemyMine({r,c});
    assert(aiMinePlaced);

    auto abilityTestPtr = matchWithClearShips({5,4,4}, true);
    assert(abilityTestPtr != nullptr);
    auto& abilityTest = *abilityTestPtr;
    const naval::Ship* radarShip = nullptr;
    for (const auto& ship : abilityTest.enemyBoard().ships) {
        if (ship.size != 5) continue;
        bool clearOfFog = true;
        for (const auto cell : ship.cells) clearOfFog = clearOfFog && !abilityTest.enemyFog(cell);
        if (clearOfFog) { radarShip = &ship; break; }
    }
    assert(radarShip != nullptr);
    for (const auto cell : radarShip->cells) {
        const auto hit = abilityTest.playerShoot(cell);
        assert(hit.valid && hit.hit);
    }
    assert(abilityTest.playerRadarUnlocked());
    const auto radar = abilityTest.usePlayerRadar();
    assert(radar.valid && radar.cells.size() == 5);
    for (const auto& scan : radar.cells) {
        assert(!abilityTest.playerHasShot(scan.cell));
        assert(scan.ship == (abilityTest.enemyBoard().cells[scan.cell.row][scan.cell.col] == 1));
    }
    assert(!abilityTest.usePlayerRadar().valid);
    assert(abilityTest.playerTurn());

    int sunkFourShips = 0;
    for (const auto& ship : abilityTest.enemyBoard().ships) {
        if (ship.size != 4 || sunkFourShips == 2) continue;
        bool clearOfFog = true;
        for (const auto cell : ship.cells) clearOfFog = clearOfFog && !abilityTest.enemyFog(cell);
        if (!clearOfFog) continue;
        for (const auto cell : ship.cells) {
            const auto hit = abilityTest.playerShoot(cell);
            assert(hit.valid && hit.hit);
        }
        ++sunkFourShips;
    }
    assert(sunkFourShips == 2);
    assert(abilityTest.playerAirstrikeUnlocked(1));
    assert(abilityTest.playerAirstrikeUnlocked(2));

    naval::Cell hitAreaCenter{-1, -1};
    for (int r = 1; r < 14 && hitAreaCenter.row < 0; ++r) {
        for (int c = 1; c < 14 && hitAreaCenter.row < 0; ++c) {
            bool available = true, hasShip = false;
            for (int dr = -1; dr <= 1; ++dr) for (int dc = -1; dc <= 1; ++dc) {
                naval::Cell cell{r + dr, c + dc};
                available = available && !abilityTest.playerHasShot(cell);
                hasShip = hasShip || abilityTest.enemyBoard().cells[cell.row][cell.col] == 1;
            }
            if (available && hasShip) hitAreaCenter = {r,c};
        }
    }
    assert(hitAreaCenter.row >= 0);
    const auto strikeHit = abilityTest.playerAirstrike(hitAreaCenter, 1);
    assert(strikeHit.valid && strikeHit.anyHit && strikeHit.cells.size() == 9);
    assert(abilityTest.playerTurn() && abilityTest.playerAirstrikeUsed(1));

    naval::Cell waterAreaCenter{-1, -1};
    for (int r = 1; r < 14 && waterAreaCenter.row < 0; ++r) {
        for (int c = 1; c < 14 && waterAreaCenter.row < 0; ++c) {
            bool availableWater = true;
            for (int dr = -1; dr <= 1; ++dr) for (int dc = -1; dc <= 1; ++dc) {
                naval::Cell cell{r + dr, c + dc};
                availableWater = availableWater && !abilityTest.playerHasShot(cell) &&
                    abilityTest.enemyBoard().cells[cell.row][cell.col] == 0 &&
                    !abilityTest.enemyMine(cell);
            }
            if (availableWater) waterAreaCenter = {r,c};
        }
    }
    assert(waterAreaCenter.row >= 0);
    const auto strikeMiss = abilityTest.playerAirstrike(waterAreaCenter, 2);
    assert(strikeMiss.valid && !strikeMiss.anyHit && strikeMiss.cells.size() == 9);
    assert(!abilityTest.playerTurn() && abilityTest.playerAirstrikeUsed(2));

    naval::Match match(10);
    const auto& enemy = match.enemyBoard();
    int shots = 0;
    for (const auto& ship : enemy.ships) {
        for (const auto cell : ship.cells) {
            const auto result = match.playerShoot(cell);
            assert(result.valid && result.hit);
            ++shots;
            if (result.sunk) assert(result.shipSize == ship.size);
        }
    }
    assert(match.over());
    assert(match.playerWon());
    assert(shots == 20);

    naval::Match turnTest(10);
    bool foundMiss = false;
    for (int r = 0; r < 10 && !foundMiss; ++r) {
        for (int c = 0; c < 10 && !foundMiss; ++c) {
            if (turnTest.enemyBoard().cells[r][c] == 0) {
                const auto miss = turnTest.playerShoot({r,c});
                assert(miss.valid && !miss.hit);
                assert(!turnTest.playerTurn());
                foundMiss = true;
            }
        }
    }
    assert(foundMiss);
    const auto aiTarget = turnTest.chooseAiTarget();
    assert(aiTarget.row >= 0 && aiTarget.col >= 0);
    const auto aiResult = turnTest.aiShoot(aiTarget);
    assert(aiResult.valid);
    std::cout << "Native game model tests passed\n";
}
