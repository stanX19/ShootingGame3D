#include "battlefield_hud_renderer.hpp"
#include "draw_utils.hpp"
#include "components/warp.hpp"
#include "components/physics.hpp"
#include "components/combat.hpp"
#include "utils/vector_rotation_utils.hpp"
#include <algorithm>
#include <numeric>
#include <tuple>
#include <vector>
#include <cmath>
#include <cstdio>


static void collectVisibleEnemies(
	const combat::Perception *perception,
	entt::entity playerEntity,
	const Vector3 &playerPos,
	std::vector<std::tuple<entt::entity, Vector3, float, faction::FacVal>> &outArr
) {
	if (perception == nullptr) {
		return;
	}
	for (const auto &[entity, pos] : perception->visible) {
		if (entity == playerEntity) {
			continue;
		}
		const float dist = Vector3Distance(pos, playerPos);
		outArr.push_back({entity, pos, dist, 0});
	}
}

static void collectVisibleAllies(
	const entt::registry &registry,
	entt::entity playerEntity,
	const Vector3 &playerPos,
	faction::FacVal playerFac,
	float visualAllyRange,
	std::vector<std::tuple<entt::entity, Vector3, float, faction::FacVal>> &outArr
) {
	auto view = registry.view<const physics::Position, const combat::tag::Targetable, const faction::Faction>();
	for (auto [entity, pos, faction] : view.each()) {
		if (entity == playerEntity) {
			continue;
		}
		const faction::FacVal isAlly = faction.value & playerFac;
		if (isAlly == 0) {
			continue;
		}
		const float dist = Vector3Distance(pos.value, playerPos);
		if (dist > visualAllyRange) {
			continue;
		}
		outArr.push_back({entity, pos.value, dist, isAlly});
	}
}

static void drawSingleEntityHealthBar(
	const GameContext &context,
	const Camera3D &camera,
	entt::entity entity,
	Vector3 pos
) {
	const auto [hpPtr, shieldPtr] = context.registry.try_get<const combat::HP, const combat::EnergyShield>(entity);
	if (hpPtr == nullptr || hpPtr->maxValue <= 0.0f)
		return;
	const auto &hp = *hpPtr;

	if (hp.value == hp.maxValue && (!shieldPtr || shieldPtr->hp == shieldPtr->maxHp))
		return;
	if (!draw_utils::isInFrontOfCamera(pos, camera))
		return;
	Vector2 screen = GetWorldToScreen(pos, camera);

	constexpr float HEALTH_BAR_Y_OFFSET = 20.0f;
	constexpr float HEALTH_BAR_WIDTH = 40.0f;
	constexpr float HEALTH_BAR_HEIGHT = 4.0f;
	screen.y -= HEALTH_BAR_Y_OFFSET;

	if (screen.x < 0 || screen.x > GetScreenWidth() ||
		screen.y < 0 || screen.y > GetScreenHeight())
		return;

	const float pct = std::clamp(static_cast<float>(hp.value) / hp.maxValue, 0.0f, 1.0f);

	DrawRectangle(screen.x - HEALTH_BAR_WIDTH / 2 - 1, screen.y - 1, HEALTH_BAR_WIDTH + 2, HEALTH_BAR_HEIGHT + 2, DARKGRAY);
	DrawRectangle(screen.x - HEALTH_BAR_WIDTH / 2, screen.y, HEALTH_BAR_WIDTH, HEALTH_BAR_HEIGHT, GRAY);
	DrawRectangle(screen.x - HEALTH_BAR_WIDTH / 2, screen.y, HEALTH_BAR_WIDTH * pct, HEALTH_BAR_HEIGHT, GREEN);

	if (shieldPtr == nullptr || shieldPtr->activeTimer <= 0.0f || shieldPtr->maxHp <= 0.0f)
		return;
	const float shieldPct = std::clamp(static_cast<float>(shieldPtr->hp) / shieldPtr->maxHp, 0.0f, 1.0f);

	DrawRectangle(screen.x - HEALTH_BAR_WIDTH / 2 - 1, screen.y - 1 + HEALTH_BAR_HEIGHT + 1, HEALTH_BAR_WIDTH + 2, HEALTH_BAR_HEIGHT + 2, DARKGRAY);
	DrawRectangle(screen.x - HEALTH_BAR_WIDTH / 2, screen.y + HEALTH_BAR_HEIGHT + 1, HEALTH_BAR_WIDTH, HEALTH_BAR_HEIGHT, GRAY);
	DrawRectangle(screen.x - HEALTH_BAR_WIDTH / 2, screen.y + HEALTH_BAR_HEIGHT + 1, HEALTH_BAR_WIDTH * shieldPct, HEALTH_BAR_HEIGHT, SKYBLUE);
}

struct SidePilotCounts {
	int alive = 0;
	int respawning = 0;
	int eliminated = 0;
};

static SidePilotCounts countSidePilots(const GameContext &context, faction::FacVal allyFac, bool wantAlly) {
	SidePilotCounts counts;
	for (const auto &p : context.match.getPilots()) {
		if ((p.faction == allyFac) != wantAlly)
			continue;
		if (context.registry.valid(p.ship))
			counts.alive++;
		else if (p.reservesRemaining > 0)
			counts.respawning++;
		else
			counts.eliminated++;
	}
	return counts;
}

static void drawPilotPip(float cx, float cy, bool isAlive, bool hasReserves, Color teamColor) {
	if (!isAlive && !hasReserves) {
		DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 4.5f, ColorAlpha(GRAY, 0.7f));
		return;
	}
	const Color fill = isAlive ? teamColor : ColorAlpha(teamColor, 0.4f);
	DrawTriangle(Vector2{cx, cy - 5.5f}, Vector2{cx - 4.5f, cy + 4.5f}, Vector2{cx + 4.5f, cy + 4.5f}, fill);
}

static void drawPilotRow(float startX, float stepX, float centerY, const SidePilotCounts &counts, Color teamColor) {
	int slot = 0;
	for (int i = 0; i < counts.alive; ++i, ++slot)
		drawPilotPip(startX + stepX * slot, centerY, true, true, teamColor);
	for (int i = 0; i < counts.respawning; ++i, ++slot)
		drawPilotPip(startX + stepX * slot, centerY, false, true, teamColor);
	for (int i = 0; i < counts.eliminated; ++i, ++slot)
		drawPilotPip(startX + stepX * slot, centerY, false, false, teamColor);
}

static void drawRightText(const char *text, int rightX, int y, int fontSize, Color color) {
	DrawText(text, rightX - MeasureText(text, fontSize), y, fontSize, color);
}

