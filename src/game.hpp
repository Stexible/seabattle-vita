#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace naval {

struct Cell {
    int row = 0;
    int col = 0;
};

struct Ship {
    std::string id;
    int size = 0;
    std::vector<Cell> cells;
    bool sunk = false;
};

struct Board {
    std::vector<std::vector<int>> cells;
    std::vector<Ship> ships;
    std::set<int> fired;
    std::set<int> fog;
    std::set<int> mines;
    std::set<int> craters;
};

struct ShotResult {
    bool valid = false;
    bool fogAbsorbed = false;
    bool mineTriggered = false;
    bool hit = false;
    bool sunk = false;
    bool gameOver = false;
    int shipSize = 0;
};

struct RadarCell {
    Cell cell;
    bool ship = false;
};

struct RadarResult {
    bool valid = false;
    std::vector<RadarCell> cells;
};

struct AirstrikeCellResult {
    Cell cell;
    bool hit = false;
    bool sunk = false;
    bool mineDestroyed = false;
    bool fogCleared = false;
    int shipSize = 0;
    std::string sunkId;
    std::vector<Cell> sunkCells;
};

struct AirstrikeResult {
    bool valid = false;
    bool anyHit = false;
    bool gameOver = false;
    std::vector<AirstrikeCellResult> cells;
};

class Match {
public:
    explicit Match(int boardSize, bool manualPlayerPlacement = false, int difficulty = 1)
        : size_(boardSize), extended_(boardSize == 15), difficulty_(std::clamp(difficulty, 0, 2)), rng_(std::random_device{}()) {
        if (size_ != 10 && size_ != 15) throw std::invalid_argument("Board size must be 10 or 15");
        resetBoard(player_);
        resetBoard(enemy_);
        if (extended_) { generateFog(player_); generateFog(enemy_); }
        if (manualPlayerPlacement) {
            placementSizes_ = fleet();
        } else {
            placeFleet(player_);
        }
        placeFleet(enemy_);
    }

    int size() const { return size_; }
    bool extended() const { return extended_; }
    bool playerTurn() const { return playerTurn_; }
    bool over() const { return over_; }
    bool playerWon() const { return playerWon_; }
    const Board& playerBoard() const { return player_; }
    const Board& enemyBoard() const { return enemy_; }
    bool playerFog(Cell cell) const { return player_.fog.count(key(cell)) != 0; }
    bool enemyFog(Cell cell) const { return enemy_.fog.count(key(cell)) != 0; }
    std::size_t playerFogCount() const { return player_.fog.size(); }
    std::size_t enemyFogCount() const { return enemy_.fog.size(); }
    int playerMinesAvailable() const { return playerMinesAvailable_; }
    int playerMineBonusTurns() const { return playerMineBonusTurns_; }
    int aiMineBonusTurns() const { return aiMineBonusTurns_; }
    bool playerRadarUnlocked() const { return playerRadarUnlocked_; }
    bool playerHasShot(Cell cell) const { return player_.fired.count(key(cell)) != 0; }
    bool playerRadarUsed() const { return playerRadarUsed_; }
    bool playerAirstrikeUnlocked(int which) const {
        return which == 1 ? playerAirstrike1Unlocked_ : which == 2 ? playerAirstrike2Unlocked_ : false;
    }
    bool playerAirstrikeUsed(int which) const {
        return which == 1 ? playerAirstrike1Used_ : which == 2 ? playerAirstrike2Used_ : true;
    }
    bool playerMine(Cell cell) const { return player_.mines.count(key(cell)) != 0; }
    bool enemyMine(Cell cell) const { return enemy_.mines.count(key(cell)) != 0; }
    bool playerCrater(Cell cell) const { return player_.craters.count(key(cell)) != 0; }
    bool enemyCrater(Cell cell) const { return enemy_.craters.count(key(cell)) != 0; }
    bool canPlacePlayerMine(Cell cell) const {
        if (!extended_ || playerMinesAvailable_ <= 0 || !inBounds(cell)) return false;
        const int k = key(cell);
        return player_.cells[cell.row][cell.col] == 0 &&
               player_.mines.count(k) == 0 && enemy_.fired.count(k) == 0;
    }

    bool placePlayerMine(Cell cell) {
        if (!canPlacePlayerMine(cell)) return false;
        player_.mines.insert(key(cell));
        --playerMinesAvailable_;
        return true;
    }

