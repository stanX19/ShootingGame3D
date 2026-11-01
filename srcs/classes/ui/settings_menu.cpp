#include "settings_menu.hpp"

SettingsMenu::SettingsMenu(GameContext &context)
    : m_context(context),
      m_hpToggleWidget("HP BAR: ON", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
      m_damageNumbersToggleWidget("DAMAGE NUMBERS: ON", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
      m_toastsToggleWidget("TOASTS: ON", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
      m_killLogsToggleWidget("KILL LOGS: ON", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
      m_screenShakeWidget(
          "SCREEN SHAKE",
          context.config.settings.screenShakeMagnitude,
          0.0f,
          2.0f,
          0.1f,
          Rectangle{0.0f, 0.0f, 0.0f, 0.0f},
          SKYBLUE
      ),
      m_volumeWidget(
          "VOLUME",
          context.config.settings.masterVolume,
          0.0f,
          1.0f,
          0.1f,
          Rectangle{0.0f, 0.0f, 0.0f, 0.0f},
          SKYBLUE
      ),
      m_sensitivityWidget(
          "SENSITIVITY",
          context.config.settings.controlSensitivity,
          0.01f,
          1.0f,
          0.01f,
          Rectangle{0.0f, 0.0f, 0.0f, 0.0f},
          SKYBLUE
      ),
      m_bloomIntensityWidget(
          "BLOOM INTENSITY",
          context.config.settings.bloomIntensity,
          0.0f,
          10.0f,
          0.1f,
          Rectangle{0.0f, 0.0f, 0.0f, 0.0f},
          SKYBLUE
      ),
      m_bloomRadiusWidget(
          "BLOOM RADIUS",
          context.config.settings.bloomRadius,
          0.0f,
          20.0f,
          0.1f,
          Rectangle{0.0f, 0.0f, 0.0f, 0.0f},
          SKYBLUE
      ),
      m_backWidget("BACK", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, GRAY, 20)
{
}

SettingsMenu::~SettingsMenu() {}

void SettingsMenu::render([[maybe_unused]] float dt)
{
    drawSettingsUI();
}

void SettingsMenu::renderFrame(float dt, EngineState &nextState)
{
    BeginDrawing();
    ClearBackground(BLACK);
    render(dt);
    EndDrawing();
    if (m_pendingTransition.command == NavigationCommand::POP)
    {
        nextState = EngineState::MENU;
    }
}

void SettingsMenu::onExit()
{
    m_context.config.saveChanged();
}

bool SettingsMenu::isOverlay() const
{
    return false;
}

EngineState SettingsMenu::run()
{
    EngineState nextState = EngineState::SETTINGS;

    while (!WindowShouldClose() && nextState == EngineState::SETTINGS)
    {
        const float dt = GetFrameTime();
        renderFrame(dt, nextState);
        const PageTransition transition = update(dt);
        if (transition.command == NavigationCommand::POP)
        {
            nextState = EngineState::MENU;
        }
    }
    onExit();
    return nextState;
}

PageTransition SettingsMenu::update([[maybe_unused]] float dt)
{
    if (IsKeyPressed(KEY_ESCAPE))
    {
        return PageTransition::pop();
    }
    const PageTransition transition = m_pendingTransition;
    m_pendingTransition = PageTransition::none();
    return transition;
}

void SettingsMenu::drawSettingsUI()
{
    int screenWidth = GetScreenWidth();
    int screenHeight = GetScreenHeight();

    const char *title = "SETTINGS";
    int titleWidth = MeasureText(title, 40);
    DrawText(title, screenWidth / 2 - titleWidth / 2, screenHeight / 6, 40, SKYBLUE);

    int startY = (int)(screenHeight * 0.22f);
    int spacing = 38;

    float buttonWidth = 400;
    float buttonHeight = 36;

    const Rectangle hpBounds = {(float)screenWidth / 2 - buttonWidth / 2, (float)startY, buttonWidth, buttonHeight};
    m_hpToggleWidget.setBounds(hpBounds);
    m_hpToggleWidget.setText(m_context.config.settings.showHPBar ? "HP BAR: ON" : "HP BAR: OFF");
    if (m_hpToggleWidget.tickAndDraw()) {
        m_context.config.setBool("settings.showHPBar", !m_context.config.settings.showHPBar);
    }

    const Rectangle damageBounds = {(float)screenWidth / 2 - buttonWidth / 2, (float)startY + spacing, buttonWidth, buttonHeight};
    m_damageNumbersToggleWidget.setBounds(damageBounds);
    m_damageNumbersToggleWidget.setText(m_context.config.settings.showDamageNumbers ? "DAMAGE NUMBERS: ON" : "DAMAGE NUMBERS: OFF");
    if (m_damageNumbersToggleWidget.tickAndDraw()) {
        m_context.config.setBool("settings.showDamageNumbers", !m_context.config.settings.showDamageNumbers);
    }

    const Rectangle toastsBounds = {(float)screenWidth / 2 - buttonWidth / 2, (float)startY + spacing * 2, buttonWidth, buttonHeight};
    m_toastsToggleWidget.setBounds(toastsBounds);
    m_toastsToggleWidget.setText(m_context.config.settings.showToasts ? "TOASTS: ON" : "TOASTS: OFF");
    if (m_toastsToggleWidget.tickAndDraw()) {
        m_context.config.setBool("settings.showToasts", !m_context.config.settings.showToasts);
    }

    const Rectangle killLogsBounds = {(float)screenWidth / 2 - buttonWidth / 2, (float)startY + spacing * 3, buttonWidth, buttonHeight};
    m_killLogsToggleWidget.setBounds(killLogsBounds);
    m_killLogsToggleWidget.setText(m_context.config.settings.showKillLogs ? "KILL LOGS: ON" : "KILL LOGS: OFF");
    if (m_killLogsToggleWidget.tickAndDraw()) {
        m_context.config.setBool("settings.showKillLogs", !m_context.config.settings.showKillLogs);
    }

    const Rectangle screenShakeBounds = {
        (float)screenWidth / 2 - buttonWidth / 2,
        (float)startY + spacing * 4,
        buttonWidth,
        buttonHeight
    };
    m_screenShakeWidget.setBounds(screenShakeBounds);
    if (m_screenShakeWidget.tickAndDraw()) {
        m_context.config.setFloat("settings.screenShakeMagnitude", m_context.config.settings.screenShakeMagnitude);
    }

    const Rectangle volumeBounds = {
        (float)screenWidth / 2 - buttonWidth / 2,
        (float)startY + spacing * 5,
        buttonWidth,
        buttonHeight
    };
    m_volumeWidget.setBounds(volumeBounds);
    if (m_volumeWidget.tickAndDraw()) {
        m_context.soundManager.setMasterVolume(m_context.config.settings.masterVolume);
        m_context.config.setFloat("audio.masterVolume", m_context.config.settings.masterVolume);
    }

    const Rectangle sensitivityBounds = {
        (float)screenWidth / 2 - buttonWidth / 2,
        (float)startY + spacing * 6,
        buttonWidth,
        buttonHeight
    };
    m_sensitivityWidget.setBounds(sensitivityBounds);
    if (m_sensitivityWidget.tickAndDraw()) {
        m_context.config.setFloat("settings.controlSensitivity", m_context.config.settings.controlSensitivity);
    }

    const Rectangle bloomIntensBounds = {
        (float)screenWidth / 2 - buttonWidth / 2,
        (float)startY + spacing * 7,
        buttonWidth,
        buttonHeight
    };
    m_bloomIntensityWidget.setBounds(bloomIntensBounds);
    if (m_bloomIntensityWidget.tickAndDraw()) {
        m_context.config.setFloat("settings.bloomIntensity", m_context.config.settings.bloomIntensity);
    }

    const Rectangle bloomRadiusBounds = {
        (float)screenWidth / 2 - buttonWidth / 2,
        (float)startY + spacing * 8,
        buttonWidth,
        buttonHeight
    };
    m_bloomRadiusWidget.setBounds(bloomRadiusBounds);
    if (m_bloomRadiusWidget.tickAndDraw()) {
        m_context.config.setFloat("settings.bloomRadius", m_context.config.settings.bloomRadius);
    }

    const Rectangle backBounds = {
        (float)screenWidth / 2 - buttonWidth / 2,
        (float)startY + spacing * 9 + 15,
        buttonWidth,
        buttonHeight
    };
    m_backWidget.setBounds(backBounds);
    if (m_backWidget.tickAndDraw()) {
        m_pendingTransition = PageTransition::pop();
    }
}

void SettingsMenu::inputControls([[maybe_unused]] float dt)
{
}
