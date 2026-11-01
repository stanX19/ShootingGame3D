# 🚀 3D Space Shooter

A fast-paced 3D space shooting game built using [raylib](https://www.raylib.com/) and [entt](https://github.com/skypjack/entt). Dodge asteroids, shoot enemies, and survive waves in an immersive starfield arena.

## 🎮 Features

- Fully 3D space environment
- ECS architecture using `entt`
- Player vs enemy shooting with accurate aim assist
- Real-time collisions, explosions, and accurate physics
- Custom shaders for lighting effects
- Intuitive and informative in-game HUD
- Multiple weapons available
- Varied enemy types with unique behaviors
- Dynamic camera for realistic flight simulation
- Asteroid spawning and debris effects

## 🕹️ Controls

| Action         | Key |
|----------------|-----|
| Move           | `W`, `S` |
| Rotate (pitch/yaw/roll) | Arrow keys, `A`, `D` |
| Shoot          | `Space` or `Left Mouse Button` |
| Boost          | `Shift` or `Right Mouse Button` |
| Look Back      | `F` |
| Self Destruct  | `Delete` |
| Restart        | `R` |

## 📸 Showcase

### Intensive space battles

![Combat Dogfight - Swarm Engagement & Shield Deflection](assets/snapshots/showcase/combat_dogfight_1.png)

![Combat Dogfight - Formation Pursuit in Asteroid Canyon](assets/snapshots/showcase/combat_dogfight_2.png)

![Combat Dogfight - Target Lock & Elimination](assets/snapshots/showcase/combat_dogfight_3.png)

### 3D Hangar & Custom Weapon Loadout
Customizable ship hulls with modular mount points, diverse with different weapons

![Hangar Custom Loadout Arsenal](assets/snapshots/showcase/hangar_arsenal.png)

#### Variety of Ships

| **Scout** | **Fighter** |
| :---: | :---: |
| ![Scout](assets/snapshots/showcase/ships/ship_basic.png) | ![Fighter](assets/snapshots/showcase/ships/ship_fighter.png) |
| **Interceptor Quad** | **Mothership** |
| ![Interceptor Quad](assets/snapshots/showcase/ships/ship_interceptor_quad.png) | ![Mothership](assets/snapshots/showcase/ships/ship_mothership.png) |

### Complete UI

| **Settings** | **Main Menu** |
| :---: | :---: |
| ![Settings Menu](assets/snapshots/showcase/ui/settings_menu.png) | ![Main Menu](assets/snapshots/showcase/ui/main_menu.png) |

## Getting Started

### Prerequisites

- C++ compiler (supporting C++17)
- linux or equivalent environment (macos | windows wsl)

### Installation
```bash
git clone https://github.com/stanX19/ShootingGame3D.git shooting_game_3d
cd shooting_game_3d
```

### Build and run
```bash
make
```
By default `make` is `make run`

## 🛠️ Project Structure

```
headers/						// Structs, classes, and function declarations  
includes/						// Third-party libraries: raylib, entt  
main/main.cpp					// Game entry point and main loop  
srcs/
  └── components/				// Component utility functions  
  └── entities/					// Entity creation and setup  
  └── systems/					// ECS systems (e.g. movement, shooting)  
  └── utils/					// Helper and utility functions  
  └── classes/
        ├── model_manager.cpp   // Model loading and caching  
        └── renderer.cpp        // Rendering, UI, and shader logic  
shaders/						// GLSL shader files  
assets/models/					// 3D models used in the game  
assets/snapshots/				// Screenshots and visuals  
tests/							// Unit tests
```
