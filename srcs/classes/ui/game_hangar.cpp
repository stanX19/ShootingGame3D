#include "game_hangar.hpp"
#include "engine.hpp"
#include "entities.hpp"
#include "classes/ui/stat_bar.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <stdexcept>

namespace
{
	constexpr float shipPanelY = 100.0f;
	constexpr float shipPanelWidth = 450.0f;
	constexpr float shipPanelHeight = 470.0f;
	constexpr float statRowHeight = 30.0f;
	constexpr float statRowSpacing = 42.0f;

	const struct ShipStatMaximums {
		float hp = 10000.0f;
		float shield = 5000.0f;
		float speed = 160.0f;
		float firepower = std::log2(16.0f + 1.0f); // log2(x+1); Maximum firepower corresponds to x mounts
	} shipStatMaximums;

	float calculateFirepower(std::size_t mountCount)
	{
		return std::log2(static_cast<float>(mountCount) + 1.0f);
	}

	std::vector<ui::StatBar> buildShipStatBars(
		const config::UnitConfig::Definition &definition,
		std::size_t mountCount)
	{
		return {
			ui::StatBar{"HP", definition.stats.hp, shipStatMaximums.hp},
			ui::StatBar{"SHIELD", definition.stats.shield, shipStatMaximums.shield},
			ui::StatBar{"SPEED", definition.stats.maxSpeed, shipStatMaximums.speed},
			ui::StatBar{"FIREPOWER", calculateFirepower(mountCount), shipStatMaximums.firepower}
		};
	}


	Rectangle statRowBounds(float panelX, float statsY, std::size_t index)
	{
		return Rectangle{
			panelX,
			statsY + static_cast<float>(index) * statRowSpacing,
			shipPanelWidth,
			statRowHeight
		};
	}

	std::string nextWeaponId(
		const std::string &currentWeapon,
		const std::vector<std::string> &options)
	{
		if (options.empty())
			return {};
		const auto current = std::find(options.begin(), options.end(), currentWeapon);
		if (current == options.end() || std::next(current) == options.end())
			return options.front();
		return *std::next(current);
	}

} // namespace

