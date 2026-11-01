#ifndef GAME_MENU_HPP
#define GAME_MENU_HPP

#include "shoot_3d.hpp"
#include "renderer.hpp"
#include "classes/ui/i_page.hpp"
#include "classes/ui/text_button_widget.hpp"

class GameMenu : public IPage {
public:
    GameMenu(GameContext &context);
    ~GameMenu() override;

    EngineState run();
    PageTransition update(float dt) override;
    void render(float dt) override;
    void renderFrame(float dt, EngineState &nextState);

private:
    GameContext &m_context;
    Renderer m_renderer;
    ui::TextButtonWidget m_startButton;
    ui::TextButtonWidget m_hangarButton;
    ui::TextButtonWidget m_settingsButton;
    PageTransition m_pendingTransition = PageTransition::none();

    void drawMenuUI();
	void inputControls([[maybe_unused]] float dt);
};

#endif // GAME_MENU_HPP