static void drawFleetStatusBar(const GameContext &context) {
	const auto &pilots = context.match.getPilots();
	if (pilots.empty())
		return;

	const match::Pilot *localPilot = context.match.findLocalHumanPilot();
	const faction::FacVal allyFac = (localPilot != nullptr) ? localPilot->faction : pilots.front().faction;
	const SidePilotCounts allies = countSidePilots(context, allyFac, true);
	const SidePilotCounts enemies = countSidePilots(context, allyFac, false);

	int allyKills = 0;
	for (const auto &pair : context.factionManager) {
		if (pair.first != allyFac)
			allyKills += pair.second.deaths;
	}
	const int enemyKills = context.factionManager.getFactionData(allyFac).deaths;

	const int centerX = GetScreenWidth() / 2;
	const int spacing = 20;
	const int textSize = 24;
	const int killsW = MeasureText("Kills", textSize);
	const int killsX = centerX - killsW / 2;
	char allyBuf[16];
	char enemyBuf[16];
	std::snprintf(allyBuf, sizeof(allyBuf), "%d", allyKills);
	std::snprintf(enemyBuf, sizeof(enemyBuf), "%d", enemyKills);
	const int allyW = MeasureText(allyBuf, textSize);
	const int enemyW = MeasureText(enemyBuf, textSize);
	const int allyX = killsX - spacing - allyW;
	const int enemyX = killsX + killsW + spacing;

	DrawText("Kills", killsX, 10, textSize, GRAY);
	DrawText(allyBuf, allyX, 10, textSize, SKYBLUE);
	DrawText(enemyBuf, enemyX, 10, textSize, ORANGE);

	const float iconY = 10.0f + textSize * 0.5f;
	drawPilotRow(static_cast<float>(allyX - 18), -16.0f, iconY, allies, SKYBLUE);
	drawPilotRow(static_cast<float>(enemyX + enemyW + 18), 16.0f, iconY, enemies, ORANGE);

	if (localPilot == nullptr)
		return;
	const int rightX = GetScreenWidth() - 16;
	const Color reserveColor = (localPilot->reservesRemaining > 0) ? SKYBLUE : ORANGE;
	drawRightText(TextFormat("Reserves: %d", localPilot->reservesRemaining), rightX, 12, 20, reserveColor);
	if (localPilot->controlMode == match::ControlMode::AI) {
		drawRightText("AUTOPILOT [P]", rightX, 36, 16, ORANGE);
	}
}

static void drawRedeployPrompt(const GameContext &context) {
	if (context.match.isOver() || context.registry.valid(context.currentPlayer))
		return;
	const match::Pilot *localPilot = context.match.findLocalHumanPilot();
	if (localPilot == nullptr || localPilot->reservesRemaining <= 0)
		return;

	const float delay = context.config.playerRespawnDelay;
	const float remaining = std::max(0.0f, delay - localPilot->respawnTimer);
	const int centerX = GetScreenWidth() / 2;
	const int centerY = GetScreenHeight() / 2;
	const char *msg = TextFormat("Redeploying in %.1fs", remaining);
	const char *sub = TextFormat("Reserves left: %d", localPilot->reservesRemaining);
	DrawText(msg, centerX - MeasureText(msg, 24) / 2, centerY - 14, 24, ORANGE);
	DrawText(sub, centerX - MeasureText(sub, 16) / 2, centerY + 16, 16, GRAY);
}

static void drawSpectatorBanner(const GameContext &context) {
	if (context.match.isOver() || context.match.spectateTarget == entt::null)
		return;
	const std::string name = context.match.getEntityDisplayName(context.registry, context.match.spectateTarget, "Free Camera");
	const int centerX = GetScreenWidth() / 2;
	const int baseY = GetScreenHeight() - 62;
	const char *title = TextFormat("Spectating %s", name.c_str());
	const char *hint = "Q/E Switch   Drag Orbit   Scroll Zoom";
	DrawText(title, centerX - MeasureText(title, 20) / 2, baseY, 20, SKYBLUE);
	DrawText(hint, centerX - MeasureText(hint, 14) / 2, baseY + 26, 14, GRAY);
}

struct ResultTableLayout {
	static constexpr int COL_K = 340;
	static constexpr int COL_A = 415;
	static constexpr int COL_KD = 520;
	static constexpr int COL_DMG = 660;
	static constexpr int WIDTH = COL_DMG;
	static constexpr int ROW_H = 34;
	static constexpr int TEAM_GAP = 22;
};

static int drawResultTeamRows(
	const std::vector<const match::Pilot *> &pilots,
	match::PilotId localId,
	int leftX,
	int startY,
	Color teamColor
) {
	int y = startY;
	for (const match::Pilot *p : pilots) {
		const bool isLocal = (p->id == localId);
		const Color rowColor = isLocal ? WHITE : teamColor;
		const char *label = isLocal ? TextFormat("> %s", p->name.c_str()) : TextFormat("  %s", p->name.c_str());
		const float kdRatio = static_cast<float>(p->kills + p->assists) / static_cast<float>(std::max(1, p->deaths));
		DrawText(label, leftX, y, 24, rowColor);
		drawRightText(TextFormat("%d", p->kills), leftX + ResultTableLayout::COL_K, y, 24, rowColor);
		drawRightText(TextFormat("%d", p->assists), leftX + ResultTableLayout::COL_A, y, 24, rowColor);
		drawRightText(TextFormat("%.2f", kdRatio), leftX + ResultTableLayout::COL_KD, y, 24, rowColor);
		drawRightText(TextFormat("%d", static_cast<int>(std::round(p->damageDealt))), leftX + ResultTableLayout::COL_DMG, y, 24, rowColor);
		y += ResultTableLayout::ROW_H;
	}
	return y;
}

static std::vector<const match::Pilot *> collectSortedTeamPilots(
	const match::BattleMatch &matchState,
	faction::FacVal allyFac,
	bool wantAlly
) {
	std::vector<const match::Pilot *> result;
	for (const auto &p : matchState.getPilots()) {
		if ((p.faction == allyFac) == wantAlly)
			result.push_back(&p);
	}
	std::sort(result.begin(), result.end(), [](const match::Pilot *a, const match::Pilot *b) {
		if (a->kills != b->kills)
			return a->kills > b->kills;
		return a->damageDealt > b->damageDealt;
	});
	return result;
}