    RadarResult usePlayerRadar() {
        RadarResult result;
        if (!extended_ || over_ || !playerTurn_ || !playerRadarUnlocked_ || playerRadarUsed_) return result;
        playerRadarUsed_ = true;
        std::vector<RadarCell> available;
        for (int r = 0; r < size_; ++r) {
            for (int c = 0; c < size_; ++c) {
                Cell cell{r,c};
                if (player_.fired.count(key(cell))) continue;
                available.push_back({cell, enemy_.cells[r][c] == 1});
            }
        }
        std::shuffle(available.begin(), available.end(), rng_);
        const std::size_t count = std::min<std::size_t>(5, available.size());
        result.cells.assign(available.begin(), available.begin() + count);
        result.valid = true;
        return result;
    }

    AirstrikeResult playerAirstrike(Cell center, int which) {
        AirstrikeResult result;
        if (!extended_ || over_ || !playerTurn_ || !inBounds(center)) return result;
        if (which == 1) {
            if (!playerAirstrike1Unlocked_ || playerAirstrike1Used_) return result;
        } else if (which == 2) {
            if (!playerAirstrike2Unlocked_ || playerAirstrike2Used_) return result;
        } else return result;

        std::vector<Cell> area;
        for (int dr = -1; dr <= 1; ++dr)
            for (int dc = -1; dc <= 1; ++dc) {
                Cell cell{center.row + dr, center.col + dc};
                if (inBounds(cell)) area.push_back(cell);
            }
        for (const Cell cell : area)
            if (player_.fired.count(key(cell))) return result;

        if (which == 1) playerAirstrike1Used_ = true;
        else playerAirstrike2Used_ = true;
        result.valid = true;
        for (const Cell cell : area) {
            const int k = key(cell);
            player_.fired.insert(k);
            AirstrikeCellResult item;
            item.cell = cell;
            item.fogCleared = enemy_.fog.erase(k) != 0;
            item.mineDestroyed = enemy_.mines.erase(k) != 0;
            if (item.mineDestroyed) enemy_.craters.insert(k);
            if (!item.mineDestroyed && enemy_.cells[cell.row][cell.col] == 1) {
                item.hit = true;
                result.anyHit = true;
                enemy_.cells[cell.row][cell.col] = 2;
                for (Ship& ship : enemy_.ships) {
                    const bool contains = std::any_of(ship.cells.begin(), ship.cells.end(),
                        [&](const Cell& p){ return p.row == cell.row && p.col == cell.col; });
                    if (!contains || ship.sunk) continue;
                    const bool allHit = std::all_of(ship.cells.begin(), ship.cells.end(),
                        [&](const Cell& p){ return enemy_.cells[p.row][p.col] == 2 || enemy_.cells[p.row][p.col] == 4; });
                    if (allHit) {
                        ship.sunk = true;
                        item.sunk = true;
                        item.shipSize = ship.size;
                        for (const Cell& p : ship.cells) enemy_.cells[p.row][p.col] = 4;
                        awardPlayerShip(ship.size);
                    }
                    break;
                }
            } else if (!item.mineDestroyed) {
                enemy_.cells[cell.row][cell.col] = 3;
            }
            result.cells.push_back(item);
        }
        result.gameOver = std::all_of(enemy_.ships.begin(), enemy_.ships.end(),
            [](const Ship& ship){ return ship.sunk; });
        if (result.gameOver) {
            over_ = true;
            playerWon_ = true;
        } else if (!result.anyHit) {
            if (playerMineBonusTurns_ > 0) --playerMineBonusTurns_;
            else playerTurn_ = false;
        }
        return result;
    }

