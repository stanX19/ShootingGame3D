#ifndef GAME_HANGAR_HPP
#define GAME_HANGAR_HPP

#include "shoot_3d.hpp"
#include "renderer.hpp"
#include "classes/ui/i_page.hpp"
#include "classes/ui/scrollable_list_widget.hpp"
#include "classes/ui/text_button_widget.hpp"
#include <cstddef>
#include <vector>
#include <string>

class GameHangar : public IPage {
public:
    GameHangar(GameContext &context);
    ~GameHangar() override;

    EngineState run();
    void onEnter() override;
    void onExit() override;
    PageTransition update(float dt) override;
    void render(float dt) override;
    void setup();
    void teardown();
    void renderFrame(float dt, EngineState &nextState);
    void selectShipById(const std::string &shipId);
    void selectTurretWeapon(std::size_t index, const std::string &weaponId);
    void selectSpecialWeapon(const std::string &weaponId);
    const std::vector<std::string>& getAvailableShipIds() const;
    const std::vector<std::string>& getAvailableStandardWeapons() const;
    const std::vector<std::string>& getAvailableSpecialWeapons() const;
    std::size_t selectedMountCount() const;

private:
    GameContext &m_context;
    Renderer m_renderer;
    entt::entity m_previewPlayer;
    PageTransition m_pendingTransition = PageTransition::none();

    void drawUI();
    void inputControls(float dt);
    void spawnPreviewShip();
    void destroyPreviewShip();
    void cycleTurretWeapon(std::size_t index);
    void cycleShip();
    void resetShipLoadout();
    void prepareTurretButton(std::size_t index, Rectangle bounds);
    void drawShipPanel();
    void drawShipStats(
        const config::UnitConfig::Definition &definition,
        std::size_t mountCount,
        float panelX,
        float statsY
    ) const;

    std::vector<std::string> m_standardWeapons;
    std::vector<std::string> m_specialWeapons;
    std::vector<ui::TextButtonWidget> m_turretButtons;
    ui::ScrollableListWidget m_turretList;
    std::vector<std::string> m_shipIds;
    std::size_t m_selectedShipIndex = 0;
    std::string m_selectedShipId;

    float m_cameraYaw = 0.75f;
    float m_cameraPitch = 0.35f;
    float m_zoomFactor = 1.0f;
    bool m_isDragging = false;

    ui::TextButtonWidget m_specialButton;
    ui::TextButtonWidget m_shipButton;
    ui::TextButtonWidget m_backButton;

    void cycleWeapon(const std::string& path, std::string &currentWeapon, const std::vector<std::string> &options);
};

#endif // GAME_HANGAR_HPP