static void drawMatchResultBanner(const GameContext &context) {
	if (!context.match.isOver())
		return;
	const auto &pilots = context.match.getPilots();
	const match::Pilot *localPilot = context.match.findLocalHumanPilot();
	const match::PilotId localId = context.match.getLocalHumanPilotId();
	const faction::FacVal localFac = (localPilot != nullptr)
		? localPilot->faction
		: (pilots.empty() ? faction::FAC_NONE : pilots.front().faction);
	const match::Outcome outcome = context.match.getOutcomeForFaction(localFac);
	const char *headline = (outcome == match::Outcome::VICTORY) ? "VICTORY"
		: ((outcome == match::Outcome::DEFEAT) ? "DEFEAT" : "DRAW");
	const Color accent = (outcome == match::Outcome::VICTORY) ? SKYBLUE
		: ((outcome == match::Outcome::DEFEAT) ? RED : ORANGE);

	const std::vector<const match::Pilot *> allies = collectSortedTeamPilots(context.match, localFac, true);
	const std::vector<const match::Pilot *> enemies = collectSortedTeamPilots(context.match, localFac, false);

	const int screenW = GetScreenWidth();
	const int screenH = GetScreenHeight();
	DrawRectangle(0, 0, screenW, screenH, ColorAlpha(BLACK, 0.55f));

	const int totalH = 170 + static_cast<int>(allies.size() + enemies.size()) * ResultTableLayout::ROW_H + ResultTableLayout::TEAM_GAP;
	const int topY = std::max(56, (screenH - totalH) / 2);
	const int leftX = (screenW - ResultTableLayout::WIDTH) / 2;

	DrawText(headline, screenW / 2 - MeasureText(headline, 56) / 2, topY, 56, accent);
	const int headerY = topY + 78;
	DrawText("  PILOT", leftX, headerY, 20, GRAY);
	drawRightText("K", leftX + ResultTableLayout::COL_K, headerY, 20, GRAY);
	drawRightText("A", leftX + ResultTableLayout::COL_A, headerY, 20, GRAY);
	drawRightText("K/D", leftX + ResultTableLayout::COL_KD, headerY, 20, GRAY);
	drawRightText("DMG", leftX + ResultTableLayout::COL_DMG, headerY, 20, GRAY);
	DrawLine(leftX, headerY + 28, leftX + ResultTableLayout::WIDTH, headerY + 28, ColorAlpha(GRAY, 0.4f));

	int y = drawResultTeamRows(allies, localId, leftX, headerY + 38, SKYBLUE);
	y = drawResultTeamRows(enemies, localId, leftX, y + ResultTableLayout::TEAM_GAP, ORANGE);
	const char *prompt = "R Rematch     ESC Menu";
	DrawText(prompt, screenW / 2 - MeasureText(prompt, 22) / 2, y + 28, 22, GRAY);
}

static void drawPilotNameTag(
	const GameContext &context,
	entt::entity entity,
	Vector2 screenPos,
	Color color,
	bool isTargeted,
	bool isAlly
) {
	const match::Pilot *pilot = context.match.findPilotByEntity(context.registry, entity);
	if (pilot == nullptr || pilot->name.empty())
		return;
	constexpr int FONT_SIZE = 12;
	const Color labelColor = isTargeted ? color : ColorAlpha(color, 0.75f);
	const int offsetY = isAlly ? 10 : 32;
	DrawText(pilot->name.c_str(), static_cast<int>(screenPos.x) + 20, static_cast<int>(screenPos.y) + offsetY, FONT_SIZE, labelColor);
}

BattlefieldHUDRenderer::BattlefieldHUDRenderer(Camera3D &camera, GameContext &context)
    : m_camera(camera), m_context(context), m_currentDt(0.0f)
{
}

void BattlefieldHUDRenderer::renderAll(float dt)
{
    setDt(dt);
    drawHUD();
    drawTexts();
    drawDamageNumbers(m_context.hudManager.getRenderingCamera());
    drawToasts();
}

void BattlefieldHUDRenderer::setDt(float dt)
{
    m_currentDt = dt;
}

void BattlefieldHUDRenderer::drawHUD()
{
    if (!m_context.registry.valid(m_context.currentPlayer))
        return;

    drawHealthBars();
    drawTargetable();
    drawAimCircle();
    drawMainUIFrame();
    drawSpeedBar();
    // drawThrustBar();
    drawAmmoCircle();
    drawCrosshair();
    if (m_context.registry.all_of<spaceship::tag::PlayerControlledMove>(m_context.currentPlayer)) {
        drawCursorArrow();
    }
    drawWarpStagingGuidance();
    drawCollisionWarning();
    drawMissileWarning();
}

void BattlefieldHUDRenderer::drawTexts()
{
    DrawFPS(10, 10);

    const Color textColor = SKYBLUE;
    int totalEntities = 0;
    auto hittableView = m_context.registry.view<collision::CollisionBody, physics::Position, combat::HP>();
    for (auto entity : hittableView)
    {
        if (hittableView.get<combat::HP>(entity).value > 0)
        {
            totalEntities++;
        }
    }
    DrawText(TextFormat("Entities: %d", totalEntities), 10, 30, 20, textColor);
    if (IsKeyDown(KEY_H)) {
        DrawText("Move: W S or Right click", 10, 50, 20, textColor);
        DrawText("Turn: Arrows or Mouse cursor", 10, 70, 20, textColor);
        DrawText("Fire: Space or Left click", 10, 90, 20, textColor);
        DrawText("Autopilot: P", 10, 110, 20, ORANGE);
    }

    drawFleetStatusBar(m_context);
    drawRedeployPrompt(m_context);
    drawSpectatorBanner(m_context);
    drawMatchResultBanner(m_context);
}

void BattlefieldHUDRenderer::drawHealthBars()
{
	if (!m_context.config.settings.showHPBar || !m_context.registry.valid(m_context.currentPlayer))
		return;

	const auto [playerPos, perception] =
		m_context.registry.try_get<const physics::Position, const combat::Perception>(m_context.currentPlayer);
	if (playerPos != nullptr) {
		drawSingleEntityHealthBar(m_context, m_camera, m_context.currentPlayer, playerPos->value);
	}
	if (perception == nullptr)
		return;

	for (const auto &[entity, pos] : perception->visible)
	{
		drawSingleEntityHealthBar(m_context, m_camera, entity, pos);
	}
}

