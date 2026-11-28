#pragma once

#include <array>
#include <chrono>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <vector>

struct Cell {
    int x;
    int y;
};

constexpr bool operator==(Cell a, Cell b) {
    return a.x == b.x && a.y == b.y;
}

struct Difficulty {
    const wchar_t* name;
    std::chrono::milliseconds step;
    int points;
};

inline constexpr std::array<Difficulty, 5> difficulties{{
    {L"Простой", std::chrono::milliseconds{240}, 2},
    {L"Тяжелее простого", std::chrono::milliseconds{195}, 4},
    {L"Средний", std::chrono::milliseconds{155}, 6},
    {L"Легче тяжёлого", std::chrono::milliseconds{125}, 8},
    {L"Тяжёлый", std::chrono::milliseconds{95}, 10},
}};

class Game {
public:
    static constexpr int columns = 23;
    static constexpr int rows = 17;
    static constexpr int growthPerApple = 1;
    enum class Step { moved, ate, wall, body, won };

    void reset(int pointsPerApple);
    void turn(Cell direction);
    Step advance();

    const std::vector<Cell>& snake() const { return snake_; }
    std::optional<Cell> apple() const { return apple_; }
    Cell direction() const { return direction_; }
    int score() const { return score_; }

private:
    void placeApple();

    std::mt19937 random_{std::random_device{}()};
    std::vector<Cell> snake_;
    std::optional<Cell> apple_;
    Cell direction_{1, 0};
    Cell nextDirection_{1, 0};
    int score_ = 0;
    int pointsPerApple_ = 0;
    int pendingGrowth_ = 0;
    bool turnQueued_ = false;
};

struct Record {
    std::wstring name;
    int score;
};

struct Profile {
    static constexpr std::size_t recordLimit = 10;
    bool effects = true;
    bool music = true;
    int difficulty = 0;
    std::vector<Record> records;

    void load();
    bool save() const;
    bool qualifies(int score) const;
    void addRecord(std::wstring name, int score);

private:
    static std::filesystem::path filePath();
};