    void networkSetTurn(bool yourTurn) { playerTurn_ = yourTurn; }
    void networkFinish(bool won) { over_=true; playerWon_=won; }
    void networkSetEnemyFleet(const std::vector<std::pair<std::string,int>>& fleet,
                              const std::vector<Cell>& fogCells) {
        resetBoard(enemy_);
        enemy_.ships.clear();
        for (const auto& item : fleet) {
            Ship ship; ship.id=item.first; ship.size=item.second;
            enemy_.ships.push_back(std::move(ship));
        }
        for (const Cell cell : fogCells) if (inBounds(cell)) enemy_.fog.insert(key(cell));
        over_=false; playerWon_=false;
    }
    ShotResult networkReceiveShot(Cell cell) {
        if (over_ || playerTurn_ || !inBounds(cell)) return {};
        ShotResult result=shoot(enemy_,player_,cell);
        if (!result.valid) return result;
        // The authoritative server records a fog-absorbed coordinate as spent.
        if (result.fogAbsorbed) enemy_.fired.insert(key(cell));
        if (result.mineTriggered) playerMineBonusTurns_+=3;
        if (result.gameOver) { over_=true; playerWon_=false; }
        if (result.hit) playerTurn_=false;
        else if (result.mineTriggered) playerTurn_=true;
        else if (aiMineBonusTurns_>0) { --aiMineBonusTurns_; playerTurn_=false; }
        else playerTurn_=true;
        return result;
    }
    void networkApplyPlayerShot(Cell cell,bool hit,bool sunk,
                                const std::string& sunkId,const std::vector<Cell>& sunkCells,
                                bool fogAbsorbed,bool mineTriggered) {
        if (!inBounds(cell)) return;
        const int k=key(cell);
        player_.fired.insert(k);
        if (fogAbsorbed) {
            enemy_.fog.erase(k);
        } else if (mineTriggered) {
            enemy_.craters.insert(k);
            enemy_.cells[cell.row][cell.col]=3;
            aiMineBonusTurns_+=3;
            playerTurn_=false;
        } else if (hit) {
            enemy_.cells[cell.row][cell.col]=2;
            if (sunk) {
                // Server sends the exact ship id and geometry when it is sunk.
                for (Ship& ship : enemy_.ships) if (ship.id==sunkId) {
                    ship.cells=sunkCells; ship.sunk=true;
                    for (const Cell p : sunkCells) if (inBounds(p)) enemy_.cells[p.row][p.col]=4;
                    awardPlayerShip(ship.size); break;
                }
            }
            playerTurn_=true;
        } else {
            enemy_.cells[cell.row][cell.col]=3;
            if (playerMineBonusTurns_>0) { --playerMineBonusTurns_; playerTurn_=true; }
            else playerTurn_=false;
        }
        if (fogAbsorbed) {
            if (playerMineBonusTurns_>0) { --playerMineBonusTurns_; playerTurn_=true; }
            else playerTurn_=false;
        }
    }
    bool enemyHasShot(Cell cell) const { return inBounds(cell) && player_.fired.count(key(cell))!=0; }
    bool networkCanAirstrike(Cell center) const {
        if(!inBounds(center))return false;
        for(int dr=-1;dr<=1;++dr)for(int dc=-1;dc<=1;++dc){
            Cell cell{center.row+dr,center.col+dc};
            if(inBounds(cell)&&player_.fired.count(key(cell)))return false;
        }
        return true;
    }
    bool networkUseRadar() {
        if (!extended_ || !playerTurn_ || !playerRadarUnlocked_ || playerRadarUsed_) return false;
        playerRadarUsed_=true; return true;
    }
    bool networkUseAirstrike(int which) {
        if (!extended_ || !playerTurn_) return false;
        if (which==1 && playerAirstrike1Unlocked_ && !playerAirstrike1Used_) {playerAirstrike1Used_=true;return true;}
        if (which==2 && playerAirstrike2Unlocked_ && !playerAirstrike2Used_) {playerAirstrike2Used_=true;return true;}
        return false;
    }
    void networkApplyAirstrikeResults(const std::vector<AirstrikeCellResult>& results) {
        bool anyHit=false;
        for (const auto& item : results) {
            const Cell cell=item.cell;if(!inBounds(cell))continue;
            const int k=key(cell);player_.fired.insert(k);enemy_.fog.erase(k);
            if(item.mineDestroyed){enemy_.craters.insert(k);enemy_.cells[cell.row][cell.col]=3;continue;}
            if(item.hit){anyHit=true;enemy_.cells[cell.row][cell.col]=2;}
            else enemy_.cells[cell.row][cell.col]=3;
            if(item.sunk){
                for(Ship& ship:enemy_.ships)if(ship.id==item.sunkId){
                    ship.sunk=true;ship.cells=item.sunkCells;
                    for(const Cell p:ship.cells)if(inBounds(p))enemy_.cells[p.row][p.col]=4;
                    awardPlayerShip(ship.size);break;
                }
            }
        }
        if(anyHit)playerTurn_=true;
        else if(playerMineBonusTurns_>0){--playerMineBonusTurns_;playerTurn_=true;}
        else playerTurn_=false;
    }
    AirstrikeResult networkReceiveAirstrike(const std::vector<Cell>& cells) {
        AirstrikeResult result;bool anyHit=false;
        for(const Cell cell:cells){
            if(!inBounds(cell))continue;
            const int k=key(cell);player_.fog.erase(k);
            AirstrikeCellResult item;item.cell=cell;item.fogCleared=true;
            if(enemy_.fired.count(k)){result.cells.push_back(item);continue;}
            enemy_.fired.insert(k);
            if(player_.mines.erase(k)){item.mineDestroyed=true;player_.craters.insert(k);player_.cells[cell.row][cell.col]=3;}
            else if(player_.cells[cell.row][cell.col]==1){
                item.hit=true;anyHit=true;player_.cells[cell.row][cell.col]=2;
                for(Ship&ship:player_.ships){
                    if(std::none_of(ship.cells.begin(),ship.cells.end(),[&](const Cell p){return p.row==cell.row&&p.col==cell.col;}))continue;
                    const bool allHit=std::all_of(ship.cells.begin(),ship.cells.end(),[&](const Cell p){return player_.cells[p.row][p.col]==2||player_.cells[p.row][p.col]==4;});
                    if(allHit&&!ship.sunk){ship.sunk=true;item.sunk=true;item.shipSize=ship.size;for(const Cell p:ship.cells)player_.cells[p.row][p.col]=4;}
                    break;
                }
            }else player_.cells[cell.row][cell.col]=3;
            result.cells.push_back(item);
        }
        result.valid=true;result.anyHit=anyHit;
        result.gameOver=std::all_of(player_.ships.begin(),player_.ships.end(),[](const Ship&ship){return ship.sunk;});
        if(result.gameOver){over_=true;playerWon_=false;}
        if(anyHit)playerTurn_=false;
        else if(aiMineBonusTurns_>0){--aiMineBonusTurns_;playerTurn_=false;}
        else playerTurn_=true;
        return result;
    }
    bool playerPlacementComplete() const { return placementSizes_.empty(); }
    int nextPlayerShipSize() const { return placementSizes_.empty() ? 0 : placementSizes_.front(); }
    std::size_t remainingPlayerShips() const { return placementSizes_.size(); }