void BattlefieldHUDRenderer::drawTargetable()
{
    auto [aimTargetPtr, playerPosPtr, playerFacPtr] = m_context.registry.try_get<weapon::AimTarget, physics::Position, faction::Faction>(m_context.currentPlayer);
    entt::entity targetedEntity = aimTargetPtr ? aimTargetPtr->entity : entt::null;
    Vector3 playerPos = playerPosPtr ? playerPosPtr->value : m_camera.target;
    faction::FacVal playerFac = playerFacPtr ? playerFacPtr->value : 0;

    Vector2 screenCenter = { GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f };
    float uiFrameRadius = getUIFrameRadius();

    m_animationAngle = wrapAngleDegree(m_animationAngle + 1.0f);

    const float blinkInterval = 0.1f;

    m_blinkTimer -= m_currentDt;
    if (targetedEntity != m_prevTargetedEntity) {
        m_blinkTimer = blinkInterval * 3;
    }
    m_prevTargetedEntity = targetedEntity;
    std::vector<std::tuple<entt::entity, Vector3, float, faction::FacVal>> posArr;
    const auto *perception = m_context.registry.try_get<combat::Perception>(m_context.currentPlayer);
    collectVisibleEnemies(perception, m_context.currentPlayer, playerPos, posArr);

    const float visualAllyRange = static_cast<float>(m_context.config.COMBAT_DIST) * 1.5f;
    collectVisibleAllies(m_context.registry, m_context.currentPlayer, playerPos, playerFac, visualAllyRange, posArr);

    for (auto [entity, pos, distance, isAlly]: posArr) {
        Color color = isAlly ? SKYBLUE : RED;

        const bool inFront = draw_utils::isInFrontOfCamera(pos, m_camera);
        Vector2 screenPos = inFront ? GetWorldToScreen(pos, m_camera) : Vector2Zeros;
        const bool onScreen = inFront &&
            (screenPos.x >= 0.0f && screenPos.x <= GetScreenWidth() &&
             screenPos.y >= 0.0f && screenPos.y <= GetScreenHeight());

        if (!onScreen)
        {
            if (isAlly)
                continue;
            if (m_context.registry.all_of<combat::tag::NoHudArrow>(entity))
                continue;

            Vector2 unitDir = draw_utils::getOffscreenIndicatorDirection(pos, m_camera);
            Vector2 arrowLoc = screenCenter + unitDir * (uiFrameRadius + 20);
            Vector2 left = { -unitDir.y, unitDir.x };

            DrawTriangle(
                arrowLoc + unitDir * 10,
                arrowLoc - left * 5,
                arrowLoc + left * 5,
                color);
            continue;
        }

        DrawCircleLines(screenPos.x, screenPos.y, 15, color);
        DrawCircleLines(screenPos.x, screenPos.y, 16, color);

        if (entity == targetedEntity)
        {
            float innerRad = 17 + 500.0f / distance;
            Color aimColor = MAROON;

            if (m_blinkTimer >= 0 && fmod(m_blinkTimer / blinkInterval, 2.0f) >= 1.0f) {
                aimColor = ColorAlpha(aimColor, 0.3f);
            }

            DrawRingLines(screenPos, innerRad, innerRad + 2, 90 + m_animationAngle, 180 + m_animationAngle, 12, aimColor);
            DrawRingLines(screenPos, innerRad, innerRad + 2, 270 + m_animationAngle, 360 + m_animationAngle, 12, aimColor);
            DrawLine(screenPos.x + innerRad + 2, screenPos.y, screenPos.x + innerRad + 7, screenPos.y, aimColor);
            DrawLine(screenPos.x - innerRad - 2, screenPos.y, screenPos.x - innerRad - 7, screenPos.y, aimColor);
            DrawLine(screenPos.x, screenPos.y + innerRad + 2, screenPos.x, screenPos.y + innerRad + 7, aimColor);
            DrawLine(screenPos.x, screenPos.y - innerRad - 2, screenPos.x, screenPos.y - innerRad - 7, aimColor);
        }

        drawPilotNameTag(m_context, entity, screenPos, color, entity == targetedEntity, isAlly != 0);

        if (!isAlly) {
            char txt[32];
            if (distance < 1000)
                snprintf(txt, sizeof(txt), "%.1fm", distance);
            else
                snprintf(txt, sizeof(txt), "%.2fkm", distance / 1000.0f);
            DrawText(txt, screenPos.x + 20, screenPos.y + 10, 20, MAROON);
        }
    }
}

void BattlefieldHUDRenderer::drawSpeedBar()
{
    if (!m_context.registry.all_of<physics::Velocity, spaceship::MaxSpeed, physics::Rotation>(m_context.currentPlayer))
        return;

    entt::entity entity = m_context.currentPlayer;
    const auto& velocity = m_context.registry.get<physics::Velocity>(entity);
    const auto& maxSpeed = m_context.registry.get<spaceship::MaxSpeed>(entity);
    const auto& rotation = m_context.registry.get<physics::Rotation>(entity);

    float currentSpeed = Vector3DotProduct(velocity.value, getForwardVector(rotation));
    float speedRatio = currentSpeed / (maxSpeed.value * 2);
    speedRatio = std::min(1.0, speedRatio > 0.5 ? 0.8 + 0.2 * ((speedRatio - 0.5) / 0.5) : speedRatio / 0.5 * 0.8);

    Vector2 center = getUIFrameCenter();
    float frameRadius = getUIFrameRadius();

    float speedBarRadius = frameRadius + 13;
    float speedBarThickness = 8;
    float startAngle = 240.0f - 90.0f;
    float maxAngleRange = 50.0f;
    float currentAngleRange = maxAngleRange * speedRatio;

    DrawRingLines(center, speedBarRadius - speedBarThickness/2, speedBarRadius + speedBarThickness/2,
                  startAngle, startAngle + maxAngleRange, 32, ColorAlpha(DARKGRAY, 0.8f));
    DrawRingLines(center, speedBarRadius - speedBarThickness/2 + 1, speedBarRadius + speedBarThickness/2 - 1,
                  startAngle, startAngle + maxAngleRange, 32, ColorAlpha(BLACK, 0.6f));

    Color speedColor = speedRatio > 0.8 ? ColorLerp(ORANGE, RED, (speedRatio - 0.8) / 0.2) : SKYBLUE;
    if (speedRatio > 0) {
        DrawRingLines(center, speedBarRadius - speedBarThickness/2 + 1, speedBarRadius + speedBarThickness/2 - 1,
                      startAngle, startAngle + currentAngleRange, 32, speedColor);
    }
    if (speedRatio > 0.7f) {
        DrawRingLines(center, speedBarRadius - speedBarThickness/2, speedBarRadius + speedBarThickness/2,
                      startAngle, startAngle + currentAngleRange, 32, ColorAlpha(speedColor, 0.5f));
    }

    float labelAngle = startAngle + maxAngleRange;
    float labelAngleRad = labelAngle * DEG2RAD;
    float labelRadius = speedBarRadius + speedBarThickness;
    Vector2 labelPos = {center.x + cosf(labelAngleRad) * labelRadius - MeasureText("SPEED", 11),
                       center.y + sinf(labelAngleRad) * labelRadius - 8};
    DrawText("SPEED", labelPos.x, labelPos.y, 11, WHITE);

    char speedText[16];
    snprintf(speedText, sizeof(speedText), "%.0f", currentSpeed);
    Vector2 valuePos = {center.x + cosf(labelAngleRad) * labelRadius - MeasureText(speedText, 14),
                        center.y + sinf(labelAngleRad) * labelRadius + 10};
    DrawText(speedText, valuePos.x, valuePos.y, 14, speedColor);

    if (maxSpeed.value > 0) {
        float safeSpeedRatio = 0.8f;
        float safeAngle = startAngle + (maxAngleRange * safeSpeedRatio);
        float safeAngleRad = safeAngle * DEG2RAD;

        Vector2 safeInner = {center.x + cosf(safeAngleRad) * (speedBarRadius - speedBarThickness/2 - 2),
                            center.y + sinf(safeAngleRad) * (speedBarRadius - speedBarThickness/2 - 2)};
        Vector2 safeOuter = {center.x + cosf(safeAngleRad) * (speedBarRadius + speedBarThickness/2 + 2),
                            center.y + sinf(safeAngleRad) * (speedBarRadius + speedBarThickness/2 + 2)};

        DrawLineEx(safeInner, safeOuter, 3.0f, BLUE);
    }
}