GameHangar::GameHangar(GameContext &context)
  : m_context(context),
	m_renderer(context),
	m_previewPlayer(entt::null),
	m_specialButton("Special Weapon", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
	m_shipButton("SELECT SHIP", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
	m_backButton("BACK TO MENU", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, GRAY, 20)
{
	m_shipIds = context.config.units().ids();
	if (m_shipIds.empty())
		throw std::runtime_error("HANGAR: no unit definitions are available");

	m_selectedShipId = context.config.getString("loadout.shipId", "");
	if (m_selectedShipId.empty())
		throw std::invalid_argument("HANGAR: loadout.shipId is required");

	const auto selected = std::find(m_shipIds.begin(), m_shipIds.end(), m_selectedShipId);
	if (selected == m_shipIds.end())
		throw std::invalid_argument("HANGAR: loadout.shipId references an unknown unit: " + m_selectedShipId);

	m_selectedShipIndex = static_cast<std::size_t>(std::distance(m_shipIds.begin(), selected));
	m_turretList.setRowUpdate(
		[this](std::size_t index, Rectangle bounds) {
			if (index >= m_turretButtons.size())
				return false;
			prepareTurretButton(index, bounds);
			if (!m_turretButtons[index].update())
				return false;
			cycleTurretWeapon(index);
			return true;
		}
	);
	m_turretList.setRowDraw(
		[this](std::size_t index, Rectangle bounds) {
			if (index >= m_turretButtons.size())
				return;
			prepareTurretButton(index, bounds);
			m_turretButtons[index].draw();
		}
	);
}

GameHangar::~GameHangar()
{
	destroyPreviewShip();
}

void GameHangar::setup()
{
	spawnPreviewShip();

	m_context.mainCamera.position = Vector3{0.0f, 0.0f, 100.0f};
	m_context.mainCamera.target = Vector3{0.0f, 0.0f, 0.0f};
	m_context.mainCamera.up = Vector3{0.0f, 1.0f, 0.0f};
	m_context.mainCamera.fovy = 30.0f;
	m_context.mainCamera.projection = CAMERA_PERSPECTIVE;
}

void GameHangar::teardown()
{
	destroyPreviewShip();
}

void GameHangar::render(float dt)
{
	if (!m_context.registry.valid(m_previewPlayer))
		spawnPreviewShip();

	const auto &selectedDefinition = m_context.config.units().get(m_selectedShipId);
	const float baseDist = 30.0f * selectedDefinition.stats.collisionRadius;
	const float currentDist = baseDist * m_zoomFactor;

	m_context.mainCamera.position.x = currentDist * cosf(m_cameraPitch) * sinf(m_cameraYaw);
	m_context.mainCamera.position.y = currentDist * sinf(m_cameraPitch);
	m_context.mainCamera.position.z = currentDist * cosf(m_cameraPitch) * cosf(m_cameraYaw);

	m_renderer.render(dt, m_context.mainCamera);
	drawUI();
}

void GameHangar::renderFrame(float dt, EngineState &nextState)
{
	BeginDrawing();
	ClearBackground(BLACK);
	render(dt);
	EndDrawing();
	if (m_pendingTransition.command == NavigationCommand::POP)
	{
		nextState = EngineState::MENU;
	}
	else if (m_pendingTransition.command == NavigationCommand::CHANGE || m_pendingTransition.command == NavigationCommand::PUSH)
	{
		nextState = m_pendingTransition.targetState;
	}
}

void GameHangar::selectShipById(const std::string &shipId)
{
	const auto selected = std::find(m_shipIds.begin(), m_shipIds.end(), shipId);
	if (selected == m_shipIds.end()) {
		TraceLog(LOG_WARNING, "HANGAR: selectShipById unknown ship ID: %s", shipId.c_str());
		return;
	}

	m_selectedShipId = shipId;
	m_selectedShipIndex = static_cast<std::size_t>(std::distance(m_shipIds.begin(), selected));
	m_context.config.setString("loadout.shipId", m_selectedShipId);
	resetShipLoadout();
	spawnPreviewShip();
}

void GameHangar::selectTurretWeapon(std::size_t index, const std::string &weaponId)
{
	if (index >= m_context.config.loadout.turretWeapons.size())
		return;
	const std::string cat = mountCategory(index);
	if (!m_context.weaponRegistry.isMountCompatible(cat, weaponId))
		return;
	std::vector<std::string> updated = m_context.config.loadout.turretWeapons;
	updated[index] = weaponId;
	m_context.config.setStringArray("loadout.turretWeapons", updated);
	spawnPreviewShip();
}

void GameHangar::selectSpecialWeapon(const std::string &weaponId)
{
	if (!m_context.weaponRegistry.isMountCompatible("special", weaponId))
		return;
	m_context.config.setString("loadout.specialWeapon", weaponId);
	spawnPreviewShip();
}

const std::vector<std::string>& GameHangar::getAvailableShipIds() const
{
	return m_shipIds;
}

void GameHangar::onEnter()
{
	setup();
}

void GameHangar::onExit()
{
	teardown();
	m_context.config.setStringArray("loadout.turretWeapons", m_context.config.loadout.turretWeapons);
	m_context.config.setString("loadout.specialWeapon", m_context.config.loadout.specialWeapon);
	m_context.config.setString("loadout.shipId", m_selectedShipId);
	m_context.config.saveChanged();
}

EngineState GameHangar::run()
{
	onEnter();
	EngineState nextState = EngineState::HANGAR;

	while (!WindowShouldClose() && nextState == EngineState::HANGAR)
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

PageTransition GameHangar::update(float dt)
{
	inputControls(dt);
	if (IsKeyPressed(KEY_ESCAPE))
	{
		return PageTransition::pop();
	}
	const PageTransition transition = m_pendingTransition;
	m_pendingTransition = PageTransition::none();
	return transition;
}

void GameHangar::cycleWeapon(const std::string &path, std::string &currentWeapon, const std::vector<std::string> &options)
{
	const std::string newWeapon = nextWeaponId(currentWeapon, options);
	if (newWeapon.empty())
		return;
	m_context.config.setString(path, newWeapon);
	spawnPreviewShip();
}

std::string GameHangar::mountCategory(std::size_t index) const
{
	const auto &definition = m_context.config.units().get(m_selectedShipId);
	const auto &mounts = m_context.config.spaceship().get(definition.spaceshipReference).mounts;
	if (index >= mounts.size())
		return "light";
	return mounts[index].category;
}

void GameHangar::cycleTurretWeapon(std::size_t index)
{
	if (index >= m_context.config.loadout.turretWeapons.size())
		return;
	const std::string cat = mountCategory(index);
	const auto options = m_context.weaponRegistry.getCompatibleWeaponIds(cat);
	const std::string newWeapon = nextWeaponId(
		m_context.config.loadout.turretWeapons[index],
		options);
	if (newWeapon.empty())
		return;
	std::vector<std::string> updated = m_context.config.loadout.turretWeapons;
	updated[index] = newWeapon;
	m_context.config.setStringArray("loadout.turretWeapons", updated);
	spawnPreviewShip();
}

std::size_t GameHangar::selectedMountCount() const
{
	const auto &definition = m_context.config.units().get(m_selectedShipId);
	return m_context.config.spaceship().get(
													 definition.spaceshipReference)
		.mounts.size();
}

void GameHangar::prepareTurretButton(
	std::size_t index,
	Rectangle bounds)
{
	if (index >= m_turretButtons.size()
		|| index >= m_context.config.loadout.turretWeapons.size())
		return;
	const std::string &currentId =
		m_context.config.loadout.turretWeapons[index];
	std::string name = "None";
	const auto *weapon = m_context.weaponRegistry.getWeaponData(currentId);
	if (weapon != nullptr)
		name = weapon->name;

	std::string cat = mountCategory(index);
	if (!cat.empty())
		cat[0] = static_cast<char>(std::toupper(cat[0]));

	m_turretButtons[index].setBounds(bounds);
	m_turretButtons[index].setText(
		"[" + std::to_string(index + 1) + "] [" + cat + "]: " + name);
}

void GameHangar::resetShipLoadout()
{
	const auto &definition = m_context.config.units().get(m_selectedShipId);
	const auto &mounts = m_context.config.spaceship().get(definition.spaceshipReference).mounts;
	const std::size_t mountCount = mounts.size();

	std::vector<std::string> defaultWeapons(mountCount);
	for (std::size_t i = 0; i < mountCount; ++i) {
		defaultWeapons[i] = m_context.weaponRegistry.getDefaultWeaponIdForMount(mounts[i].category);
	}

	m_context.config.setStringArray("loadout.turretWeapons", defaultWeapons);
	m_context.config.setString(
		"loadout.specialWeapon",
		m_context.weaponRegistry.getDefaultWeaponIdForMount("special")
	);
	m_turretButtons.resize(mountCount);
	m_turretList.resetScroll();
}

void GameHangar::cycleShip()
{
	if (m_shipIds.empty())
		return;
	m_selectedShipIndex = (m_selectedShipIndex + 1) % m_shipIds.size();
	m_selectedShipId = m_shipIds[m_selectedShipIndex];
	m_context.config.setString("loadout.shipId", m_selectedShipId);
	resetShipLoadout();
	spawnPreviewShip();
}

void GameHangar::drawShipPanel()
{
	if (m_shipIds.empty())
		return;

	const auto &definition = m_context.config.units().get(m_selectedShipId);
	const auto &spaceship = m_context.config.spaceship().get(definition.spaceshipReference);
	const int screenWidth = GetScreenWidth();
	const float panelX = std::max(20.0f, static_cast<float>(screenWidth) - shipPanelWidth - 40.0f);

	DrawRectangle(
		static_cast<int>(panelX - 20.0f),
		static_cast<int>(shipPanelY - 20.0f),
		static_cast<int>(shipPanelWidth + 40.0f),
		static_cast<int>(shipPanelHeight + 40.0f),
		ColorAlpha(BLUE, 0.25f));
	DrawRectangleLines(
		static_cast<int>(panelX - 20.0f),
		static_cast<int>(shipPanelY - 20.0f),
		static_cast<int>(shipPanelWidth + 40.0f),
		static_cast<int>(shipPanelHeight + 40.0f),
		ColorAlpha(SKYBLUE, 0.7f));

	m_shipButton.setBounds(Rectangle{
		panelX,
		shipPanelY,
		shipPanelWidth,
		55.0f
	});
	m_shipButton.setText("SHIP: " + definition.name);
	if (m_shipButton.tickAndDraw())
	{
		cycleShip();
		return;
	}

	drawShipStats(
		definition,
		spaceship.mounts.size(),
		panelX,
		shipPanelY + 75.0f);
}

void GameHangar::drawShipStats(
	const config::UnitConfig::Definition &definition,
	std::size_t mountCount,
	float panelX,
	float statsY) const
{
	const auto statBars = buildShipStatBars(
		definition,
		mountCount
	);
	for (std::size_t index = 0; index < statBars.size(); ++index)
		statBars[index].draw(statRowBounds(panelX, statsY, index));
}

void GameHangar::drawUI()
{
	int screenWidth = GetScreenWidth();
	int screenHeight = GetScreenHeight();

	const char *title = "HANGAR - LOADOUT";
	int titleWidth = MeasureText(title, 40);
	DrawText(title, screenWidth / 2 - titleWidth / 2, 50, 40, SKYBLUE);
	drawShipPanel();

	auto drawWeaponButton = [&](ui::TextButtonWidget &widget,
								const std::string &label,
								const std::string &currentId,
								auto &&onClick,
								Rectangle bounds)
	{
		std::string name = "None";
		if (!currentId.empty())
		{
			const auto *weapon = m_context.weaponRegistry.getWeaponData(currentId);
			if (weapon != nullptr)
			{
				name = weapon->name;
			}
		}
		std::string fullText = label + ": " + name;
		widget.setBounds(bounds);
		widget.setText(fullText);

		if (widget.tickAndDraw())
			onClick();
	};

	const float leftPaneX = 50.0f;
	const float leftPaneWidth = 400.0f;
	const float leftPaneTop = 100.0f;
	drawWeaponButton(
		m_specialButton,
		"Special Weapon",
		m_context.config.loadout.specialWeapon,
		[&]
		{
			cycleWeapon(
				"loadout.specialWeapon",
				m_context.config.loadout.specialWeapon,
				m_context.weaponRegistry.getCompatibleWeaponIds("special"));
		},
		{leftPaneX, leftPaneTop, leftPaneWidth, 50});

	const Rectangle weaponViewport{
		leftPaneX,
		leftPaneTop + 60.0f,
		leftPaneWidth,
		std::max(120.0f, static_cast<float>(screenHeight) - leftPaneTop - 190.0f)
	};
	const std::size_t mountCount = selectedMountCount();
	m_turretButtons.resize(mountCount);
	m_turretList.setBounds(weaponViewport);
	m_turretList.setItemCount(mountCount);
	m_turretList.setRowHeight(60.0f);
	m_turretList.tickAndDraw();

	Rectangle btnBack = {(float)screenWidth / 2 - 100, (float)screenHeight - 80, 200, 50};
	m_backButton.setBounds(btnBack);
	if (m_backButton.tickAndDraw())
	{
		m_pendingTransition = PageTransition::pop();
	}

	const char *hint = "Press ESC to Return";
	int hintWidth = MeasureText(hint, 20);
	DrawText(hint, screenWidth / 2 - hintWidth / 2, screenHeight - 120, 20, GRAY);
}

void GameHangar::inputControls(float dt)
{

	const Vector2 mousePos = GetMousePosition();
	const int screenWidth = GetScreenWidth();
	const int screenHeight = GetScreenHeight();

	const float leftPaneX = 50.0f;
	const float leftPaneWidth = 400.0f;
	const float leftPaneTop = 100.0f;
	const float panelX = std::max(20.0f, static_cast<float>(screenWidth) - shipPanelWidth - 40.0f);

	const Rectangle leftPaneRec{
		leftPaneX - 10.0f,
		leftPaneTop - 10.0f,
		leftPaneWidth + 20.0f,
		static_cast<float>(screenHeight) - leftPaneTop
	};
	const Rectangle rightPaneRec{
		panelX - 20.0f,
		shipPanelY - 20.0f,
		shipPanelWidth + 40.0f,
		shipPanelHeight + 40.0f
	};
	const Rectangle backBtnRec{
		(float)screenWidth / 2 - 100,
		(float)screenHeight - 80,
		200,
		50
	};

	const bool isOverUI = CheckCollisionPointRec(mousePos, leftPaneRec)
		|| CheckCollisionPointRec(mousePos, rightPaneRec)
		|| CheckCollisionPointRec(mousePos, backBtnRec);

	if (!isOverUI && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
	{
		m_isDragging = true;
	}
	if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && !IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
	{
		m_isDragging = false;
	}

	if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
	{
		m_isDragging = true;
	}

	if (m_isDragging)
	{
		const Vector2 delta = GetMouseDelta();
		m_cameraYaw -= delta.x * 0.005f;
		m_cameraPitch = std::clamp(m_cameraPitch + delta.y * 0.005f, -1.35f, 1.35f);
	}
	else
	{
		m_cameraYaw += dt * 0.12f;
	}

	const Rectangle turretListRec{
		leftPaneX,
		leftPaneTop + 60.0f,
		leftPaneWidth,
		std::max(120.0f, static_cast<float>(screenHeight) - leftPaneTop - 190.0f)
	};
	if (!CheckCollisionPointRec(mousePos, turretListRec))
	{
		const float wheel = GetMouseWheelMove();
		if (wheel != 0.0f)
		{
			m_zoomFactor = std::clamp(m_zoomFactor - wheel * 0.10f, 0.35f, 2.5f);
		}
	}
}

void GameHangar::spawnPreviewShip()
{
	destroyPreviewShip();
	m_previewPlayer = spawnPlayer(m_context, Vector3{0, 0, 0});
	m_context.currentPlayer = entt::null;
}

void GameHangar::destroyPreviewShip()
{
	if (m_previewPlayer == entt::null)
		return;

	std::vector<entt::entity> linkedTurrets;
	for (auto [entity, parent] : m_context.registry.view<weapon::WeaponParent>().each())
	{
		if (parent.parent == m_previewPlayer)
			linkedTurrets.push_back(entity);
	}
	for (entt::entity turret : linkedTurrets)
	{
		if (m_context.registry.valid(turret))
			m_context.registry.destroy(turret);
	}
	if (m_context.registry.valid(m_previewPlayer))
		m_context.registry.destroy(m_previewPlayer);
	m_previewPlayer = entt::null;
}