    bool canPlacePlayerShip(Cell start, bool horizontal) const {
        if (placementSizes_.empty()) return false;
        std::vector<Cell> cells;
        const int shipSize = placementSizes_.front();
        for (int i = 0; i < shipSize; ++i)
            cells.push_back(horizontal ? Cell{start.row, start.col + i}
                                       : Cell{start.row + i, start.col});
        return canPlace(player_, cells);
    }

    bool placePlayerShip(Cell start, bool horizontal) {
        if (!canPlacePlayerShip(start, horizontal)) return false;
        Ship ship;
        const std::size_t index = player_.ships.size();
        int sameSizeIndex=0; for(const Ship& placed:player_.ships) if(placed.size==placementSizes_.front()) ++sameSizeIndex;
        ship.id = std::to_string(placementSizes_.front()) + "_" + std::to_string(sameSizeIndex);
        ship.size = placementSizes_.front();
        for (int i = 0; i < ship.size; ++i) {
            Cell p = horizontal ? Cell{start.row, start.col + i}
                                : Cell{start.row + i, start.col};
            ship.cells.push_back(p);
            player_.cells[p.row][p.col] = 1;
        }
        player_.ships.push_back(std::move(ship));
        placementSizes_.erase(placementSizes_.begin());
        return true;
    }

    void autoPlaceRemainingPlayerShips() {
        if (placementSizes_.empty()) return;
        if (!placeRecursive(player_, placementSizes_, 0))
            throw std::runtime_error("Could not place remaining player fleet");
        placementSizes_.clear();
    }

    ShotResult playerShoot(Cell cell) {
        if (over_ || !playerTurn_) return {};
        ShotResult result = shoot(player_, enemy_, cell);
        if (!result.valid) return result;
        if (result.sunk && extended_) awardPlayerShip(result.shipSize);
        if (result.gameOver) {
            over_ = true;
            playerWon_ = true;
        } else if (result.mineTriggered) {
            aiMineBonusTurns_ += 3;
            playerTurn_ = false;
        } else if (!result.hit) {
            if (playerMineBonusTurns_ > 0) --playerMineBonusTurns_;
            else playerTurn_ = false;
        }
        return result;
    }