void BattlefieldHUDRenderer::drawThrustBar()
{
    if (!m_context.registry.all_of<physics::Velocity>(m_context.currentPlayer))
        return;

    float thrustRatio = 0.7f;

    Vector2 barPos = {GetScreenWidth() - 70.0f, GetScreenHeight() - 150.0f};
    Vector2 barSize = {20.0f, 100.0f};

    DrawRectangleRounded({barPos.x - 2, barPos.y - 2, barSize.x + 4, barSize.y + 4}, 0.2f, 8, ColorAlpha(DARKGRAY, 0.8f));
    DrawRectangleRounded({barPos.x, barPos.y, barSize.x, barSize.y}, 0.2f, 8, ColorAlpha(BLACK, 0.6f));

    float fillHeight = barSize.y * thrustRatio;
    Color thrustColor = thrustRatio > 0.8f ? YELLOW : (thrustRatio > 0.5f ? ORANGE : BLUE);
    DrawRectangleRounded({barPos.x, barPos.y + barSize.y - fillHeight, barSize.x, fillHeight}, 0.2f, 8, thrustColor);

    DrawText("THR", barPos.x - 5, barPos.y - 25, 16, WHITE);

    char thrustText[16];
    snprintf(thrustText, sizeof(thrustText), "%.0f%%", thrustRatio * 100);
    DrawText(thrustText, barPos.x - 15, barPos.y + barSize.y + 5, 14, WHITE);
}

void BattlefieldHUDRenderer::drawAimCircle()
{
    if (!m_context.registry.valid(m_context.currentPlayer))
        return;

    std::vector<Vector2> aimLocs;

    auto addWeaponAim = [&](entt::entity entity, Vector3 pos, Vector3 aim) {
        float dist = m_context.config.COMBAT_DIST;
        auto targetPtr = m_context.registry.try_get<weapon::AimTarget>(entity);
        if (targetPtr) {
            auto targetPosPtr = m_context.registry.try_get<physics::Position>(targetPtr->entity);
            if (targetPosPtr)
                dist = Vector3Distance(pos, targetPosPtr->value);
        }
        Vector3 position = pos + aim * dist;
        aimLocs.push_back(GetWorldToScreen(position, m_camera));
    };

    if (m_context.registry.all_of<physics::Position, weapon::AimDirection>(m_context.currentPlayer)) {
        auto [pos, aim] = m_context.registry.get<physics::Position, weapon::AimDirection>(m_context.currentPlayer);
        addWeaponAim(m_context.currentPlayer, pos.value, aim.value);
    }

    for (auto [weaponEntity, weaponParent, pos, aim] : m_context.registry.view<weapon::WeaponParent, physics::Position, weapon::AimDirection>().each()) {
        if (weaponParent.parent != m_context.currentPlayer) {
            continue;
        }
        addWeaponAim(weaponEntity, pos.value, aim.value);
    }
    Vector2 posSum = {0, 0};
    for (auto aimLoc : aimLocs) {
        posSum += aimLoc;
        DrawCircleLines(aimLoc.x, aimLoc.y, 10, ColorAlpha(SKYBLUE, 0.15));
    }
    if (!aimLocs.empty()) {
        DrawCircleLines(posSum.x / aimLocs.size(), posSum.y / aimLocs.size(), 30, SKYBLUE);
    }
}

void BattlefieldHUDRenderer::drawAmmoCircle()
{
    if (!m_context.registry.valid(m_context.currentPlayer))
        return;

    const int ammoTextSize = 20;

    std::vector<std::tuple<float, float, int>> weaponAmmo;

    const auto [ammoPtr, cooldownPtr, reloadPtr] =
        m_context.registry.try_get<const weapon::Ammo, const weapon::WeaponCooldown, const weapon::AmmoReload>(m_context.currentPlayer);
    if (ammoPtr != nullptr) {
        if (reloadPtr != nullptr && reloadPtr->timer < reloadPtr->cd)
            weaponAmmo.push_back({reloadPtr->timer, reloadPtr->cd, true});
        else
            weaponAmmo.push_back({ammoPtr->value, ammoPtr->maxValue, false});
    } else if (cooldownPtr != nullptr) {
        weaponAmmo.push_back({std::min(1.0f, cooldownPtr->timeSinceLastShot / cooldownPtr->shootCooldown), 1.0, false});
    }

    for (auto [weaponEntity, weaponParent, ammo] : m_context.registry.view<weapon::WeaponParent, weapon::Ammo>().each()) {
        if (weaponParent.parent != m_context.currentPlayer) {
            continue;
        }
        auto reloadPtr = m_context.registry.try_get<weapon::AmmoReload>(weaponEntity);
        if (reloadPtr && reloadPtr->timer < reloadPtr->cd)
            weaponAmmo.push_back({reloadPtr->timer, reloadPtr->cd, true});
        else
            weaponAmmo.push_back({ammo.value, ammo.maxValue, false});
    }

    for (auto [weaponEntity, weaponParent, cooldown] : m_context.registry.view<weapon::WeaponParent, weapon::WeaponCooldown>(entt::exclude<weapon::Ammo>).each()) {
        if (weaponParent.parent == m_context.currentPlayer) {
            weaponAmmo.push_back({std::min(1.0f, cooldown.timeSinceLastShot / cooldown.shootCooldown), 1.0, false});
        }
    }

    if (weaponAmmo.empty())
        return;

    if (weaponAmmo.size() > 8) {
        weaponAmmo.resize(8);
    }

    Vector2 frameCenter = getUIFrameCenter();
    float frameRadius = getUIFrameRadius();
    float circleRadius = ammoTextSize * 0.75f;

    std::vector<Vector2> positions;

    int weaponsPerSide = (weaponAmmo.size() + 1) / 2;
    int leftSideWeapons = weaponsPerSide;
    int rightSideWeapons = weaponAmmo.size() - leftSideWeapons;

    float leftStartAngle = 240.0f - 90.0f;
    float leftGapAngle = 10.0f;

    for (int i = 0; i < leftSideWeapons; i++) {
        float angle = leftStartAngle + (leftGapAngle * i);
        float angleRad = angle * DEG2RAD;
        float distance = frameRadius + 60;

        Vector2 pos = {
            frameCenter.x + cosf(angleRad) * distance,
            frameCenter.y + sinf(angleRad) * distance
        };
        positions.push_back(pos);
    }

    std::reverse(positions.begin(), positions.end());

    float rightStartAngle = 120.0f - 90.0f;
    float rightGapAngle = 10.0f;

    for (int i = 0; i < rightSideWeapons; i++) {
        float angle = rightStartAngle - (rightGapAngle * i);
        float angleRad = angle * DEG2RAD;
        float distance = frameRadius + 60;

        Vector2 pos = {
            frameCenter.x + cosf(angleRad) * distance,
            frameCenter.y + sinf(angleRad) * distance
        };
        positions.push_back(pos);
    }

    m_reloadAngleOffset += 300.0f * m_currentDt;
    if (m_reloadAngleOffset >= 360.0f)
        m_reloadAngleOffset = 0;

    for (size_t i = 0; i < weaponAmmo.size() && i < positions.size(); i++) {
        Vector2 circleCenter = positions[i];
        auto [currentAmmo, maxAmmo, isReload] = weaponAmmo[i];
        float ammoRatio = maxAmmo > 0 ? currentAmmo / maxAmmo : 0.0f;

        DrawRingLines(circleCenter, circleRadius - 2, circleRadius + 2, 0, 360, 24, ColorAlpha(DARKGRAY, 0.8f));
        DrawRingLines(circleCenter, circleRadius - 1, circleRadius + 1, 0, 360, 24, ColorAlpha(BLACK, 0.6f));

        float startAngle = 0 - 90.0f;
        float endAngle = startAngle + (360 * ammoRatio);
        Color ammoColor = isReload ? SKYBLUE : (ammoRatio > 0.3f ? SKYBLUE : (ammoRatio > 0.1f ? YELLOW : RED));

        if (ammoRatio > 0) {
            if (!isReload)
                DrawRingLines(circleCenter, circleRadius - 2, circleRadius + 2, startAngle, endAngle, 32, ammoColor);
            else {
                const int segments = 4;
                for (int seg = 0; seg < segments; seg++) {
                    float angle = seg * 360.0f / segments + m_reloadAngleOffset;
                    DrawRingLines(circleCenter, circleRadius, circleRadius, angle, angle + 360.0f / segments / 2, 2, BLUE);
                }
            }
        }

        char ammoText[4];
        snprintf(ammoText, sizeof(ammoText), "%i", (int)currentAmmo + isReload);
        int textWidth = MeasureText(ammoText, ammoTextSize);
        DrawText(ammoText, circleCenter.x - textWidth/2, circleCenter.y - 7, ammoTextSize, WHITE);

        char weaponNum[4];
        snprintf(weaponNum, sizeof(weaponNum), "%zu", i + 1);
        int numWidth = MeasureText(weaponNum, 10);
        DrawText(weaponNum, circleCenter.x - numWidth/2, circleCenter.y - circleRadius - 15, 10, LIGHTGRAY);
    }
}

