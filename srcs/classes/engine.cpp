#include "engine.hpp"
#include "game.hpp"
#include "game_menu.hpp"
#include "game_hangar.hpp"
#include "settings_menu.hpp"
#include <algorithm>

namespace {
constexpr int DEFAULT_WINDOW_WIDTH = 1600;
constexpr int DEFAULT_WINDOW_HEIGHT = 900;
}

Engine::Engine() {
	init();
}

Engine::~Engine() {
	shutdown();
}

void Engine::init() {
	SetConfigFlags(FLAG_WINDOW_RESIZABLE);
	InitWindow(DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT, "3D Space Shooter");
	SetTargetFPS(60);
	SetExitKey(KEY_NULL);

	m_context.config.init({
		{"audio", "assets/config/audio.json"},
		{"debug", "assets/config/debug.json"},
		{"game", "assets/config/game.json"},
		{"hud", "assets/config/hud.json"},
		{"loadout", "assets/config/loadout.json"},
		{"physics", "assets/config/physics.json"},
		{"settings", "assets/config/settings.json"},
		{"sounds", "assets/config/sounds.json"},
		{"units", "assets/config/units.json"},
		{"weapons", "assets/config/weapons.json"},
		{"turrets", "assets/config/turrets.json"},
		{"spaceship", "assets/config/spaceships.json"}
	});
	m_context.weaponRegistry.init(m_context.config);
	m_context.soundManager.init(m_context.config);

	m_menu = std::make_unique<GameMenu>(m_context);
	m_game = std::make_unique<Game>(m_context);
	m_hangar = std::make_unique<GameHangar>(m_context);
	m_settings = std::make_unique<SettingsMenu>(m_context);
}

void Engine::shutdown() {
	while (!m_pageStack.empty()) {
		m_pageStack.back()->onExit();
		m_pageStack.pop_back();
	}
	m_menu.reset();
	m_game.reset();
	m_hangar.reset();
	m_settings.reset();

	m_context.soundManager.shutdown();
	m_context.modelManager.unloadAll();
	CloseWindow();
}

IPage* Engine::getPage(EngineState state) {
	switch (state) {
		case EngineState::MENU:     return m_menu.get();
		case EngineState::GAME:     return m_game.get();
		case EngineState::HANGAR:   return m_hangar.get();
		case EngineState::SETTINGS: return m_settings.get();
		default:                    return nullptr;
	}
}

void Engine::pushPage(EngineState state) {
	IPage *page = getPage(state);
	if (page == nullptr) {
		return;
	}
	if (state == EngineState::GAME) {
		m_game->reset();
	}
	page->onEnter();
	m_pageStack.push_back(page);
}

void Engine::popPage() {
	if (m_pageStack.empty()) {
		return;
	}
	m_pageStack.back()->onExit();
	m_pageStack.pop_back();
}

void Engine::changePage(EngineState state) {
	if (!m_pageStack.empty()) {
		m_pageStack.back()->onExit();
		m_pageStack.pop_back();
	}
	pushPage(state);
}

void Engine::handleGlobalShortcuts() {
	if (!IsKeyPressed(KEY_F11)) {
		return;
	}

	const int monitor = GetCurrentMonitor();
	if (IsWindowFullscreen()) {
		ToggleFullscreen();
		SetWindowSize(DEFAULT_WINDOW_WIDTH, DEFAULT_WINDOW_HEIGHT);
		const int monitorW = GetMonitorWidth(monitor);
		const int monitorH = GetMonitorHeight(monitor);
		SetWindowPosition((monitorW - DEFAULT_WINDOW_WIDTH) / 2, (monitorH - DEFAULT_WINDOW_HEIGHT) / 2);
		return;
	}

	const int monitorW = GetMonitorWidth(monitor);
	const int monitorH = GetMonitorHeight(monitor);
	SetWindowSize(monitorW, monitorH);
	ToggleFullscreen();
}

void Engine::run() {
	pushPage(EngineState::MENU);

	while (!WindowShouldClose() && !m_pageStack.empty() && m_state != EngineState::EXIT) {
		handleGlobalShortcuts();

		const float rawDt = GetFrameTime();
		const float dt = std::min(rawDt, 0.1f);
		IPage *activePage = m_pageStack.back();

		const PageTransition transition = activePage->update(dt);

		BeginDrawing();
		ClearBackground(BLACK);

		std::size_t startIdx = m_pageStack.size() - 1;
		while (startIdx > 0 && m_pageStack[startIdx]->isOverlay()) {
			startIdx--;
		}
		for (std::size_t i = startIdx; i < m_pageStack.size(); ++i) {
			m_pageStack[i]->render(dt);
		}

		EndDrawing();

		if (transition.command == NavigationCommand::POP) {
			popPage();
		} else if (transition.command == NavigationCommand::PUSH) {
			pushPage(transition.targetState);
		} else if (transition.command == NavigationCommand::CHANGE) {
			changePage(transition.targetState);
		} else if (transition.command == NavigationCommand::EXIT) {
			m_state = EngineState::EXIT;
		}
	}
}