    Cell chooseAiTarget() {
        if (difficulty_ == 0) {
            std::vector<Cell> candidates;
            for (int r = 0; r < size_; ++r) for (int c = 0; c < size_; ++c) {
                Cell p{r,c};
                if (enemy_.fired.count(key(p)) == 0 && player_.cells[r][c] != 2 && player_.cells[r][c] != 3 && player_.cells[r][c] != 4) candidates.push_back(p);
            }
            if (candidates.empty()) return {-1,-1};
            std::shuffle(candidates.begin(), candidates.end(), rng_);
            return candidates.front();
        }
        while (!aiTargets_.empty()) {
            Cell c = aiTargets_.back();
            aiTargets_.pop_back();
            if (inBounds(c) && enemy_.fired.count(key(c)) == 0 && player_.cells[c.row][c.col] != 2 && player_.cells[c.row][c.col] != 3 && player_.cells[c.row][c.col] != 4)
                return c;
        }

        if (difficulty_ == 2) {
            std::vector<int> probability(static_cast<std::size_t>(size_ * size_), 0);
            for (const Ship& ship : player_.ships) {
                if (ship.sunk) continue;
                for (bool horizontal : {true, false}) {
                    if (ship.size == 1 && !horizontal) continue;
                    for (int r = 0; r < size_; ++r) for (int c = 0; c < size_; ++c) {
                        bool valid = true;
                        std::vector<Cell> placement;
                        for (int i = 0; i < ship.size; ++i) {
                            Cell p = horizontal ? Cell{r, c + i} : Cell{r + i, c};
                            if (!inBounds(p) || player_.cells[p.row][p.col] == 3 || player_.cells[p.row][p.col] == 4) { valid = false; break; }
                            placement.push_back(p);
                        }
                        if (!valid) continue;
                        for (const Cell p : placement) {
                            if (player_.cells[p.row][p.col] <= 1 && enemy_.fired.count(key(p)) == 0)
                                ++probability[static_cast<std::size_t>(key(p))];
                        }
                    }
                }
            }
            int best = 0;
            std::vector<Cell> bestCells;
            for (int r = 0; r < size_; ++r) for (int c = 0; c < size_; ++c) {
                const int score = probability[static_cast<std::size_t>(key({r,c}))];
                if (score <= 0 || enemy_.fired.count(key({r,c})) != 0) continue;
                if (score > best) { best = score; bestCells.clear(); }
                if (score == best) bestCells.push_back({r,c});
            }
            if (!bestCells.empty()) {
                std::shuffle(bestCells.begin(), bestCells.end(), rng_);
                return bestCells.front();
            }
        }

        std::vector<Cell> candidates;
        for (int r = 0; r < size_; ++r) {
            for (int c = 0; c < size_; ++c) {
                Cell p{r, c};
                if (enemy_.fired.count(key(p)) == 0 && player_.cells[r][c] != 2 && player_.cells[r][c] != 3 && player_.cells[r][c] != 4 && ((r + c) % 2 == 0))
                    candidates.push_back(p);
            }
        }
        if (candidates.empty()) {
            for (int r = 0; r < size_; ++r)
                for (int c = 0; c < size_; ++c)
                    if (enemy_.fired.count(key({r,c})) == 0 && player_.cells[r][c] != 2 && player_.cells[r][c] != 3 && player_.cells[r][c] != 4) candidates.push_back({r,c});
        }
        if (candidates.empty()) return {-1, -1};
        std::shuffle(candidates.begin(), candidates.end(), rng_);
        return candidates.front();
    }

    ShotResult aiShoot(Cell cell) {
        if (over_ || playerTurn_) return {};
        ShotResult result = shoot(enemy_, player_, cell);
        if (!result.valid) return result;
        if (result.sunk) {
            aiTargets_.clear();
            if (extended_) {
                if (result.shipSize == 3) placeAiMine();
                awardAiShip(result.shipSize);
            }
        }
        if (result.gameOver) {
            over_ = true;
            playerWon_ = false;
        } else if (result.mineTriggered) {
            playerMineBonusTurns_ += 3;
            playerTurn_ = true;
        } else if (!result.hit) {
            if (aiMineBonusTurns_ > 0) --aiMineBonusTurns_;
            else playerTurn_ = true;
        }
        return result;
    }

private:
    int size_;
    bool extended_;
    int difficulty_ = 1;
    bool playerTurn_ = true;
    bool over_ = false;
    bool playerWon_ = false;
    Board player_;
    Board enemy_;
    std::mt19937 rng_;
    std::vector<Cell> aiTargets_;
    std::vector<int> placementSizes_;
    int playerMinesAvailable_ = 0;
    int playerMineBonusTurns_ = 0;
    int aiMineBonusTurns_ = 0;
    bool playerRadarUnlocked_ = false;
    bool playerRadarUsed_ = false;
    bool playerAirstrike1Unlocked_ = false;
    bool playerAirstrike1Used_ = false;
    bool playerAirstrike2Unlocked_ = false;
    bool playerAirstrike2Used_ = false;
    bool aiRadarUnlocked_ = false;
    bool aiRadarUsed_ = false;
    bool aiAirstrike1Unlocked_ = false;
    bool aiAirstrike1Used_ = false;
    bool aiAirstrike2Unlocked_ = false;
    bool aiAirstrike2Used_ = false;