void BattlefieldHUDRenderer::drawCrosshair()
{
    Vector2 center = {GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};

    float size = 15;
    float gap = 5;
    float thickness = 2;

    DrawRectangle(center.x - size - gap, center.y - thickness/2, size, thickness, WHITE);
    DrawRectangle(center.x + gap, center.y - thickness/2, size, thickness, WHITE);

    DrawRectangle(center.x - thickness/2, center.y - size - gap, thickness, size, WHITE);
    DrawRectangle(center.x - thickness/2, center.y + gap, thickness, size, WHITE);
}

void BattlefieldHUDRenderer::drawMainUIFrame()
{
    Vector2 center = getUIFrameCenter();
    float radius = getUIFrameRadius();
    float startAngle = 45.0f - 90.0f;
    float endAngle = 315.0f - 90.0f;

    DrawRingLines(center, radius, radius + 3, startAngle, endAngle, 64, ColorAlpha(SKYBLUE, 0.8f));

    for (int i = 0; i <= 10; i++) {
        float tickAngle = startAngle + (endAngle - startAngle) * i / 10.0f;
        float tickRadius1 = radius - 5;
        float tickRadius2 = (i % 2 == 0) ? radius - 10 : radius - 15;

        float angleRad = tickAngle * DEG2RAD;
        Vector2 tickStart = {center.x + cosf(angleRad) * tickRadius1, center.y + sinf(angleRad) * tickRadius1};
        Vector2 tickEnd = {center.x + cosf(angleRad) * tickRadius2, center.y + sinf(angleRad) * tickRadius2};

        DrawLineEx(tickStart, tickEnd, 2.0f, ColorAlpha(SKYBLUE, 0.7f));
    }
}

void BattlefieldHUDRenderer::drawCursorArrow()
{
    Vector2 mousePos = GetMousePosition();
    Vector2 screenCenter = {GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};

    Vector2 direction = Vector2Subtract(mousePos, screenCenter);
    float distance = Vector2Length(direction);

    if (distance > 0) {
        Vector2 normalizedDir = Vector2Normalize(direction);

        m_speedAnimationTime += m_currentDt * 1.0f;

        float arrowSpacing = 40.0f;
        float arrowSpeed = 200.0f;
        int numArrows = (int)(distance / arrowSpacing) + 1;

        for (int i = 0; i < numArrows; i++) {
            float baseOffset = i * arrowSpacing;
            float animOffset = fmod(m_speedAnimationTime * arrowSpeed, arrowSpacing);
            float totalOffset = baseOffset + animOffset;

            if (totalOffset >= distance) continue;

            Vector2 arrowPos = Vector2Add(screenCenter,
                Vector2Scale(normalizedDir, totalOffset));

            float progress = totalOffset / distance;
            float alpha = 1.0f - (progress * 0.3f);
            float arrowSize = 8.0f * (1.0f - progress * 0.2f);

            Vector2 arrowTip = Vector2Add(arrowPos, Vector2Scale(normalizedDir, arrowSize));
            Vector2 arrowLeft = Vector2Add(arrowPos, Vector2Scale(Vector2Rotate(normalizedDir, -2.5f), arrowSize * 0.6f));
            Vector2 arrowRight = Vector2Add(arrowPos, Vector2Scale(Vector2Rotate(normalizedDir, 2.5f), arrowSize * 0.6f));

            Color arrowColor = ColorAlpha(SKYBLUE, alpha * 0.9f);
            Color arrowBorder = ColorAlpha(DARKBLUE, alpha * 0.7f);

            DrawTriangle(Vector2Add(arrowTip, {1, 1}),
                        Vector2Add(arrowLeft, {1, 1}),
                        Vector2Add(arrowRight, {1, 1}),
                        arrowBorder);

            DrawTriangle(arrowTip, arrowLeft, arrowRight, arrowColor);
        }
    }

    float lineThickness = 1.0f;
    Color lineColor = ColorAlpha(SKYBLUE, 0.3f);
    DrawLineEx(screenCenter, mousePos, lineThickness, lineColor);

    float circleRadius = 8.0f;
    Color circleColor = WHITE;
    Color circleBorder = ColorAlpha(BLACK, 0.8f);

    DrawCircleV(mousePos, circleRadius + 1, circleBorder);
    DrawCircleV(mousePos, circleRadius, circleColor);
    DrawCircleV(mousePos, 2.0f, SKYBLUE);

    DrawCircleV(screenCenter, 4.0f, ColorAlpha(SKYBLUE, 0.8f));
    DrawCircleV(screenCenter, 2.0f, WHITE);
}

