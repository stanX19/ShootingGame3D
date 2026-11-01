#ifndef SETTINGS_MENU_HPP
#define SETTINGS_MENU_HPP

#include "shoot_3d.hpp"
#include "engine.hpp"
#include "classes/ui/text_button_widget.hpp"
#include "classes/ui/float_stepper_widget.hpp"
#include "classes/ui/float_slider_widget.hpp"

class SettingsMenu {
public:
    SettingsMenu(GameContext &context);
    ~SettingsMenu();

    EngineState run();
    void renderFrame(float dt, EngineState &nextState);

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

    void drawSettingsUI(EngineState &nextState);
    void inputControls(float dt, EngineState &nextState);
};

#endif // SETTINGS_MENU_HPP