    void awardPlayerShip(int shipSize) {
        if (shipSize == 3) ++playerMinesAvailable_;
        if (shipSize == 5) playerRadarUnlocked_ = true;
        if (shipSize == 4) {
            if (!playerAirstrike1Unlocked_) playerAirstrike1Unlocked_ = true;
            else playerAirstrike2Unlocked_ = true;
        }
    }

    void awardAiShip(int shipSize) {
        if (shipSize == 5) aiRadarUnlocked_ = true;
        if (shipSize == 4) {
            if (!aiAirstrike1Unlocked_) aiAirstrike1Unlocked_ = true;
            else aiAirstrike2Unlocked_ = true;
        }
    }

    int key(Cell c) const { return c.row * size_ + c.col; }
    bool inBounds(Cell c) const {
        return c.row >= 0 && c.col >= 0 && c.row < size_ && c.col < size_;
    }

    void resetBoard(Board& board) {
        board.cells.assign(size_, std::vector<int>(size_, 0));
        board.ships.clear();
        board.fired.clear();
        board.fog.clear();
        board.mines.clear();
        board.craters.clear();
    }

    void placeAiMine() {
        std::vector<Cell> candidates;
        for (int r = 0; r < size_; ++r) {
            for (int c = 0; c < size_; ++c) {
                Cell cell{r, c};
                const int k = key(cell);
                if (enemy_.cells[r][c] == 0 && !enemy_.mines.count(k) &&
                    !player_.fired.count(k)) candidates.push_back(cell);
            }
        }
        if (candidates.empty()) return;
        std::shuffle(candidates.begin(), candidates.end(), rng_);
        enemy_.mines.insert(key(candidates.front()));
    }

    void generateFog(Board& board) {
        const std::vector<int> blobSizes = (rng_() % 2 == 0)
            ? std::vector<int>{6, 6} : std::vector<int>{12};
        std::uniform_int_distribution<int> interior(1, size_ - 2);
        for (const int targetSize : blobSizes) {
            Cell seed{-1, -1};
            for (int attempt = 0; attempt < 500; ++attempt) {
                Cell candidate{interior(rng_), interior(rng_)};
                if (!board.fog.count(key(candidate))) { seed = candidate; break; }
            }
            if (seed.row < 0) continue;
            std::vector<Cell> queue{seed};
            std::set<int> blob{key(seed)};
            while (static_cast<int>(blob.size()) < targetSize && !queue.empty()) {
                std::uniform_int_distribution<std::size_t> pick(0, queue.size() - 1);
                const std::size_t index = pick(rng_);
                const Cell current = queue[index];
                std::array<Cell, 4> directions{{{-1,0},{1,0},{0,-1},{0,1}}};
                std::shuffle(directions.begin(), directions.end(), rng_);
                bool grew = false;
                for (const Cell direction : directions) {
                    Cell next{current.row + direction.row, current.col + direction.col};
                    const int nextKey = key(next);
                    if (!inBounds(next) || blob.count(nextKey) || board.fog.count(nextKey)) continue;
                    blob.insert(nextKey);
                    queue.push_back(next);
                    grew = true;
                    break;
                }
                if (!grew) queue.erase(queue.begin() + static_cast<std::ptrdiff_t>(index));
            }
            board.fog.insert(blob.begin(), blob.end());
        }
    }

    std::vector<int> fleet() const {
        if (extended_) return {5,4,4,3,3,3,2,2,2,2,1,1,1,1,1};
        return {4,3,3,2,2,2,1,1,1,1};
    }