void BattlefieldHUDRenderer::drawWarpStagingGuidance() {
    const auto *staging = m_context.registry.try_get<warp::WarpStaging>(m_context.currentPlayer);
    if (staging == nullptr) return;
    const auto *pos = m_context.registry.try_get<physics::Position>(m_context.currentPlayer);
    const auto *rot = m_context.registry.try_get<physics::Rotation>(m_context.currentPlayer);
    if (pos == nullptr || rot == nullptr) return;

    // Edge case: if position is inside destinationBounds, all directions valid, no arrows needed
    const bool insideDest = staging->destinationBounds.contains(pos->value);
    if (insideDest) return;

    const Vector3 fwd = getForwardVector(rot->value);
    const Ray ray{pos->value, fwd};
    const RayCollision boxCol = GetRayCollisionBox(ray, staging->destinationBounds.toRaylib());
    if (boxCol.hit) return; // Crosshair already inside destination box

    // Compute screen direction pointing to destination box center relative to ship orientation
    const Vector3 destCenter = staging->destinationBounds.getCenter();
    const Vector2 screenCenter{GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};
    const Vector3 toDest = destCenter - pos->value;
    const Vector3 shipRight = getRightVector(rot->value);
    const Vector3 shipUp = getUpVector(rot->value);
    Vector2 dir{
        -Vector3DotProduct(toDest, shipRight),
        -Vector3DotProduct(toDest, shipUp)
    };
    if (Vector2LengthSqr(dir) < 0.001f) dir = Vector2{0.0f, -1.0f};
    const Vector2 normDir = Vector2Normalize(dir);

    // Draw animated moving chevron arrows radiating from crosshair toward destination
    const float arrowSpacing = 35.0f;
    const float arrowSpeed = 120.0f;
    const float minRadius = 60.0f;
    const float maxRadius = 180.0f;
    const float animCycle = fmod(m_speedAnimationTime * arrowSpeed, arrowSpacing);
    for (float r = minRadius + animCycle; r <= maxRadius; r += arrowSpacing) {
        const Vector2 arrowPos = Vector2Add(screenCenter, Vector2Scale(normDir, r));
        const float alpha = 1.0f - ((r - minRadius) / (maxRadius - minRadius));
        const float size = 12.0f;
        const Vector2 arrowTip = Vector2Add(arrowPos, Vector2Scale(normDir, size));
        const Vector2 arrowLeft = Vector2Add(arrowPos, Vector2Scale(Vector2Rotate(normDir, -2.5f), size * 0.7f));
        const Vector2 arrowRight = Vector2Add(arrowPos, Vector2Scale(Vector2Rotate(normDir, 2.5f), size * 0.7f));
        DrawTriangle(arrowTip, arrowLeft, arrowRight, ColorAlpha(ORANGE, alpha * 0.85f));
    }
}

void BattlefieldHUDRenderer::drawCollisionWarning()
{
    if (!m_context.hudManager.hasCollisionWarnings())
        return;

    const auto &warnings = m_context.hudManager.getCollisionWarnings();
    float alpha = m_context.hudManager.getCollisionAlertAlpha();

    Vector2 screenCenter = {GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};
    float uiFrameRadius = getUIFrameRadius();

    for (const auto& [warningPos, distance]: warnings) {
        Vector2 screenPos = GetWorldToScreen(warningPos, m_camera);
        bool isOnScreen = (screenPos.x >= 0 && screenPos.x <= GetScreenWidth() &&
                           screenPos.y >= 0 && screenPos.y <= GetScreenHeight() &&
                           draw_utils::isInFrontOfCamera(warningPos, m_camera));

        if (isOnScreen) {
            float pulseRadius = 20.0f + 10.0f * (alpha - 0.7f) * 3.33f;
            DrawCircleLines(screenPos.x, screenPos.y, pulseRadius, ColorAlpha(RED, alpha));
            DrawCircleLines(screenPos.x, screenPos.y, pulseRadius + 2, ColorAlpha(YELLOW, alpha * 0.7f));

            DrawText("!", screenPos.x - 4, screenPos.y - 10, 20, ColorAlpha(RED, alpha));
        } else {
            Vector2 directionToWarning = draw_utils::getOffscreenIndicatorDirection(warningPos, m_camera);

            char distText[32];
            snprintf(distText, sizeof(distText), "%.0fm", distance);
            int textWidth = MeasureText(distText, 20);
            Vector2 textPos = screenCenter + directionToWarning * (uiFrameRadius + 50);
            DrawText(distText, textPos.x - textWidth/2, textPos.y - 8, 20, ColorAlpha(RED, alpha));
        }
    }
}

namespace {
	Vector2 getTrianglePoint(Vector2 center, float radius, float angle) {
		float angleRad = angle * DEG2RAD;
		return Vector2{
			center.x + cosf(angleRad) * radius,
			center.y + sinf(angleRad) * radius
		};
	}

	void drawEquiTriangle(Vector2 center, float radius, float angle, Color color) {
		DrawTriangleLines(
			getTrianglePoint(center, radius, angle),
			getTrianglePoint(center, radius, angle + 120.0f),
			getTrianglePoint(center, radius, angle + 240.0f),
			color
		);
	}

	[[maybe_unused]] void drawEquiTriangleCorners(Vector2 center, float radius, float angle, Color color, float cornerRad) {
		for (int theta = 0; theta < 360; theta += 120) {
			drawEquiTriangle(getTrianglePoint(center, radius, angle + theta), cornerRad, angle + theta, color);
		}
	}
}

void BattlefieldHUDRenderer::drawMissileWarning()
{
    if (!m_context.hudManager.hasMissileWarnings())
        return;

    const auto &warnings = m_context.hudManager.getMissileWarnings();
    float alpha = m_context.hudManager.getMissileAlertAlpha();
	Color color = ColorLerp(ORANGE, MAROON, 0.5f);

    Vector2 screenCenter = {GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};
    float uiFrameRadius = getUIFrameRadius();

    for (const auto& [warningPos, distance]: warnings) {
        Vector2 screenPos = GetWorldToScreen(warningPos, m_camera);
        bool isOnScreen = (screenPos.x >= 0 && screenPos.x <= GetScreenWidth() &&
                           screenPos.y >= 0 && screenPos.y <= GetScreenHeight() &&
                           draw_utils::isInFrontOfCamera(warningPos, m_camera));

        if (isOnScreen) {
			Color aimColor = ColorAlpha(color, alpha);
            drawEquiTriangle(screenPos, 15, -90, ColorAlpha(color, alpha * 0.5f));
            drawEquiTriangle(screenPos, 15 + 4, -90, aimColor);

            DrawText("!", screenPos.x - 1, screenPos.y - 10, 20, ColorAlpha(color, alpha));
        } else {
            Vector2 directionToWarning = draw_utils::getOffscreenIndicatorDirection(warningPos, m_camera);

            char distText[32];
            snprintf(distText, sizeof(distText), "%.0fm", distance);
            int textWidth = MeasureText(distText, 20);
            Vector2 textPos = screenCenter + directionToWarning * (uiFrameRadius + 50);
            DrawText(distText, textPos.x - textWidth / 2, textPos.y - 8, 20, ColorAlpha(color, alpha));
        }
    }
}

