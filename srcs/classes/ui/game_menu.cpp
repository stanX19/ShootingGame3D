#include "game_menu.hpp"
#include "engine.hpp"
#include "entities.hpp"

namespace {
	void spawnInitialMenuScene(GameContext &context)
	{
		spawnSunAndStars(context);
	}
}

GameMenu::GameMenu(GameContext &context)
	: m_context(context),
	  m_renderer(context),
	  m_startButton("START GAME", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
	  m_hangarButton("HANGAR", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20),
	  m_settingsButton("SETTINGS", Rectangle{0.0f, 0.0f, 0.0f, 0.0f}, SKYBLUE, 20)
{
}

GameMenu::~GameMenu() {}

void GameMenu::render(float dt)
{
	if (m_context.registry.storage<entt::entity>().empty())
		spawnInitialMenuScene(m_context);

	// Basic camera setup for menu background
	const Vector3 center = m_context.config.arena.bounds.getCenter();
	const float arenaRadius = Vector3Length(m_context.config.arena.bounds.getHalfExtents());
	const float time = static_cast<float>(GetTime()) * 0.02f;
	m_context.mainCamera.position.x = center.x + arenaRadius * cosf(time);
	m_context.mainCamera.position.y = center.y + arenaRadius * 0.4f;
	m_context.mainCamera.position.z = center.z + arenaRadius * sinf(time);
	m_context.mainCamera.target = center;
	m_context.mainCamera.up = Vector3{0.0f, 1.0f, 0.0f};
	m_context.mainCamera.fovy = 45.0f;
	m_context.mainCamera.projection = CAMERA_PERSPECTIVE;

	m_renderer.render(dt, m_context.mainCamera);
	drawMenuUI();
}

void GameMenu::renderFrame(float dt, EngineState &nextState)
{
	BeginDrawing();
	ClearBackground(BLACK);
	render(dt);
	EndDrawing();
	if (m_pendingTransition.command == NavigationCommand::CHANGE || m_pendingTransition.command == NavigationCommand::PUSH)
	{
		nextState = m_pendingTransition.targetState;
	}
	else if (m_pendingTransition.command == NavigationCommand::EXIT)
	{
		nextState = EngineState::EXIT;
	}
}

EngineState GameMenu::run()
{
	EngineState nextState = EngineState::MENU;

	while (!WindowShouldClose() && nextState == EngineState::MENU)
	{
		const float dt = GetFrameTime();
		renderFrame(dt, nextState);
		const PageTransition transition = update(dt);
		if (transition.command == NavigationCommand::CHANGE || transition.command == NavigationCommand::PUSH)
		{
			nextState = transition.targetState;
		}
		else if (transition.command == NavigationCommand::EXIT)
		{
			nextState = EngineState::EXIT;
		}
	}
	return nextState;
}

PageTransition GameMenu::update([[maybe_unused]] float dt)
{
	if (IsKeyPressed(KEY_ESCAPE))
	{
		return PageTransition::exit();
	}
	if (IsKeyPressed(KEY_ENTER))
	{
		return PageTransition::change(EngineState::GAME);
	}
	const PageTransition transition = m_pendingTransition;
	m_pendingTransition = PageTransition::none();
	return transition;
}

void GameMenu::drawMenuUI()
{
	int screenWidth = GetScreenWidth();
	int screenHeight = GetScreenHeight();

	const char *title = "3D SPACE SHOOTER";
	int titleWidth = MeasureText(title, 60);
	DrawText(title, screenWidth / 2 - titleWidth / 2, screenHeight / 4, 60, SKYBLUE);

	Rectangle btnStart = {(float)screenWidth / 2 - 100, (float)screenHeight / 2 - 25, 200, 50};
	Rectangle btnHangar = {(float)screenWidth / 2 - 100, (float)screenHeight / 2 + 35, 200, 50};
	Rectangle btnSettings = {(float)screenWidth / 2 - 100, (float)screenHeight / 2 + 95, 200, 50};

	m_startButton.setBounds(btnStart);
	m_hangarButton.setBounds(btnHangar);
	m_settingsButton.setBounds(btnSettings);

	if (m_startButton.tickAndDraw())
	{
		m_pendingTransition = PageTransition::change(EngineState::GAME);
	}

	if (m_hangarButton.tickAndDraw())
	{
		m_pendingTransition = PageTransition::push(EngineState::HANGAR);
	}

	if (m_settingsButton.tickAndDraw())
	{
		m_pendingTransition = PageTransition::push(EngineState::SETTINGS);
	}

	const char *hint = "Press ESC to Exit";
	int hintWidth = MeasureText(hint, 20);
	DrawText(hint, screenWidth / 2 - hintWidth / 2, screenHeight * 3 / 4, 20, GRAY);
}

void GameMenu::inputControls([[maybe_unused]] float dt)
{
}
