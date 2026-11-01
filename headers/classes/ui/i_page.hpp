#ifndef UI_I_PAGE_HPP
#define UI_I_PAGE_HPP

#include "includes.hpp"

enum class NavigationCommand {
	NONE,
	PUSH,
	POP,
	CHANGE,
	EXIT
};

enum class EngineState {
	MENU,
	GAME,
	HANGAR,
	SETTINGS,
	EXIT
};

struct PageTransition {
	NavigationCommand command = NavigationCommand::NONE;
	EngineState targetState = EngineState::MENU;

	static PageTransition none() {
		return PageTransition{NavigationCommand::NONE, EngineState::MENU};
	}
	static PageTransition push(EngineState state) {
		return PageTransition{NavigationCommand::PUSH, state};
	}
	static PageTransition pop() {
		return PageTransition{NavigationCommand::POP, EngineState::MENU};
	}
	static PageTransition change(EngineState state) {
		return PageTransition{NavigationCommand::CHANGE, state};
	}
	static PageTransition exit() {
		return PageTransition{NavigationCommand::EXIT, EngineState::MENU};
	}
};

class IPage {
public:
	virtual ~IPage() = default;

	virtual void onEnter() {}
	virtual void onExit() {}

	virtual PageTransition update(float dt) = 0;
	virtual void render(float dt) = 0;

	virtual bool isOverlay() const {
		return false;
	}
};

#endif // UI_I_PAGE_HPP