    bool canPlace(const Board& board, const std::vector<Cell>& cells) const {
        for (const Cell& p : cells) {
            if (!inBounds(p) || board.cells[p.row][p.col] != 0) return false;
            for (int dr=-1; dr<=1; ++dr)
                for (int dc=-1; dc<=1; ++dc) {
                    Cell n{p.row+dr,p.col+dc};
                    if (inBounds(n) && board.cells[n.row][n.col] == 1) return false;
                }
        }
        return true;
    }

    bool placeRecursive(Board& board, const std::vector<int>& sizes, std::size_t index) {
        if (index >= sizes.size()) return true;
        const int shipSize = sizes[index];
        struct Candidate { int row; int col; bool horizontal; };
        std::vector<Candidate> options;
        for (int r=0; r<size_; ++r)
            for (int c=0; c<size_; ++c)
                for (bool horizontal : {true,false}) {
                    if (shipSize == 1 && !horizontal) continue;
                    std::vector<Cell> cells;
                    for (int i=0; i<shipSize; ++i)
                        cells.push_back(horizontal ? Cell{r,c+i} : Cell{r+i,c});
                    if (canPlace(board,cells)) options.push_back({r,c,horizontal});
                }
        std::shuffle(options.begin(), options.end(), rng_);
        for (const Candidate& option : options) {
            Ship ship;
            int sameSizeIndex = 0;
            for (const Ship& placed : board.ships)
                if (placed.size == shipSize) ++sameSizeIndex;
            ship.id = std::to_string(shipSize) + "_" + std::to_string(sameSizeIndex);
            ship.size = shipSize;
            for (int i=0; i<shipSize; ++i) {
                Cell p = option.horizontal ? Cell{option.row,option.col+i}
                                           : Cell{option.row+i,option.col};
                ship.cells.push_back(p);
                board.cells[p.row][p.col] = 1;
            }
            board.ships.push_back(ship);
            if (placeRecursive(board,sizes,index+1)) return true;
            board.ships.pop_back();
            for (const Cell& p : ship.cells) board.cells[p.row][p.col] = 0;
        }
        return false;
    }

    void placeFleet(Board& board) {
        const auto sizes = fleet();
        if (!placeRecursive(board,sizes,0))
            throw std::runtime_error("Could not place fleet");
    }

    ShotResult shoot(Board& attacker, Board& defender, Cell cell) {
        if (!inBounds(cell)) return {};
        const int k = key(cell);
        if (attacker.fired.count(k)) return {};
        attacker.fired.insert(k);

        ShotResult result;
        result.valid = true;
        if (defender.fog.erase(k) != 0) {
            // Match the browser AI behavior: fog absorbs this shot, but the
            // cell becomes targetable again after the turn changes.
            attacker.fired.erase(k);
            result.fogAbsorbed = true;
            return result;
        }
        if (defender.mines.erase(k) != 0) {
            defender.craters.insert(k);
            result.mineTriggered = true;
            return result;
        }
        int& value = defender.cells[cell.row][cell.col];
        if (value == 1) {
            result.hit = true;
            value = 2;
            for (Ship& ship : defender.ships) {
                const bool contains = std::any_of(ship.cells.begin(), ship.cells.end(),
                    [&](const Cell& p){ return p.row==cell.row && p.col==cell.col; });
                if (!contains || ship.sunk) continue;
                const bool allHit = std::all_of(ship.cells.begin(), ship.cells.end(),
                    [&](const Cell& p){ return defender.cells[p.row][p.col] == 2 || defender.cells[p.row][p.col] == 4; });
                if (allHit) {
                    ship.sunk = true;
                    result.sunk = true;
                    result.shipSize = ship.size;
                    for (const Cell& p : ship.cells) defender.cells[p.row][p.col] = 4;
                }
                break;
            }
            if (!attacker.ships.empty() && &attacker == &enemy_ && result.hit && !result.sunk) {
                for (const Cell& p : {Cell{cell.row-1,cell.col},Cell{cell.row+1,cell.col},
                                      Cell{cell.row,cell.col-1},Cell{cell.row,cell.col+1}})
                    if (inBounds(p) && player_.fired.count(key(p)) == 0) aiTargets_.push_back(p);
            }
        } else {
            value = 3;
        }
        result.gameOver = std::all_of(defender.ships.begin(), defender.ships.end(),
                                      [](const Ship& ship){ return ship.sunk; });
        return result;
    }
};

} // namespace naval
