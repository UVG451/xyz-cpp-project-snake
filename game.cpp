#include "game.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>

#ifdef _WIN32
#include <windows.h>
#endif

void Game::reset(int pointsPerApple) {
    snake_ = {{5, rows / 2}, {4, rows / 2}, {3, rows / 2}};
    direction_ = nextDirection_ = {1, 0};
    score_ = pendingGrowth_ = 0;
    pointsPerApple_ = pointsPerApple;
    turnQueued_ = false;
    placeApple();
}

void Game::turn(Cell direction) {
    if (turnQueued_ || direction == direction_ ||
        direction == Cell{-direction_.x, -direction_.y}) {
        return;
    }
    nextDirection_ = direction;
    turnQueued_ = true;
}

Game::Step Game::advance() {
    direction_ = nextDirection_;
    turnQueued_ = false;
    const Cell head{snake_.front().x + direction_.x, snake_.front().y + direction_.y};
    if (head.x < 0 || head.x >= columns || head.y < 0 || head.y >= rows) {
        return Step::wall;
    }

    const bool eating = apple_ && head == *apple_;
    const bool growing = eating || pendingGrowth_ > 0;
    const auto occupiedEnd = growing ? snake_.end() : snake_.end() - 1;
    if (std::find(snake_.begin(), occupiedEnd, head) != occupiedEnd) {
        return Step::body;
    }

    if (eating) {
        score_ += pointsPerApple_;
        pendingGrowth_ += growthPerApple;
    }
    if (growing) {
        --pendingGrowth_;
    } else {
        snake_.pop_back();
    }
    snake_.insert(snake_.begin(), head);

    if (!eating) {
        return Step::moved;
    }
    placeApple();
    return apple_ ? Step::ate : Step::won;
}

void Game::placeApple() {
    std::array<bool, columns * rows> occupied{};
    for (const Cell cell : snake_) {
        occupied[cell.y * columns + cell.x] = true;
    }
    std::vector<Cell> available;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            if (!occupied[y * columns + x]) {
                available.push_back({x, y});
            }
        }
    }
    if (available.empty()) {
        apple_.reset();
        return;
    }
    const auto index = std::uniform_int_distribution<std::size_t>{0, available.size() - 1};
    auto choose = index;
    apple_ = available[choose(random_)];
}

std::filesystem::path Profile::filePath() {
#ifdef _WIN32
    wchar_t localData[32768]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localData, 32768);
    if (length > 0 && length < 32768) {
        return std::filesystem::path(localData) / L"XyzSnake" / L"profile.txt";
    }
#endif
    return "profile.txt";
}

void Profile::load() {
    std::ifstream input(filePath());
    int version = 0;
    int savedDifficulty = 0;
    bool savedEffects = true;
    bool savedMusic = true;
    if (!(input >> version >> savedDifficulty >> savedEffects >> savedMusic) || version != 1) {
        return;
    }
    difficulty = std::clamp(savedDifficulty, 0, static_cast<int>(difficulties.size()) - 1);
    effects = savedEffects;
    music = savedMusic;
    records.clear();

    int score = 0;
    std::size_t length = 0;
    while (input >> score >> length) {
        if (score <= 0 || length == 0 || length > 20) {
            break;
        }
        std::wstring name;
        for (std::size_t i = 0; i < length; ++i) {
            unsigned int character = 0;
            if (!(input >> character) || character < 32 || character > 65535) {
                return;
            }
            name.push_back(static_cast<wchar_t>(character));
        }
        addRecord(std::move(name), score);
    }
}

bool Profile::save() const {
    const auto path = filePath();
    auto temporary = path;
    temporary += ".tmp";
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
    }
    if (error) {
        return false;
    }
    std::ofstream output(temporary, std::ios::trunc);
    output << "1 " << difficulty << ' ' << effects << ' ' << music << '\n';
    for (const auto& record : records) {
        output << record.score << ' ' << record.name.size();
        for (const auto character : record.name) {
            output << ' ' << static_cast<unsigned int>(character);
        }
        output << '\n';
    }
    output.close();
    if (!output) {
        return false;
    }
#ifdef _WIN32
    return MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    std::filesystem::rename(temporary, path, error);
    return !error;
#endif
}

bool Profile::qualifies(int score) const {
    return score > 0 && (records.size() < recordLimit || score > records.back().score);
}

void Profile::addRecord(std::wstring name, int score) {
    const auto position = std::find_if(records.begin(), records.end(), [score](const Record& record) {
        return score > record.score;
    });
    records.insert(position, {std::move(name), score});
    if (records.size() > recordLimit) {
        records.pop_back();
    }
}
