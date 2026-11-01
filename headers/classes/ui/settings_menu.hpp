#ifndef SETTINGS_MENU_HPP
#define SETTINGS_MENU_HPP

#include "shoot_3d.hpp"
#include "classes/ui/i_page.hpp"
#include "classes/ui/text_button_widget.hpp"
#include "classes/ui/float_stepper_widget.hpp"
#include "classes/ui/float_slider_widget.hpp"

class SettingsMenu : public IPage {
public:
    SettingsMenu(GameContext &context);
    ~SettingsMenu() override;

    EngineState run();
    void onExit() override;
    PageTransition update(float dt) override;
    void render(float dt) override;
    void renderFrame(float dt, EngineState &nextState);
    bool isOverlay() const override;

private:
    GameContext &m_context;
    ui::TextButtonWidget m_hpToggleWidget;
    ui::TextButtonWidget m_damageNumbersToggleWidget;
    ui::TextButtonWidget m_toastsToggleWidget;
    ui::TextButtonWidget m_killLogsToggleWidget;
    ui::FloatSliderWidget m_screenShakeWidget;
    ui::FloatSliderWidget m_volumeWidget;
    ui::FloatSliderWidget m_sensitivityWidget;
    ui::FloatSliderWidget m_bloomIntensityWidget;
    ui::FloatSliderWidget m_bloomRadiusWidget;
    ui::TextButtonWidget m_backWidget;
    PageTransition m_pendingTransition = PageTransition::none();

    void drawSettingsUI();
    void inputControls(float dt);
};

#endif // SETTINGS_MENU_HPP