void BattlefieldHUDRenderer::drawDamageNumbers(const Camera3D &camera)
{
    if (!m_context.config.settings.showDamageNumbers)
        return;

    for (const auto &d : m_context.hudManager.getActiveDamageNumbers()) {
        if (!draw_utils::isInFrontOfCamera(d.worldPos, camera))
            continue;

        Vector2 screen = GetWorldToScreen(d.worldPos, camera);
        if (screen.x < -100 || screen.x > GetScreenWidth() + 100 ||
            screen.y < -100 || screen.y > GetScreenHeight() + 100)
            continue;

        float progress = d.timer / d.maxDuration;
        float alpha = (progress > 0.7f) ? (1.0f - (progress - 0.7f) / 0.3f) : 1.0f;
        alpha *= m_context.config.hud.damageNumbers.opacity;
        Color baseColor = hitTypeToColor(d.hitType);
        Color drawColor = ColorAlpha(baseColor, alpha);

        int dmgInt = static_cast<int>(std::round(d.totalDamage));
        const char *txt = TextFormat("%d", dmgInt);
        int sz = static_cast<int>(m_context.config.hud.damageNumbers.fontSize * d.scale);
        int w = MeasureText(txt, sz);

        DrawText(txt, static_cast<int>(screen.x) - w / 2, static_cast<int>(screen.y) - 24 - sz / 2, sz, drawColor);
    }
}

void BattlefieldHUDRenderer::drawWarningToastItem(const HudManager::ActiveToast &t, Vector2 slotPos, float alpha)
{
    const auto &cfg = m_context.config.hud.warningToasts;
    const int fontSize = cfg.fontSize;
    const int msgWidth = MeasureText(t.text.c_str(), fontSize);
    const float x = slotPos.x - msgWidth / 2.0f;
    const float y = slotPos.y - 12.0f;

    const float pulseAlpha = (t.color.a > 0) ? (t.color.a / 255.0f) * alpha : alpha;
    const float halfPadX = cfg.boxPaddingX / 2.0f;

    DrawRectangle(static_cast<int>(x - halfPadX), static_cast<int>(y - 5), msgWidth + cfg.boxPaddingX, cfg.boxHeight, ColorAlpha(RED, pulseAlpha * cfg.fillOpacity));
    DrawRectangleLines(static_cast<int>(x - halfPadX), static_cast<int>(y - 5), msgWidth + cfg.boxPaddingX, cfg.boxHeight, ColorAlpha(RED, pulseAlpha));
    DrawText(t.text.c_str(), static_cast<int>(x), static_cast<int>(y), fontSize, ColorAlpha(RED, pulseAlpha));
}

void BattlefieldHUDRenderer::drawToasts()
{
    int leftLogIndex = 0;
    float leftBaseY = static_cast<float>(GetScreenHeight()) - 180.0f;

    for (const auto &t : m_context.hudManager.getActiveToasts()) {
        float progress = (t.maxDuration > 0.0f) ? (t.timer / t.maxDuration) : 0.0f;
        float alpha = (progress > 0.8f) ? (1.0f - (progress - 0.8f) / 0.2f) : 1.0f;
        Color col = ColorAlpha(t.color, alpha);

        if (t.slot == ToastSlot::LEFT_LOG) {
            if (!m_context.config.settings.showKillLogs)
                continue;
            float yPos = leftBaseY - (leftLogIndex * (t.fontSize + 8.0f));
            DrawRectangle(15, static_cast<int>(yPos - 2), MeasureText(t.text.c_str(), t.fontSize) + 12, t.fontSize + 4, ColorAlpha(BLACK, 0.4f * alpha));
            DrawText(t.text.c_str(), 20, static_cast<int>(yPos), t.fontSize, col);
            leftLogIndex++;
        } else if (t.slot == ToastSlot::TOP_NOTIF) {
            if (!m_context.config.settings.showToasts)
                continue;
            int w = MeasureText(t.text.c_str(), t.fontSize);
            float xPos = (GetScreenWidth() - w) * 0.5f;
            float yPos = 80.0f;
            DrawRectangle(static_cast<int>(xPos - 16), static_cast<int>(yPos - 4), w + 32, t.fontSize + 8, ColorAlpha(BLACK, 0.6f * alpha));
            DrawRectangleLines(static_cast<int>(xPos - 16), static_cast<int>(yPos - 4), w + 32, t.fontSize + 8, ColorAlpha(t.color, 0.8f * alpha));
            DrawText(t.text.c_str(), static_cast<int>(xPos), static_cast<int>(yPos), t.fontSize, col);
        } else if (t.slot == ToastSlot::CENTER) {
            if (!m_context.config.settings.showToasts)
                continue;
            int w = MeasureText(t.text.c_str(), t.fontSize);
            float xPos = (GetScreenWidth() - w) * 0.5f;
            float yPos = (GetScreenHeight() - t.fontSize) * 0.5f;
            DrawRectangle(static_cast<int>(xPos - 16), static_cast<int>(yPos - 6), w + 32, t.fontSize + 12, ColorAlpha(BLACK, 0.6f * alpha));
            DrawRectangleLines(static_cast<int>(xPos - 16), static_cast<int>(yPos - 6), w + 32, t.fontSize + 12, ColorAlpha(t.color, 0.8f * alpha));
            DrawText(t.text.c_str(), static_cast<int>(xPos), static_cast<int>(yPos), t.fontSize, col);
        } else if (t.slot >= ToastSlot::WARNING_TOP) {
            if (!m_context.config.settings.showToasts)
                continue;
            const Vector2 center = getUIFrameCenter();
            const float radius = getUIFrameRadius();
            const float offsetY = m_context.config.hud.warningToasts.slotOffsetY;
            Vector2 slotPos{center.x, center.y - radius - 35.0f};
            if (t.slot == ToastSlot::WARNING_LEFT)
                slotPos = {center.x - radius * 0.85f, center.y - radius - offsetY};
            else if (t.slot == ToastSlot::WARNING_RIGHT)
                slotPos = {center.x + radius * 0.85f, center.y - radius - offsetY};
            drawWarningToastItem(t, slotPos, alpha);
        } else {
            if (!m_context.config.settings.showToasts)
                continue;
            DrawText(t.text.c_str(), static_cast<int>(t.screenPos.x), static_cast<int>(t.screenPos.y), t.fontSize, col);
        }
    }
}

Vector2 BattlefieldHUDRenderer::getUIFrameCenter() const
{
    return {GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f};
}

float BattlefieldHUDRenderer::getUIFrameRadius() const
{
    return fminf(GetScreenWidth(), GetScreenHeight()) * 0.25f;
}
