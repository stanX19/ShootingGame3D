#ifndef ENGINE_HPP
#define ENGINE_HPP

#include "shoot_3d.hpp"
#include "classes/ui/i_page.hpp"
#include <memory>
#include <vector>

class GameMenu;
class Game;
class GameHangar;
class SettingsMenu;

class Engine {
public:
    Engine();
    ~Engine();

    void run();

private:
    GameContext m_context;
    EngineState m_state = EngineState::MENU;

    std::unique_ptr<GameMenu> m_menu;
    std::unique_ptr<Game> m_game;
    std::unique_ptr<GameHangar> m_hangar;
    std::unique_ptr<SettingsMenu> m_settings;

    std::vector<IPage*> m_pageStack;

    void init();
    void shutdown();

    IPage* getPage(EngineState state);
    void pushPage(EngineState state);
    void popPage();
    void changePage(EngineState state);
    void handleGlobalShortcuts();
};

#endif // ENGINE_HPP
