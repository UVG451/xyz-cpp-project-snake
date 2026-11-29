#include "audio.hpp"
#include "game.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cwchar>
#include <memory>
#include <string>

namespace {
constexpr int windowWidth = 980;
constexpr int windowHeight = 760;
constexpr int boardSize = 620;
constexpr int boardLeft = 32;
constexpr int boardTop = 86;

// The logical board is 23 columns by 17 rows, while the visible board is a
// fixed 620 by 620 rectangle.  Calculate pixel boundaries from the logical
// coordinates so the last column and row end exactly at the frame edge.
int boardX(int column) {
    return boardLeft + column * boardSize / Game::columns;
}

int boardY(int row) {
    return boardTop + row * boardSize / Game::rows;
}

enum class Screen { menu, difficulty, settings, scores, game, death };

struct App {
    HWND window = nullptr;
    Screen screen = Screen::menu;
    Game game;
    Profile profile;
    Audio audio;
    int menuSelection = 0;
    int settingsSelection = 0;
    int deathSelection = 0;
    bool paused = false;
    bool countdown = true;
    std::chrono::steady_clock::time_point nextStep{};
    std::chrono::steady_clock::time_point startAt{};
    std::wstring playerName = L"XYZ";
};

App* appFrom(HWND window) {
    return reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
}

void text(HDC dc, int x, int y, const std::wstring& value, int size, COLORREF color) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HFONT font = CreateFontW(size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    const auto old = SelectObject(dc, font);
    TextOutW(dc, x, y, value.c_str(), static_cast<int>(value.size()));
    SelectObject(dc, old);
    DeleteObject(font);
}

void centered(HDC dc, int y, const std::wstring& value, int size, COLORREF color) {
    RECT bounds{0, y, windowWidth, y + size + 12};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    HFONT font = CreateFontW(size, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    const auto old = SelectObject(dc, font);
    DrawTextW(dc, value.c_str(), -1, &bounds, DT_CENTER | DT_SINGLELINE);
    SelectObject(dc, old);
    DeleteObject(font);
}

void fill(HDC dc, int left, int top, int right, int bottom, COLORREF color) {
    const auto brush = CreateSolidBrush(color);
    RECT rectangle{left, top, right, bottom};
    FillRect(dc, &rectangle, brush);
    DeleteObject(brush);
}

void menu(HDC dc, const App& app) {
    centered(dc, 42, L"ЗМЕЙКА", 42, RGB(104, 236, 150));
    centered(dc, 102, L"Первая проектная работа • XYZ School", 17, RGB(157, 175, 192));
    const std::array<std::wstring, 6> options{
        L"Начать игру", L"Уровень сложности", L"Таблица рекордов",
        L"Настройки", L"Управление", L"Выход",
    };
    for (int index = 0; index < static_cast<int>(options.size()); ++index) {
        const auto color = index == app.menuSelection ? RGB(104, 236, 150) : RGB(220, 230, 240);
        centered(dc, 212 + index * 54, (index == app.menuSelection ? L">  " : L"   ") + options[index], 24, color);
    }
    centered(dc, 610, L"W/S — выбор    Enter — подтвердить    P — пауза", 16, RGB(142, 155, 172));
}

void difficulty(HDC dc, const App& app) {
    centered(dc, 48, L"УРОВЕНЬ СЛОЖНОСТИ", 34, RGB(104, 236, 150));
    for (int index = 0; index < static_cast<int>(difficulties.size()); ++index) {
        const auto& level = difficulties[index];
        const auto color = index == app.profile.difficulty ? RGB(104, 236, 150) : RGB(220, 230, 240);
        text(dc, 220, 150 + index * 65,
            (index == app.profile.difficulty ? L"> " : L"  ") + std::wstring(level.name), 25, color);
        text(dc, 540, 150 + index * 65, L"скорость " + std::to_wstring(level.step.count()) + L" мс", 20, RGB(166, 182, 198));
        text(dc, 750, 150 + index * 65, L"+" + std::to_wstring(level.points) + L" очков", 20, RGB(166, 182, 198));
    }
    centered(dc, 610, L"W/S — выбрать    Enter — применить    B — назад", 16, RGB(142, 155, 172));
}

void settings(HDC dc, const App& app) {
    centered(dc, 48, L"НАСТРОЙКИ", 34, RGB(104, 236, 150));
    const std::array<std::wstring, 2> names{L"Звук эффектов", L"Музыка"};
    const std::array<bool, 2> values{app.profile.effects, app.profile.music};
    for (int index = 0; index < 2; ++index) {
        const auto color = index == app.settingsSelection ? RGB(104, 236, 150) : RGB(220, 230, 240);
        const auto state = values[index] ? L"ВКЛ" : L"ВЫКЛ";
        text(dc, 300, 190 + index * 80, (index == app.settingsSelection ? L"> " : L"  ") + names[index], 27, color);
        text(dc, 620, 190 + index * 80, state, 24, values[index] ? RGB(104, 236, 150) : RGB(238, 120, 120));
    }
    centered(dc, 610, L"Enter — переключить    B — назад", 16, RGB(142, 155, 172));
}

void scores(HDC dc, const App& app) {
    centered(dc, 48, L"ТАБЛИЦА РЕКОРДОВ", 34, RGB(104, 236, 150));
    text(dc, 235, 125, L"МЕСТО", 18, RGB(142, 155, 172));
    text(dc, 410, 125, L"ИМЯ", 18, RGB(142, 155, 172));
    text(dc, 660, 125, L"ОЧКИ", 18, RGB(142, 155, 172));
    for (std::size_t index = 0; index < app.profile.records.size(); ++index) {
        const auto y = 170 + static_cast<int>(index) * 42;
        text(dc, 250, y, std::to_wstring(index + 1), 22, RGB(220, 230, 240));
        text(dc, 410, y, app.profile.records[index].name, 22, RGB(220, 230, 240));
        text(dc, 675, y, std::to_wstring(app.profile.records[index].score), 22, RGB(104, 236, 150));
    }
    if (app.profile.records.empty()) {
        centered(dc, 220, L"Рекордов пока нет", 24, RGB(166, 182, 198));
    }
    centered(dc, 610, L"B — назад", 16, RGB(142, 155, 172));
}

void board(HDC dc, const App& app) {
    fill(dc, boardLeft - 4, boardTop - 4, boardLeft + boardSize + 4, boardTop + boardSize + 4, RGB(76, 95, 110));
    fill(dc, boardLeft, boardTop, boardLeft + boardSize, boardTop + boardSize, RGB(18, 27, 36));
    for (int y = 0; y < Game::rows; ++y) {
        for (int x = 0; x < Game::columns; ++x) {
            if ((x + y) % 2 == 0) {
                fill(dc, boardX(x), boardY(y), boardX(x + 1), boardY(y + 1), RGB(21, 32, 41));
            }
        }
    }
    if (const auto apple = app.game.apple()) {
        fill(dc, boardX(apple->x) + 5, boardY(apple->y) + 5,
            boardX(apple->x + 1) - 5, boardY(apple->y + 1) - 5, RGB(240, 95, 100));
    }
    const auto& snake = app.game.snake();
    for (std::size_t index = snake.size(); index-- > 0;) {
        const auto cell = snake[index];
        const auto color = index == 0 ? RGB(104, 236, 150) : RGB(55, 186, 119);
        fill(dc, boardX(cell.x) + 3, boardY(cell.y) + 3,
            boardX(cell.x + 1) - 3, boardY(cell.y + 1) - 3, color);
    }
}

void session(HDC dc, const App& app) {
    text(dc, boardLeft, 26, L"СЧЁТ  " + std::to_wstring(app.game.score()), 25, RGB(104, 236, 150));
    text(dc, boardLeft + 380, 29, std::wstring(difficulties[app.profile.difficulty].name), 18, RGB(166, 182, 198));
    text(dc, boardLeft + 535, 29, L"P — пауза", 18, RGB(166, 182, 198));
    board(dc, app);
    if (app.paused) {
        fill(dc, 130, 230, 850, 490, RGB(22, 32, 41));
        centered(dc, 270, L"ПАУЗА", 38, RGB(104, 236, 150));
        centered(dc, 335, L"Продолжить — P", 22, RGB(220, 230, 240));
        centered(dc, 378, L"Выйти в меню — B", 22, RGB(220, 230, 240));
    } else if (app.countdown) {
        centered(dc, 318, L"ПРИГОТОВЬСЯ", 30, RGB(104, 236, 150));
    }
}

void death(HDC dc, const App& app) {
    board(dc, app);
    fill(dc, 110, 155, 870, 545, RGB(22, 32, 41));
    centered(dc, 190, L"ИГРА ОКОНЧЕНА", 36, RGB(238, 120, 120));
    centered(dc, 250, L"Счёт: " + std::to_wstring(app.game.score()), 26, RGB(220, 230, 240));
    const std::array<std::wstring, 2> options{L"Начать игру", L"В главное меню"};
    for (int index = 0; index < 2; ++index) {
        const auto color = index == app.deathSelection ? RGB(104, 236, 150) : RGB(220, 230, 240);
        centered(dc, 330 + index * 55, (index == app.deathSelection ? L">  " : L"   ") + options[index], 24, color);
    }
}

void paint(App& app, HDC dc) {
    fill(dc, 0, 0, windowWidth, windowHeight, RGB(10, 16, 22));
    switch (app.screen) {
        case Screen::menu: menu(dc, app); break;
        case Screen::difficulty: difficulty(dc, app); break;
        case Screen::settings: settings(dc, app); break;
        case Screen::scores: scores(dc, app); break;
        case Screen::game: session(dc, app); break;
        case Screen::death: death(dc, app); break;
    }
}

void startGame(App& app) {
    app.screen = Screen::game;
    app.paused = false;
    app.countdown = true;
    app.game.reset(difficulties[app.profile.difficulty].points);
    app.startAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    app.nextStep = app.startAt;
    app.audio.setMusic(app.profile.music);
    if (app.profile.effects) app.audio.play(Audio::Cue::start);
}

void finishGame(App& app) {
    app.screen = Screen::death;
    app.deathSelection = 0;
    app.audio.setMusic(false);
    if (app.profile.effects) app.audio.play(Audio::Cue::finish);
    app.profile.save();
}

void handleKey(App& app, WPARAM key) {
    if (app.screen == Screen::game) {
        if (key == 'P') {
            app.paused = !app.paused;
            if (app.paused) app.audio.setMusic(false);
            else app.nextStep = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            InvalidateRect(app.window, nullptr, FALSE);
            return;
        }
        if (app.paused) {
            if (key == 'B') {
                app.screen = Screen::menu;
                app.audio.setMusic(false);
            }
            InvalidateRect(app.window, nullptr, FALSE);
            return;
        }
        const std::array<std::pair<WPARAM, Cell>, 4> controls{{{'W', {0, -1}}, {'A', {-1, 0}}, {'S', {0, 1}}, {'D', {1, 0}}}};
        for (const auto& control : controls) {
            if (key == control.first) app.game.turn(control.second);
        }
        return;
    }
    if (app.screen == Screen::menu) {
        if (key == 'W') app.menuSelection = (app.menuSelection + 5) % 6;
        if (key == 'S') app.menuSelection = (app.menuSelection + 1) % 6;
        if (key == 'B') app.menuSelection = 0;
        if (key == VK_RETURN) {
            switch (app.menuSelection) {
                case 0: startGame(app); break;
                case 1: app.screen = Screen::difficulty; break;
                case 2: app.screen = Screen::scores; break;
                case 3: app.screen = Screen::settings; break;
                case 5: PostQuitMessage(0); return;
                default: break;
            }
        }
    } else if (app.screen == Screen::difficulty) {
        if (key == 'W') app.profile.difficulty = (app.profile.difficulty + 4) % 5;
        if (key == 'S') app.profile.difficulty = (app.profile.difficulty + 1) % 5;
        if (key == VK_RETURN || key == 'B') {
            if (key == 'B') app.screen = Screen::menu;
            else app.profile.save();
        }
    } else if (app.screen == Screen::settings) {
        if (key == 'W' || key == 'S') app.settingsSelection = 1 - app.settingsSelection;
        if (key == VK_RETURN) {
            if (app.settingsSelection == 0) app.profile.effects = !app.profile.effects;
            else {
                app.profile.music = !app.profile.music;
                app.audio.setMusic(app.profile.music && app.screen == Screen::game);
            }
            app.profile.save();
        }
        if (key == 'B') app.screen = Screen::menu;
    } else if (app.screen == Screen::scores) {
        if (key == 'B' || key == VK_RETURN) app.screen = Screen::menu;
    } else if (app.screen == Screen::death) {
        if (key == 'W' || key == 'S') app.deathSelection = 1 - app.deathSelection;
        if (key == VK_RETURN) {
            if (app.deathSelection == 0) startGame(app);
            else app.screen = Screen::menu;
        }
    }
    InvalidateRect(app.window, nullptr, FALSE);
}

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* app = appFrom(window);
    if (message == WM_NCCREATE) {
        const auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<App*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        app->window = window;
    }
    if (!app) return DefWindowProcW(window, message, wParam, lParam);
    if (message == WM_KEYDOWN) {
        handleKey(*app, wParam);
        return 0;
    }
    if (message == WM_TIMER) {
        if (app->screen == Screen::game && !app->paused) {
            const auto now = std::chrono::steady_clock::now();
            if (app->countdown && now >= app->startAt) {
                app->countdown = false;
                app->nextStep = now;
                app->audio.setMusic(app->profile.music);
            }
            if (!app->countdown && now >= app->nextStep) {
                const auto result = app->game.advance();
                app->nextStep = now + difficulties[app->profile.difficulty].step;
                if (result == Game::Step::ate && app->profile.effects) app->audio.play(Audio::Cue::apple);
                if (result == Game::Step::wall || result == Game::Step::body || result == Game::Step::won) finishGame(*app);
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        return 0;
    }
    if (message == WM_PAINT) {
        PAINTSTRUCT paintStruct{};
        const auto dc = BeginPaint(window, &paintStruct);
        paint(*app, dc);
        EndPaint(window, &paintStruct);
        return 0;
    }
    if (message == WM_DESTROY) {
        app->profile.save();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    const wchar_t className[] = L"XyzSnakeWindow";
    WNDCLASSW windowClass{};
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = windowProcedure;
    windowClass.lpszClassName = className;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&windowClass);

    auto app = std::make_unique<App>();
    app->profile.load();
    const auto window = CreateWindowExW(0, className, L"Змейка — XYZ School",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, windowWidth, windowHeight, nullptr, nullptr, instance, app.get());
    if (!window) return 1;
    ShowWindow(window, showCommand);
    UpdateWindow(window);
    SetTimer(window, 1, 16, nullptr);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
