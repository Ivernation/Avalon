
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>

#include <optional>
#include <cmath>
#include <iostream>
#include <algorithm>
#include <vector>
#include <string>
#include <array>
#include <random>
#include <memory>

#include "TerrainManager.h"

// =====================================
// HELPER: RECTANGLE OVERLAP
// =====================================

bool overlaps(
    const sf::FloatRect& a,
    const sf::FloatRect& b
) {
    return
        a.position.x < b.position.x + b.size.x &&
        a.position.x + a.size.x > b.position.x &&
        a.position.y < b.position.y + b.size.y &&
        a.position.y + a.size.y > b.position.y;
}

// Combat-only target area. The zombie's physical body remains unchanged,
// but its upper hit area reaches approximately the player's 150 px jump apex.
sf::FloatRect getZombieCombatHitbox(const sf::FloatRect& bodyBounds) {
    constexpr float jumpReach = 150.f;
    return sf::FloatRect(
        {bodyBounds.position.x, bodyBounds.position.y - jumpReach},
        {bodyBounds.size.x, bodyBounds.size.y + jumpReach}
    );
}

// =====================================
// ZOMBIE DATA
// =====================================

struct Zombie {

    sf::RectangleShape body;

    float scale = 2.5f;
    float velocityY = 0.f;
    float health = 50.f;
    float maxHealth = 50.f;
    float damage = 10.f;
    float speed = 200.f;
    float jumpStrength = -750.f;
    float attackRange = 20.f;
    sf::Vector2f spawnPosition{};
    std::string debugName = "NPC";
    float gravity = 1200.f;
    float damageCooldown = 0.f;
    float attackTimer = 0.f;
    float animationTimer = 0.f;
    int animationFrame = 0;
    float deathTimer = 0.f;
    int deathFrame = 0;

    bool onGround = false;
    bool facingRight = false;
    bool attacking = false;
    bool attackDamageApplied = false;
    bool alive = true;
    bool dying = false;
    bool alerted = false;
    bool jumpsAtElevatedPlayer = false;
    bool gifNpc = false;
    int gifNumber = 0;
    int dropGifNumber = 0;
    float dropScale = 1.f;
    char dropType = 'p';
    int dropPngNumber = 0;

    Zombie(
        sf::Vector2f position,
        float objectScale,
        float objectDamage = 10.f,
        float objectHealth = 50.f,
        float objectSpeed = 200.f,
        float objectJumpStrength = -750.f,
        int objectGifNumber = 0,
        sf::Vector2u gifSize = {},
        float objectAttackRange = 20.f
    ) {

        scale = objectScale;
        damage = objectDamage;
        health = objectHealth;
        maxHealth = objectHealth;
        speed = objectSpeed;
        jumpStrength = objectJumpStrength;
        attackRange = objectAttackRange;
        spawnPosition = position;
        gifNpc = objectGifNumber > 0;
        gifNumber = objectGifNumber;

        if (gifNpc && gifSize.x > 0 && gifSize.y > 0) {
            body.setSize({
                static_cast<float>(gifSize.x) * scale,
                static_cast<float>(gifSize.y) * scale
            });
        } else {
            body.setSize({20.f * scale, 28.f * scale});
        }

        body.setPosition(position);
        body.setFillColor(sf::Color::Transparent);
    }
};

struct GroundItem {
    int gifNumber = 0;
    sf::Vector2f position{};
    float baseY = 0.f;
    float scale = 1.f;
    char type = 'p';
    int pngNumber = 0;
    float bobTimer = 0.f;
    float velocityY = 0.f;
    bool onGround = false;
    bool collected = false;
    std::unique_ptr<sf::Texture> scrollTexture;
};

// =====================================
// MAIN
// =====================================

int main() {

    // =====================================
    // PLAYER TEXTURES
    // =====================================

    sf::Texture idleTexture;
    sf::Texture runTexture;
    sf::Texture jumpTexture;
    sf::Texture fallTexture;
    sf::Texture attackTexture;
    sf::Texture apexTexture;

    if (!idleTexture.loadFromFile("assets/Player/Idle.png") ||
        !runTexture.loadFromFile("assets/Player/Run.png") ||
        !jumpTexture.loadFromFile("assets/Player/Jump.png") ||
        !fallTexture.loadFromFile("assets/Player/Fall.png") ||
        !attackTexture.loadFromFile("assets/Player/Attack.png") ||
        !apexTexture.loadFromFile("assets/Player/Apex.png")) {

        std::cerr << "Failed to load player textures.\n";
        return -1;
    }

    sf::Sprite playerSprite(idleTexture);

    // =====================================
    // ZOMBIE TEXTURE
    // =====================================

    sf::Texture zombieTexture;

    if (!zombieTexture.loadFromFile("assets/Zombie/Zombie.png")) {
        std::cerr << "Failed to load zombie texture.\n";
        return -1;
    }

    // =====================================
    // BACKGROUND
    // =====================================

    sf::Texture backgroundTexture;

    if (!backgroundTexture.loadFromFile("assets/Background/Background.png")) {
        std::cerr << "Failed to load forest background.\n";
        return -1;
    }

    sf::Sprite backgroundSprite(backgroundTexture);

    const float backgroundWidth =
        static_cast<float>(backgroundTexture.getSize().x);

    const int backgroundRepeats = 300;

    // =====================================
    // WINDOW
    // =====================================

    sf::RenderWindow window(
        sf::VideoMode({1200, 700}),
        "Avalon"
    );

    window.setFramerateLimit(120);
    window.setMouseCursorVisible(false);

    // =====================================
    // DEBUG COORDINATE FONT
    // =====================================

    sf::Font debugFont;

    const bool debugFontLoaded =
        debugFont.openFromFile("C:/Windows/Fonts/arial.ttf");

    if (!debugFontLoaded) {
        std::cerr << "Could not load Arial for the coordinate overlay.\n";
    }

    sf::Text debugText(debugFont);
    debugText.setCharacterSize(20);
    debugText.setFillColor(sf::Color::White);
    debugText.setOutlineColor(sf::Color::Black);
    debugText.setOutlineThickness(1.f);
    debugText.setPosition({20.f, 45.f});

    bool showCoordinates = false;
    bool debugToggleKeyHeld = false;

    // =====================================
    // CAMERA
    // =====================================

    sf::View camera(
        sf::FloatRect(
            {0.f, 0.f},
            {1200.f, 700.f}
        )
    );

    sf::Vector2f cameraPosition(625.f, 440.f);

    const float mainGroundY = 729.f;
    const float groundCameraOffset = -280.f;
    const float cameraSmoothness = 5.f;

    bool mainGroundCameraLock = false;

    // =====================================
    // TERRAIN
    // =====================================

    TerrainManager terrain;

    if (!terrain.loadLevel("levels/level1.txt"))
        return 1;

    terrain.setWorldWidth(backgroundWidth * backgroundRepeats, mainGroundY);

    // =====================================
    // PLAYER
    // =====================================

    sf::RectangleShape player(sf::Vector2f(50.f, 80.f));

    player.setPosition({900.f, 400.f});
    player.setFillColor(sf::Color::Transparent);

    float playerHealth = 100.f;
    sf::Vector2f checkpointRespawnPosition(900.f, 400.f);
    bool onGround = false;
    float velocityY = 0.f;
    float jumpStrength = -600.f;
    float gravity = 1200.f;
    int jumpsRemaining = 2; // Ground jump + one weaker mid-air jump.
    float speed = 300.f;
    bool moving = false;
    bool facingRight = true;

    // Ladder climbing areas are loaded from .m entries.
    bool climbing = false;
    int activeLadderIndex = -1;
    const float ladderClimbSpeed = 150.f;
    float ladderSideJumpTimer = 0.f;
    float ladderSideJumpDirection = 0.f;

    // =====================================
    // PLAYER ATTACK
    // =====================================

    bool attacking = false;
    float attackTimer = 0.f;

    // The original six-frame attack took 0.54 seconds. Reduce the full
    // attack/repeat interval by 40%, while keeping all six animation frames.
    const float attackDuration = 0.54f * 0.60f;
    const float attackFrameDuration = attackDuration / 6.f;
    const float attackCooldownDuration = attackDuration;
    float attackCooldown = 0.f;

    // A critical hit temporarily prevents another jump to stop jump-attack spam.
    float jumpCooldownTimer = 0.f;
    constexpr float criticalJumpCooldownDuration = 2.f;

    // =====================================
    // PLAYER DAMAGE COOLDOWN
    // =====================================

    float playerDamageCooldown = 0.f;

    // =====================================
    // ZOMBIE SPAWNS
    // =====================================

    std::vector<Zombie> zombies;
    std::vector<GroundItem> groundItems;
    bool scrollOpen = false;
    std::mt19937 randomGenerator(std::random_device{}());

    auto addGroundItem = [&](int gifNumber, sf::Vector2f position,
                             float itemScale, char itemType, int pngNumber) {
        if (gifNumber < 1 || gifNumber > 50 || itemScale <= 0.f ||
            (itemType != 's' && itemType != 'p')) return;
        if (!terrain.loadAnimatedNPC(gifNumber)) {
            std::cerr << "Could not load item GIF " << gifNumber << '\n';
            return;
        }
        GroundItem item;
        item.gifNumber = gifNumber;
        item.position = position;
        item.baseY = position.y;
        item.scale = itemScale;
        item.type = itemType;
        item.pngNumber = itemType == 's' ? pngNumber : 0;
        groundItems.push_back(std::move(item));
    };

    for (const auto& itemSpawn : terrain.getItemSpawns()) {
        addGroundItem(itemSpawn.gifNumber, itemSpawn.position, itemSpawn.scale,
                      itemSpawn.type, itemSpawn.pngNumber);
    }

    for (const auto& spawn : terrain.getNPCSpawns()) {
        const std::size_t npcCountBeforeSpawn = zombies.size();
        if (spawn.type == "zombie") {
            zombies.emplace_back(
                spawn.position, spawn.scale, spawn.damage, spawn.health,
                spawn.speed, -750.f
            );
            std::bernoulli_distribution jumperTrait(0.20);
            zombies.back().jumpsAtElevatedPlayer = jumperTrait(randomGenerator);
            zombies.back().debugName = "Zombie";
        }
        else if (spawn.type == "gif") {
            terrain.loadAnimatedNPC(spawn.animatedNumber);
            const sf::Vector2u gifSize =
                terrain.getAnimatedNPCSize(spawn.animatedNumber);
            if (gifSize.x == 0 || gifSize.y == 0) {
                std::cerr << "Could not initialise GIF NPC "
                          << spawn.animatedNumber << '\n';
                continue;
            }
            zombies.emplace_back(
                spawn.position, spawn.scale, spawn.damage, spawn.health,
                spawn.speed, spawn.jumpStrength, spawn.animatedNumber, gifSize,
                spawn.attackRange
            );
            zombies.back().debugName = "GIF " + std::to_string(spawn.animatedNumber);
            // GIF NPCs deliberately do not receive the random 20% leap trait.
            zombies.back().jumpsAtElevatedPlayer = false;
        }

        if (zombies.size() > npcCountBeforeSpawn) {
            Zombie& created = zombies.back();
            created.dropGifNumber = spawn.dropGifNumber;
            created.dropScale = spawn.dropScale;
            created.dropType = spawn.dropType;
            created.dropPngNumber = spawn.dropPngNumber;
        }
    }

    // =====================================
    // SOUND EFFECTS
    // =====================================

    sf::SoundBuffer swordBuffer;
    sf::SoundBuffer walkingBuffer;
    sf::SoundBuffer zombieHitBuffer;
    sf::SoundBuffer playerKillBuffer;

    std::array<sf::SoundBuffer, 3> zombieNoticeBuffers;

    const bool swordLoaded =
        swordBuffer.loadFromFile("assets/SFX/Payer/Sword-Hit.mp3");

    const bool walkingLoaded =
        walkingBuffer.loadFromFile("assets/SFX/Payer/walking.mp3");

    const bool zombieHitLoaded =
        zombieHitBuffer.loadFromFile("assets/SFX/Zombie/Zombie-Hit.mp3");

    const bool playerKillLoaded =
        playerKillBuffer.loadFromFile("assets/SFX/Zombie/Zombie-Player-kill.mp3");

    const std::array<std::string, 3> zombieNoticePaths = {
        "assets/SFX/Zombie/Zombie(1).mp3",
        "assets/SFX/Zombie/Zombie(2).mp3",
        "assets/SFX/Zombie/Zombie(3).mp3"
    };

    for (std::size_t i = 0; i < zombieNoticeBuffers.size(); ++i) {
        if (!zombieNoticeBuffers[i].loadFromFile(zombieNoticePaths[i])) {
            std::cerr << "Could not load " << zombieNoticePaths[i] << '\n';
        }
    }

    if (!swordLoaded)
        std::cerr << "Could not load player sword sound.";

    if (!walkingLoaded)
        std::cerr << "Could not load player walking sound.";

    if (!zombieHitLoaded)
        std::cerr << "Could not load zombie hit sound.";

    if (!playerKillLoaded)
        std::cerr << "Could not load player-kill sound.";

    sf::Sound swordSound(swordBuffer);
    sf::Sound walkingSound(walkingBuffer);
    sf::Sound zombieHitSound(zombieHitBuffer);
    sf::Sound playerKillSound(playerKillBuffer);
    sf::Sound zombieNoticeSound(zombieNoticeBuffers[0]);

    walkingSound.setLooping(true);

    std::uniform_int_distribution<int> zombieNoticePick(0, 2);

    auto dropNpcItem = [&](const Zombie& npc) {
        if (npc.dropGifNumber <= 0) return;
        addGroundItem(
            npc.dropGifNumber,
            {npc.body.getPosition().x, npc.body.getPosition().y},
            npc.dropScale, npc.dropType, npc.dropPngNumber
        );
    };

    // Resolve the sword hit on the same frame as the mouse press.
    // Critical hits require the player to be falling while S is held.
    auto performPlayerAttack = [&](bool criticalHit) -> bool {
        if (showCoordinates || attacking || attackCooldown > 0.f)
            return false;

        attacking = true;
        attackTimer = 0.f;
        attackCooldown = attackCooldownDuration;
        if (criticalHit)
            jumpCooldownTimer = criticalJumpCooldownDuration;
        swordSound.play();

        sf::FloatRect attackBounds = player.getGlobalBounds();
        constexpr float swordReach = 60.f;
        attackBounds.size.x += swordReach;
        if (!facingRight)
            attackBounds.position.x -= swordReach;

        const float damage = criticalHit ? 40.f : 20.f;

        for (auto& zombie : zombies) {
            if (!zombie.alive)
                continue;

            if (!overlaps(
                attackBounds,
                getZombieCombatHitbox(zombie.body.getGlobalBounds())
            ))
                continue;

            zombie.health -= damage;
            std::cout << (criticalHit ? "Critical hit! Zombie health: "
                                      : "Zombie health: ")
                      << zombie.health << '\n';

            if (zombie.health <= 0.f) {
                zombie.alive = false;
                zombie.dying = true;
                zombie.deathTimer = 0.f;
                zombie.deathFrame = 0;
                zombie.attacking = false;
                dropNpcItem(zombie);
                std::cout << "NPC defeated!\n";
            }
        }

        return true;
    };

    // =====================================
    // BACKGROUND MUSIC (STREAMING)
    // =====================================

    sf::Music backgroundMusic;

    const std::array<std::string, 4> backgroundMusicPaths = {
        "assets/SFX/Backgroung-Music/track(1).mp3",
        "assets/SFX/Backgroung-Music/track(2).mp3",
        "assets/SFX/Backgroung-Music/track(3).mp3",
        "assets/SFX/Backgroung-Music/track(4).mp3"
    };

    int backgroundTrackIndex = -1;

    backgroundMusic.setVolume(45.f);

    auto playNextBackgroundTrack = [&]() -> bool {

        for (int attempt = 0; attempt < 4; ++attempt) {

            int nextTrack =
                (backgroundTrackIndex + 1 + attempt) % 4;

            if (backgroundMusic.openFromFile(backgroundMusicPaths[nextTrack])) {

                backgroundTrackIndex = nextTrack;

                backgroundMusic.setVolume(45.f);
                backgroundMusic.play();

                std::cout << "Playing background track "
                          << (backgroundTrackIndex + 1)
                          << '\n';

                return true;
            }

            std::cerr << "Failed to open music: "
                      << backgroundMusicPaths[nextTrack]
                      << '\n';
        }

        return false;
    };

    // The first track intentionally waits 20 seconds.
    bool musicAvailable = false;
    bool waitingForMusic = true;
    float musicGapTimer = 20.f;

    // =====================================
    // PLAYER DASH
    // =====================================

    bool dashing = false;
    bool dashAnimationActive = false;
    float dashTimer = 0.f;
    float dashAnimationTimer = 0.f;
    float dashDirection = 1.f;
    float dashCooldownTimer = 0.f;
    float dashInvulnerabilityTimer = 0.f;

    const float dashBaseDistance = 100.f;
    const float dashDuration = 0.18f;
    float dashTravelDistance = dashBaseDistance;
    int dashThirdZombieIndex = -1;
    const float dashCooldownDuration = 0.8f;
    const float dashFrameDuration = dashDuration / 3.f;

    // =====================================
    // PLAYER HEALTH REGENERATION
    // =====================================

    float healthRegenTimer = 0.f;

    // =====================================
    // ENEMY ALERT SOUND TIMING
    // =====================================

    bool enemyNoticingPlayer = false;
    bool enemyWasNoticingPlayer = false;
    float zombieNoticeTimer = 0.f;
    bool playerKillSoundPlayed = false;

    // =====================================
    // ANIMATION
    // =====================================

    sf::Clock animationClock;

    int currentFrame = 0;
    float animationSpeed = 0.12f;

    const sf::Texture* previousTexture = nullptr;

    // =====================================
    // TIMING
    // =====================================

    sf::Clock deltaClock;

    // =====================================
    // GAME LOOP
    // =====================================

    while (window.isOpen()) {

        if (player.getPosition().x < 585) {
            player.setPosition({585.f,
                player.getPosition().y
            });
        }

        float deltaTime = deltaClock.restart().asSeconds();
        const float measuredFrameTime = deltaTime;

        if (deltaTime > 0.05f)
            deltaTime = 0.05f;

        // Load only nearby user-placed object textures.
        terrain.updateStreaming(player.getGlobalBounds());
        terrain.updateAnimations(deltaTime);
        terrain.updateObjectPhysics(deltaTime);

        for (auto& item : groundItems) {
            if (item.collected) continue;

            item.bobTimer += deltaTime;

            // Items fall onto terrain/platforms first. Bobbing is visual only,
            // so it never changes the item's collision height.
            const sf::Texture* itemTexture =
                terrain.getAnimatedNPCTexture(item.gifNumber);
            if (itemTexture && itemTexture->getSize().x > 0 &&
                itemTexture->getSize().y > 0) {
                sf::RectangleShape itemBody({
                    static_cast<float>(itemTexture->getSize().x) * item.scale,
                    static_cast<float>(itemTexture->getSize().y) * item.scale
                });
                itemBody.setPosition(item.position);

                const float previousBottom =
                    item.position.y + itemBody.getSize().y;
                item.onGround = false;
                item.velocityY += 1200.f * deltaTime;
                itemBody.move({0.f, item.velocityY * deltaTime});
                item.onGround = terrain.checkCollision(
                    itemBody, previousBottom, item.velocityY
                );
                item.position = itemBody.getPosition();
            }
        }

        // =================================
        // TIMERS
        // =================================

        if (playerDamageCooldown > 0.f)
            playerDamageCooldown -= deltaTime;

        if (attackCooldown > 0.f)
            attackCooldown = std::max(0.f, attackCooldown - deltaTime);

        if (jumpCooldownTimer > 0.f)
            jumpCooldownTimer = std::max(0.f, jumpCooldownTimer - deltaTime);

        if (dashCooldownTimer > 0.f)
            dashCooldownTimer = std::max(0.f, dashCooldownTimer - deltaTime);

        if (dashInvulnerabilityTimer > 0.f)
            dashInvulnerabilityTimer =
                std::max(0.f, dashInvulnerabilityTimer - deltaTime);

        // =================================
        // HEALTH REGENERATION
        // =================================

        if (playerHealth > 0.f) {

            healthRegenTimer += deltaTime;

            if (healthRegenTimer >= 20.f) {

                if (playerHealth < 100.f)
                    playerHealth = std::min(100.f, playerHealth + 5.f);

                healthRegenTimer = 0.f;
            }
        }

        // =================================
        // BACKGROUND MUSIC SEQUENCE
        // =================================

        if (waitingForMusic) {

            musicGapTimer -= deltaTime;

            if (musicGapTimer <= 0.f) {

                musicAvailable = playNextBackgroundTrack();

                if (musicAvailable) {
                    waitingForMusic = false;
                }
                else {
                    // Retry failed music loading after 5 seconds.
                    musicGapTimer = 5.f;
                }
            }
        }
        else if (
            musicAvailable &&
            backgroundMusic.getStatus() == sf::SoundSource::Status::Stopped
        ) {

            // The current track finished.
            // Wait 20 seconds before starting the next one.

            waitingForMusic = true;
            musicGapTimer = 20.f;
        }

        // =================================
        // RESPAWN
        // =================================

        if (player.getPosition().y > 5000.f || playerHealth <= 0.f) {

            player.setPosition(checkpointRespawnPosition);
            velocityY = 0.f;

            playerHealth = 100.f;
            healthRegenTimer = 0.f;
            playerKillSoundPlayed = false;

            onGround = false;
            mainGroundCameraLock = false;
        }

        // =================================
        // EVENTS
        // =================================

        while (const std::optional event = window.pollEvent()) {

            if (event->is<sf::Event::Closed>()) {
                window.close();
            }

            if (const auto* keyPressed = event->getIf<sf::Event::KeyPressed>()) {

                if (scrollOpen) {
                    if (keyPressed->code == sf::Keyboard::Key::Escape)
                        scrollOpen = false;
                    continue;
                }

                if (keyPressed->code == sf::Keyboard::Key::F) {
                    const sf::FloatRect playerBounds = player.getGlobalBounds();
                    int closestIndex = -1;
                    float closestDistance = 50.01f;
                    for (std::size_t i = 0; i < groundItems.size(); ++i) {
                        auto& item = groundItems[i];
                        if (item.collected) continue;
                        const sf::Texture* itemTexture =
                            terrain.getAnimatedNPCTexture(item.gifNumber);
                        if (!itemTexture) continue;
                        const sf::FloatRect itemBounds(
                            {item.position.x,
                             item.position.y + std::sin(item.bobTimer * 2.5f) * 20.f},
                            {static_cast<float>(itemTexture->getSize().x) * item.scale,
                             static_cast<float>(itemTexture->getSize().y) * item.scale}
                        );
                        const float gapX = std::max({
                            itemBounds.position.x - (playerBounds.position.x + playerBounds.size.x),
                            playerBounds.position.x - (itemBounds.position.x + itemBounds.size.x),
                            0.f
                        });
                        const float gapY = std::max({
                            itemBounds.position.y - (playerBounds.position.y + playerBounds.size.y),
                            playerBounds.position.y - (itemBounds.position.y + itemBounds.size.y),
                            0.f
                        });
                        const float gap = std::sqrt(gapX * gapX + gapY * gapY);
                        if (gap <= 50.f && gap < closestDistance) {
                            closestDistance = gap;
                            closestIndex = static_cast<int>(i);
                        }
                    }

                    if (closestIndex >= 0) {
                        GroundItem& item = groundItems[static_cast<std::size_t>(closestIndex)];
                        if (item.type == 'p') {
                            playerHealth = std::min(100.f, playerHealth + 100.f);
                            item.collected = true;
                            std::cout << "Healing potion collected. Health: "
                                      << playerHealth << '\n';
                        } else {
                            auto image = std::make_unique<sf::Texture>();
                            const std::string imagePath =
                                "assets/Terrain/object-(" +
                                std::to_string(item.pngNumber) + ").png";
                            if (image->loadFromFile(imagePath)) {
                                item.scrollTexture = std::move(image);
                                item.collected = true;
                                scrollOpen = true;
                            } else {
                                std::cerr << "Could not load scroll image: "
                                          << imagePath << '\n';
                            }
                        }
                    }
                    continue;
                }

                if (keyPressed->code == sf::Keyboard::Key::Q &&
                    keyPressed->control &&
                    !debugToggleKeyHeld) {

                    showCoordinates = !showCoordinates;
                    debugToggleKeyHeld = true;
                }

                if (keyPressed->code == sf::Keyboard::Key::E &&
                    !showCoordinates &&
                    !dashing &&
                    !climbing &&
                    dashCooldownTimer <= 0.f) {

                    dashing = true;
                    dashAnimationActive = true;
                    dashTimer = 0.f;
                    dashAnimationTimer = 0.f;
                    dashDirection = facingRight ? 1.f : -1.f;
                    dashTravelDistance = dashBaseDistance;
                    dashThirdZombieIndex = -1;

                    // Find the first zombie in the dash lane. The dash clears
                    // that zombie, and also a second zombie if the gap is <=20 px.
                    // A third closely packed zombie is shoved aside instead.
                    struct DashTarget {
                        std::size_t index;
                        float nearEdge;
                        float farEdge;
                        float distance;
                    };

                    std::vector<DashTarget> targets;
                    const sf::FloatRect playerBounds = player.getGlobalBounds();

                    for (std::size_t i = 0; i < zombies.size(); ++i) {
                        const Zombie& zombie = zombies[i];
                        if (showCoordinates || !zombie.alive)
                            continue;

                        const sf::FloatRect zombieBounds =
                            zombie.body.getGlobalBounds();

                        const bool verticalOverlap =
                            playerBounds.position.y <
                                zombieBounds.position.y + zombieBounds.size.y &&
                            playerBounds.position.y + playerBounds.size.y >
                                zombieBounds.position.y;

                        if (!verticalOverlap)
                            continue;

                        float nearEdge = 0.f;
                        float farEdge = 0.f;
                        float distanceToZombie = 0.f;

                        if (dashDirection > 0.f) {
                            nearEdge = zombieBounds.position.x;
                            farEdge = zombieBounds.position.x + zombieBounds.size.x;
                            distanceToZombie =
                                nearEdge - (playerBounds.position.x + playerBounds.size.x);
                        }
                        else {
                            nearEdge = zombieBounds.position.x + zombieBounds.size.x;
                            farEdge = zombieBounds.position.x;
                            distanceToZombie =
                                playerBounds.position.x - nearEdge;
                        }

                        // Collect zombies ahead. The first must be within the
                        // normal dash reach; later zombies may be farther away
                        // if they form a close <=20 px chain with the first.
                        if (distanceToZombie >= -2.f) {
                            targets.push_back({
                                i, nearEdge, farEdge, std::max(0.f, distanceToZombie)
                            });
                        }
                    }

                    std::sort(
                        targets.begin(), targets.end(),
                        [dashDirection](const DashTarget& a, const DashTarget& b) {
                            return dashDirection > 0.f
                                ? a.nearEdge < b.nearEdge
                                : a.nearEdge > b.nearEdge;
                        }
                    );

                    if (!targets.empty() &&
                        targets[0].distance <= dashBaseDistance) {
                        const DashTarget& first = targets[0];
                        float lastClearedEdge = first.farEdge;

                        if (dashDirection > 0.f) {
                            dashTravelDistance =
                                lastClearedEdge -
                                (playerBounds.position.x + playerBounds.size.x) + 20.f;
                        }
                        else {
                            dashTravelDistance =
                                playerBounds.position.x - lastClearedEdge + 20.f;
                        }

                        std::size_t clearedCount = 1;

                        if (targets.size() >= 2) {
                            const float gap =
                                dashDirection > 0.f
                                    ? targets[1].nearEdge - lastClearedEdge
                                    : lastClearedEdge - targets[1].nearEdge;

                            if (gap <= 20.f && gap >= -2.f) {
                                lastClearedEdge = targets[1].farEdge;
                                ++clearedCount;

                                if (dashDirection > 0.f) {
                                    dashTravelDistance =
                                        lastClearedEdge -
                                        (playerBounds.position.x + playerBounds.size.x) + 20.f;
                                }
                                else {
                                    dashTravelDistance =
                                        playerBounds.position.x - lastClearedEdge + 20.f;
                                }
                            }
                        }

                        dashTravelDistance =
                            std::max(dashBaseDistance, dashTravelDistance);

                        if (clearedCount == 2 && targets.size() >= 3) {
                            const float gapToThird =
                                dashDirection > 0.f
                                    ? targets[2].nearEdge - lastClearedEdge
                                    : lastClearedEdge - targets[2].nearEdge;

                            if (gapToThird <= 20.f && gapToThird >= -2.f)
                                dashThirdZombieIndex =
                                    static_cast<int>(targets[2].index);
                        }
                    }

                    dashCooldownTimer = dashCooldownDuration;
                    dashInvulnerabilityTimer = dashDuration + 0.05f;
                    velocityY = 0.f;
                    attacking = false;
                    attackTimer = 0.f;
                }

                if (keyPressed->code == sf::Keyboard::Key::Space &&
                    jumpCooldownTimer <= 0.f) {
                    if (climbing) {
                        const bool leftHeld =
                            sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A);
                        const bool rightHeld =
                            sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D);

                        // A ladder jump is sideways only. It exits the ladder
                        // and lets gravity take over, without an upward boost.
                        if (leftHeld || rightHeld) {
                            climbing = false;
                            activeLadderIndex = -1;
                            ladderSideJumpTimer = 0.20f;
                            ladderSideJumpDirection = rightHeld ? 1.f : -1.f;
                            facingRight = rightHeld;
                            velocityY = 0.f;
                            onGround = false;
                        }
                    }
                    else if (onGround && jumpsRemaining > 0) {
                        float playerBottom =
                            player.getPosition().y + player.getSize().y;
                        mainGroundCameraLock =
                            std::abs(playerBottom - mainGroundY) < 3.f;
                        velocityY = jumpStrength;
                        --jumpsRemaining;
                        onGround = false;
                    }
                    else if (!onGround && jumpsRemaining > 0 &&
                             !climbing && !dashing) {
                        // Second jump is 20% weaker than the first.
                        velocityY = jumpStrength * 0.8f;
                        --jumpsRemaining;
                        onGround = false;
                    }
                }
            }

            if (const auto* keyReleased = event->getIf<sf::Event::KeyReleased>()) {

                if (keyReleased->code == sf::Keyboard::Key::Q) {
                    debugToggleKeyHeld = false;
                }
            }

            // LEFT MOUSE BUTTON = SWORD ATTACK

            if (const auto* mousePressed =
                event->getIf<sf::Event::MouseButtonPressed>()) {

                if (mousePressed->button == sf::Mouse::Button::Left) {
                    const bool criticalHit =
                        velocityY > 1.f &&
                        sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S);
                    performPlayerAttack(criticalHit);
                }
            }
        }

        // =================================
        // LADDER AREA DETECTION AND CLIMBING (.m)
        // =================================

        const auto& ladderAreas = terrain.getLadderAreas();
        if (!climbing && ladderSideJumpTimer <= 0.f) {
            const sf::FloatRect playerBounds = player.getGlobalBounds();
            const float playerCenterX =
                playerBounds.position.x + playerBounds.size.x * 0.5f;
            for (std::size_t i = 0; i < ladderAreas.size(); ++i) {
                const auto& ladder = ladderAreas[i];
                const float ladderTop = ladder.y - ladder.height;
                const bool horizontal =
                    std::abs(playerCenterX - ladder.x) <= ladder.width * 0.5f;
                const bool vertical =
                    playerBounds.position.y < ladder.y &&
                    playerBounds.position.y + playerBounds.size.y > ladderTop;
                if (horizontal && vertical &&
                    sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W)) {
                    climbing = true;
                    activeLadderIndex = static_cast<int>(i);
                    velocityY = 0.f;
                    break;
                }
            }
        }

        if (climbing) {
            if (activeLadderIndex < 0 ||
                activeLadderIndex >= static_cast<int>(ladderAreas.size())) {
                climbing = false;
                activeLadderIndex = -1;
            }
            else {
                const auto& ladder = ladderAreas[
                    static_cast<std::size_t>(activeLadderIndex)
                ];
                const float playerCenterX =
                    player.getPosition().x + player.getSize().x * 0.5f;
                if (std::abs(playerCenterX - ladder.x) > ladder.width * 0.5f) {
                    climbing = false;
                    activeLadderIndex = -1;
                }
                else {
                    const float ladderPlayerTop =
                        ladder.y - ladder.height - player.getSize().y;
                    const float ladderPlayerBottom =
                        ladder.y - player.getSize().y;

                    float nextY = player.getPosition().y;
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W))
                        nextY -= ladderClimbSpeed * deltaTime;
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S))
                        nextY += ladderClimbSpeed * deltaTime;

                    nextY = std::clamp(
                        nextY, ladderPlayerTop, ladderPlayerBottom
                    );
                    player.setPosition({player.getPosition().x, nextY});
                    velocityY = 0.f;
                    onGround = false;
                }
            }
        }

        if (ladderSideJumpTimer > 0.f)
            ladderSideJumpTimer = std::max(0.f, ladderSideJumpTimer - deltaTime);

        // =================================
        // PLAYER MOVEMENT
        // =================================

        const bool pullButtonHeld =
            sf::Mouse::isButtonPressed(sf::Mouse::Button::Right) && !dashing;
        float horizontalSpeed = speed;
        const float pullDragSpeed = terrain.getObjectPullSpeed(
            player.getGlobalBounds(), facingRight, pullButtonHeld
        );
        if (pullDragSpeed >= 0.f)
            horizontalSpeed = pullDragSpeed;

        moving = false;
        float movementX = 0.f;

        if (climbing) {
            const bool leftHeld =
                sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A);
            const bool rightHeld =
                sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D);
            if (leftHeld) {
                movementX -= horizontalSpeed * deltaTime;
                moving = true;
                facingRight = false;
            }
            if (rightHeld) {
                movementX += horizontalSpeed * deltaTime;
                moving = true;
                facingRight = true;
            }
        }
        else if (dashing) {

            const float dashStepTime =
                std::min(deltaTime, dashDuration - dashTimer);

            const float dashSpeed =
                dashTravelDistance / dashDuration;

            movementX = dashDirection * dashSpeed * dashStepTime;
            moving = false;

            // Use short swept steps so a long dash cannot tunnel through
            // thin terrain pieces during a slower frame.
            const int dashSubsteps = std::max(
                1,
                static_cast<int>(std::ceil(std::abs(movementX) / 8.f))
            );
            const float dashSubstepX =
                movementX / static_cast<float>(dashSubsteps);

            for (int step = 0; step < dashSubsteps; ++step) {
                sf::RectangleShape proposedPlayer = player;
                proposedPlayer.move({dashSubstepX, 0.f});

                // Dash ignores zombie bodies, but still respects solid terrain
                // and user-placed solid objects.
                if (terrain.isBlockedHorizontally(proposedPlayer.getGlobalBounds()))
                    break;

                player.move({dashSubstepX, 0.f});
            }

            dashTimer += dashStepTime;

            if (dashTimer >= dashDuration - 0.0001f) {
                dashing = false;

                // The third tightly-packed zombie is pushed out of the
                // player's path rather than being dashed through.
                if (dashThirdZombieIndex >= 0 &&
                    dashThirdZombieIndex < static_cast<int>(zombies.size())) {

                    Zombie& pushedZombie =
                        zombies[static_cast<std::size_t>(dashThirdZombieIndex)];

                    if (pushedZombie.alive) {
                        if (dashDirection > 0.f) {
                            pushedZombie.body.setPosition({
                                player.getPosition().x + player.getSize().x + 20.f,
                                pushedZombie.body.getPosition().y
                            });
                        }
                        else {
                            pushedZombie.body.setPosition({
                                player.getPosition().x -
                                    pushedZombie.body.getSize().x - 20.f,
                                pushedZombie.body.getPosition().y
                            });
                        }
                    }
                }

                dashThirdZombieIndex = -1;
            }
        }
        else {
            if (ladderSideJumpTimer > 0.f) {
                movementX = ladderSideJumpDirection * 450.f * deltaTime;
                moving = true;
                facingRight = ladderSideJumpDirection > 0.f;
            }
            else {
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D)) {
                    movementX += horizontalSpeed * deltaTime;
                    moving = true;
                    if (!pullButtonHeld) facingRight = true;
                }
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A)) {
                    movementX -= horizontalSpeed * deltaTime;
                    moving = true;
                    if (!pullButtonHeld) facingRight = false;
                }
            }

            if (movementX != 0.f) {

                sf::RectangleShape proposedPlayer = player;
                proposedPlayer.move({movementX, 0.f});

                bool blockedByZombie = false;

                for (const auto& zombie : zombies) {

                    if (showCoordinates || !zombie.alive)
                        continue;

                    if (overlaps(
                        proposedPlayer.getGlobalBounds(),
                        zombie.body.getGlobalBounds()
                    )) {
                        blockedByZombie = true;
                        break;
                    }
                }

                if (!blockedByZombie) {
                    const float allowedMovement =
                        terrain.resolvePlayerHorizontalMovement(
                            player.getGlobalBounds(),
                            movementX,
                            deltaTime
                        );

                    if (allowedMovement != 0.f)
                        player.move({allowedMovement, 0.f});
                }
            }
        }

        if (scrollOpen) {
            movementX = 0.f;
            moving = false;
            dashing = false;
            velocityY = 0.f;
        }

        // Horizontal movement is also permitted while attached to a ladder.
        // Moving outside the configured ladder width naturally detaches the player.
        if (climbing && movementX != 0.f) {
            const float allowedMovement =
                terrain.resolvePlayerHorizontalMovement(
                    player.getGlobalBounds(), movementX, deltaTime
                );
            if (allowedMovement != 0.f)
                player.move({allowedMovement, 0.f});

            const float newCenterX =
                player.getPosition().x + player.getSize().x * 0.5f;
            if (activeLadderIndex >= 0 &&
                activeLadderIndex < static_cast<int>(ladderAreas.size()) &&
                std::abs(newCenterX -
                    ladderAreas[static_cast<std::size_t>(activeLadderIndex)].x) >
                    ladderAreas[static_cast<std::size_t>(activeLadderIndex)].width * 0.5f) {
                climbing = false;
                activeLadderIndex = -1;
            }
        }

        terrain.updateObjectPull(
            player.getGlobalBounds(),
            facingRight,
            pullButtonHeld,
            deltaTime
        );

        if (dashAnimationActive) {

            dashAnimationTimer += deltaTime;

            if (dashAnimationTimer >= dashDuration)
                dashAnimationActive = false;
        }

        // =================================
        // PLAYER VERTICAL PHYSICS
        // =================================

        const float playerYBeforeVerticalMove = player.getPosition().y;
        if (scrollOpen) {
            velocityY = 0.f;
        }
        else if (climbing) {
            velocityY = 0.f;
            onGround = false;
        }
        else {
            float previousBottom =
                player.getPosition().y + player.getSize().y;

            const bool wasOnGround = onGround;
            onGround = false;
            const bool fastFallHeld =
                sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S);

            if (fastFallHeld && !wasOnGround) {
                // S immediately cancels upward movement, then greatly
                // increases downward acceleration for a fast critical drop.
                if (velocityY < 0.f)
                    velocityY = 0.f;

                constexpr float fastFallGravityMultiplier = 5.0f;
                constexpr float fastFallMaximumSpeed = 1800.f;
                velocityY += gravity * fastFallGravityMultiplier * deltaTime;
                velocityY = std::min(velocityY, fastFallMaximumSpeed);
            }
            else {
                velocityY += gravity * deltaTime;
            }

            player.move({0.f, velocityY * deltaTime});
            onGround = terrain.checkCollision(
                player,
                previousBottom,
                velocityY
            );
            if (onGround)
                jumpsRemaining = 2;
        }

        // Checkpoints activate when the player's vertical position crosses
        // their Y level. X is intentionally ignored.
        for (const auto& checkpoint : terrain.getCheckpoints()) {
            const float playerYAfterMove = player.getPosition().y;
            const bool crossedDown = playerYBeforeVerticalMove < checkpoint.y &&
                                     playerYAfterMove >= checkpoint.y;
            const bool crossedUp = playerYBeforeVerticalMove > checkpoint.y &&
                                   playerYAfterMove <= checkpoint.y;
            if (crossedDown || crossedUp)
                checkpointRespawnPosition = checkpoint;
        }

        // =================================
        // TOUCH-DAMAGE OBJECTS (.r)
        // Damage is applied once per game update while touching the object.
        // =================================

        if (dashInvulnerabilityTimer <= 0.f) {
            const float hazardDamage =
                terrain.getTouchHazardDamage(player.getGlobalBounds());

            if (hazardDamage > 0.f) {
                playerHealth = std::max(0.f, playerHealth - hazardDamage);
                std::cout << "Player hit by hazard. Health: "
                          << playerHealth << '\n';
            }
        }

        // =================================
        // PLAYER CAMERA MODE
        // =================================

        float playerBottom =
            player.getPosition().y + player.getSize().y;

        if (onGround) {

            mainGroundCameraLock =
                std::abs(playerBottom - mainGroundY) < 3.f;
        }
        else if (velocityY > 0.f && playerBottom > mainGroundY + 3.f) {

            mainGroundCameraLock = false;
        }

        // =================================
        // PLAYER ATTACK ANIMATION
        // =================================

        if (attacking) {

            attackTimer += deltaTime;

            if (attackTimer >= attackDuration) {

                attacking = false;
                attackTimer = 0.f;
            }
        }

        // =================================
        // ZOMBIE AI
        // =================================

        enemyNoticingPlayer = false;

        for (std::size_t i = 0; i < zombies.size(); i++) {

            Zombie& zombie = zombies[i];

            if (showCoordinates) {
                zombie.body.setPosition(zombie.spawnPosition);
                zombie.velocityY = 0.f;
                zombie.onGround = false;
                zombie.alerted = false;
                zombie.attacking = false;
                continue;
            }

            const float zombieDistanceX =
                std::abs(zombie.body.getPosition().x - player.getPosition().x);
            const float zombieDistanceY =
                std::abs(zombie.body.getPosition().y - player.getPosition().y);

            // Leaving the active area unloads the NPC. When encountered
            // again, restore it at its original spawn with full health.
            if (zombieDistanceX > 1800.f || zombieDistanceY > 1400.f) {
                zombie.body.setPosition(zombie.spawnPosition);
                zombie.health = zombie.maxHealth;
                zombie.alive = true;
                zombie.dying = false;
                zombie.alerted = false;
                zombie.attacking = false;
                zombie.attackTimer = 0.f;
                zombie.damageCooldown = 0.f;
                zombie.velocityY = 0.f;
                zombie.onGround = false;
                zombie.deathTimer = 0.f;
                zombie.deathFrame = 0;
                continue;
            }

            if (zombie.dying) {

                zombie.deathTimer += deltaTime;

                constexpr float deathFrameDuration = 0.10f;
                constexpr int deathFrameCount = 13;

                zombie.deathFrame = static_cast<int>(
                    zombie.deathTimer / deathFrameDuration
                );

                if (zombie.deathFrame >= deathFrameCount) {
                    zombie.dying = false;
                }

                continue;
            }

            if (!zombie.alive)
                continue;

            if (zombie.damageCooldown > 0.f)
                zombie.damageCooldown -= deltaTime;

            float zombieCenter =
                zombie.body.getPosition().x +
                zombie.body.getSize().x / 2.f;

            float playerCenter =
                player.getPosition().x +
                player.getSize().x / 2.f;

            float difference = playerCenter - zombieCenter;
            float distance = std::abs(difference);

            zombie.facingRight = difference > 0.f;

            const float playerTop = player.getPosition().y;
            const float playerBottom = playerTop + player.getSize().y;
            const float zombieTop = zombie.body.getPosition().y;
            const float zombieBottom = zombieTop + zombie.body.getSize().y;
            const float verticalGap = std::max(
                0.f,
                std::max(playerTop - zombieBottom, zombieTop - playerBottom)
            );

            // Once alerted, a zombie keeps tracking the player through jumps
            // and short vertical changes while navigating platforms.
            const float visionRange = zombie.gifNpc ? 500.f : 1000.f;
            const float visionHeight = zombie.gifNpc ? 325.f : 650.f;
            const float alertDropRange = zombie.gifNpc ? 800.f : 1600.f;
            const float alertDropHeight = zombie.gifNpc ? 500.f : 1000.f;

            const bool canInitiallySeePlayer =
                distance <= visionRange && verticalGap <= visionHeight;
            if (canInitiallySeePlayer)
                zombie.alerted = true;

            if (distance > alertDropRange || verticalGap > alertDropHeight)
                zombie.alerted = false;

            const bool playerNearby = zombie.alerted && distance <= alertDropRange;
            const float homeDifference = zombie.spawnPosition.x - zombieCenter;
            const bool needsReturnHome =
                !playerNearby && std::abs(homeDifference) > 5.f;

            if (playerNearby && !zombie.gifNpc)
                enemyNoticingPlayer = true;

            // =================================
            // ZOMBIE ATTACK RANGE
            // =================================

            float zombieLeft = zombie.body.getPosition().x;
            float zombieRight = zombieLeft + zombie.body.getSize().x;

            float playerLeft = player.getPosition().x;
            float playerRight = playerLeft + player.getSize().x;

            float attackDistance;

            if (zombie.facingRight)
                attackDistance = playerLeft - zombieRight;
            else
                attackDistance = zombieLeft - playerRight;

            attackDistance = std::max(0.f, attackDistance);

            bool verticallyAligned =
                player.getPosition().y <
                    zombie.body.getPosition().y + zombie.body.getSize().y &&
                player.getPosition().y + player.getSize().y >
                    zombie.body.getPosition().y;

            bool canAttackPlayer =
                playerNearby &&
                attackDistance <= zombie.attackRange &&
                verticallyAligned;

            // =================================
            // START ZOMBIE ATTACK
            // =================================

            if (canAttackPlayer &&
                !zombie.attacking &&
                zombie.damageCooldown <= 0.f) {

                zombie.attacking = true;
                zombie.attackTimer = 0.f;
                zombie.attackDamageApplied = false;
                zombie.damageCooldown = 1.f;
            }

            // =================================
            // ZOMBIE ATTACK ANIMATION
            // =================================

            if (zombie.attacking) {

                zombie.attackTimer += deltaTime;

                if (zombie.attackTimer >= 0.25f &&
                    !zombie.attackDamageApplied) {

                    if (canAttackPlayer &&
                        playerDamageCooldown <= 0.f &&
                        dashInvulnerabilityTimer <= 0.f) {

                        playerHealth = std::max(0.f, playerHealth - zombie.damage);

                        if (!zombie.gifNpc)
                            zombieHitSound.play();

                        playerDamageCooldown = 0.6f;

                        if (playerHealth <= 0.f &&
                            !playerKillSoundPlayed) {

                            if (!zombie.gifNpc)
                                playerKillSound.play();
                            playerKillSoundPlayed = true;
                        }

                        std::cout << "Player health: "
                                  << playerHealth << '\n';
                    }

                    zombie.attackDamageApplied = true;
                }

                if (zombie.attackTimer >= 0.56f) {

                    zombie.attacking = false;
                    zombie.attackTimer = 0.f;
                }
            }

            // =================================
            // ZOMBIE MOVEMENT
            // =================================

            if ((playerNearby || needsReturnHome) && !zombie.attacking) {

                const float direction = playerNearby
                    ? (zombie.facingRight ? 1.f : -1.f)
                    : (homeDifference > 0.f ? 1.f : -1.f);

                if (!playerNearby || attackDistance > zombie.attackRange) {

                    float movement = direction * zombie.speed * deltaTime;

                    sf::RectangleShape proposed = zombie.body;
                    proposed.move({movement, 0.f});

                    bool blockedByTerrain =
                        terrain.isBlockedHorizontally(
                            proposed.getGlobalBounds()
                        );

                    bool blockedByPlayer = overlaps(
                        proposed.getGlobalBounds(),
                        player.getGlobalBounds()
                    );
                    const bool blockedByEdge = zombie.gifNpc && zombie.onGround &&
                        !terrain.hasSupportAt(zombie.body.getGlobalBounds(), direction);

                    const float playerBottom =
                        player.getPosition().y + player.getSize().y;
                    // All zombies jump over obstacles. The selected 20%
                    // also leap when the player jumps, or when the player
                    // stands above them on an elevated surface.
                    const bool playerIsJumping = !onGround;
                    const bool playerStandingOnElevatedSurface =
                        onGround && playerBottom < mainGroundY - 5.f;
                    const bool specialZombieShouldLeap =
                        !zombie.gifNpc && zombie.jumpsAtElevatedPlayer &&
                        (playerIsJumping ||
                         (playerStandingOnElevatedSurface &&
                          playerBottom < zombie.body.getPosition().y - 20.f));
                    const bool homeIsAbove =
                        needsReturnHome &&
                        zombie.spawnPosition.y < zombie.body.getPosition().y - 20.f;

                    if ((blockedByTerrain || specialZombieShouldLeap || homeIsAbove) &&
                        zombie.onGround) {
                        zombie.velocityY = zombie.jumpStrength;
                        zombie.onGround = false;
                    }

                    if (!blockedByTerrain && !blockedByPlayer && !blockedByEdge) {

                        zombie.body.move({movement, 0.f});
                    }
                }
            }

            // =================================
            // ZOMBIE GRAVITY AND COLLISION
            // =================================

            float zombiePreviousBottom =
                zombie.body.getPosition().y +
                zombie.body.getSize().y;

            zombie.onGround = false;

            zombie.velocityY += zombie.gravity * deltaTime;

            zombie.body.move({
                0.f,
                zombie.velocityY * deltaTime
            });

            zombie.onGround = terrain.checkCollision(
                zombie.body,
                zombiePreviousBottom,
                zombie.velocityY
            );

            // NPCs are affected by the same touch-damage objects as the player.
            const float npcHazardDamage =
                terrain.getTouchHazardDamage(zombie.body.getGlobalBounds());
            if (npcHazardDamage > 0.f) {
                zombie.health = std::max(0.f, zombie.health - npcHazardDamage);
                if (zombie.health <= 0.f) {
                    zombie.alive = false;
                    zombie.dying = !zombie.gifNpc;
                    zombie.deathTimer = 0.f;
                    zombie.deathFrame = 0;
                    zombie.attacking = false;
                    dropNpcItem(zombie);
                    continue;
                }
            }

            // =================================
            // KEEP ZOMBIES OUT OF PLAYER
            // =================================

            if (!dashing && overlaps(
                zombie.body.getGlobalBounds(),
                player.getGlobalBounds()
            )) {

                if (zombie.facingRight) {

                    zombie.body.setPosition({
                        player.getPosition().x - zombie.body.getSize().x,
                        zombie.body.getPosition().y
                    });
                }
                else {

                    zombie.body.setPosition({
                        player.getPosition().x + player.getSize().x,
                        zombie.body.getPosition().y
                    });
                }
            }

            // =================================
            // ZOMBIE ANIMATION TIMER
            // =================================

            zombie.animationTimer += deltaTime;

            if (zombie.animationTimer >= 0.12f) {

                zombie.animationFrame++;

                if (zombie.animationFrame >= 8)
                    zombie.animationFrame = 0;

                zombie.animationTimer = 0.f;
            }
        }

        // =================================
        // ZOMBIE CROWD SEPARATION
        // Zombies can keep chasing while touching; this gently separates
        // overlapping bodies instead of letting two pursuers deadlock.
        // =================================

        for (std::size_t i = 0; i < zombies.size(); ++i) {
            if (showCoordinates || !zombies[i].alive) continue;
            for (std::size_t j = i + 1; j < zombies.size(); ++j) {
                if (showCoordinates || !zombies[j].alive) continue;
                const sf::FloatRect a = zombies[i].body.getGlobalBounds();
                const sf::FloatRect b = zombies[j].body.getGlobalBounds();
                const bool vertical =
                    a.position.y < b.position.y + b.size.y &&
                    a.position.y + a.size.y > b.position.y;
                if (!vertical) continue;
                const float overlapX =
                    std::min(a.position.x + a.size.x, b.position.x + b.size.x) -
                    std::max(a.position.x, b.position.x);
                if (overlapX <= 0.f) continue;

                const float centerA = a.position.x + a.size.x * 0.5f;
                const float centerB = b.position.x + b.size.x * 0.5f;
                const float side = centerA <= centerB ? -1.f : 1.f;
                const float separation = overlapX * 0.5f + 0.5f;

                auto canShiftZombie = [&](Zombie& target, float dx) {
                    sf::RectangleShape proposed = target.body;
                    proposed.move({dx, 0.f});
                    return !terrain.isBlockedHorizontally(proposed.getGlobalBounds()) &&
                           !overlaps(proposed.getGlobalBounds(), player.getGlobalBounds());
                };

                const bool canA = canShiftZombie(zombies[i], side * separation);
                const bool canB = canShiftZombie(zombies[j], -side * separation);
                if (canA && canB) {
                    zombies[i].body.move({side * separation, 0.f});
                    zombies[j].body.move({-side * separation, 0.f});
                }
                else if (canA) {
                    zombies[i].body.move({side * (overlapX + 1.f), 0.f});
                }
                else if (canB) {
                    zombies[j].body.move({-side * (overlapX + 1.f), 0.f});
                }
            }
        }

        // =================================
        // ENEMY ALERT AND FOOTSTEP SOUNDS
        // =================================

        if (enemyNoticingPlayer) {

            if (!enemyWasNoticingPlayer) {

                zombieNoticeSound.setBuffer(
                    zombieNoticeBuffers[zombieNoticePick(randomGenerator)]
                );

                zombieNoticeSound.play();
                zombieNoticeTimer = 10.f;
            }
            else {

                zombieNoticeTimer -= deltaTime;

                if (zombieNoticeTimer <= 0.f) {

                    zombieNoticeSound.setBuffer(
                        zombieNoticeBuffers[zombieNoticePick(randomGenerator)]
                    );

                    zombieNoticeSound.play();
                    zombieNoticeTimer = 10.f;
                }
            }
        }
        else {

            zombieNoticeTimer = 0.f;
            if (showCoordinates)
                zombieNoticeSound.stop();
        }

        enemyWasNoticingPlayer = enemyNoticingPlayer;

        if (moving && !dashing && !enemyNoticingPlayer) {

            if (walkingSound.getStatus() !=
                sf::SoundSource::Status::Playing) {

                walkingSound.play();
            }
        }
        else if (walkingSound.getStatus() !=
                 sf::SoundSource::Status::Stopped) {

            walkingSound.stop();
        }

        // =================================
        // CHOOSE PLAYER ANIMATION
        // =================================

        const sf::Texture* currentTexture = &idleTexture;

        int frameCount = 4;
        int frameWidth = 32;
        int frameHeight = 32;

        if (dashAnimationActive) {

            currentTexture = &apexTexture;
            frameCount = 3;
            frameWidth = 32;
            frameHeight = 32;
        }
        else if (attacking) {

            currentTexture = &attackTexture;
            frameCount = 6;
            frameWidth = 48;
            frameHeight = 32;
        }
        else if (climbing) {
            currentTexture = &fallTexture;
        }
        else if (!onGround) {

            if (velocityY < 0.f)
                currentTexture = &jumpTexture;
            else
                currentTexture = &fallTexture;
        }
        else if (moving) {

            currentTexture = &runTexture;
            frameCount = 8;
        }

        // =================================
        // PLAYER ANIMATION FRAME
        // =================================

        if (currentTexture != previousTexture) {

            currentFrame = 0;
            animationClock.restart();
            previousTexture = currentTexture;
        }

        if (dashAnimationActive) {

            currentFrame = std::min(
                2,
                static_cast<int>(dashAnimationTimer / dashFrameDuration)
            );
        }
        else if (attacking) {

            currentFrame = std::min(
                5,
                static_cast<int>(attackTimer / attackFrameDuration)
            );
        }
        else if (animationClock.getElapsedTime().asSeconds() >= animationSpeed) {

            currentFrame++;

            if (currentFrame >= frameCount)
                currentFrame = 0;

            animationClock.restart();
        }

        // =================================
        // APPLY PLAYER SPRITE
        // =================================

        playerSprite.setTexture(*currentTexture, true);

        playerSprite.setTextureRect(
            sf::IntRect(
                {currentFrame * frameWidth, 0},
                {frameWidth, frameHeight}
            )
        );

        if (facingRight) {

            playerSprite.setScale({2.5f, 2.5f});

            playerSprite.setPosition({
                player.getPosition().x - 15.f,
                player.getPosition().y
            });
        }
        else {

            playerSprite.setScale({-2.5f, 2.5f});

            playerSprite.setPosition({
                player.getPosition().x + 65.f,
                player.getPosition().y
            });
        }

        // =================================
        // CAMERA
        // =================================

        float targetCameraX = player.getPosition().x + 25.f;

        float targetCameraY;

        if (mainGroundCameraLock) {

            targetCameraY =
                mainGroundY -
                player.getSize().y / 2.f +
                groundCameraOffset;
        }
        else {

            targetCameraY = player.getPosition().y + 40.f;
        }

        float smoothFactor =
            1.f - std::exp(-cameraSmoothness * deltaTime);

        cameraPosition.x +=
            (targetCameraX - cameraPosition.x) * smoothFactor;

        cameraPosition.y +=
            (targetCameraY - cameraPosition.y) * smoothFactor;

        camera.setCenter(cameraPosition);

        // =====================================
        // DRAWING
        // =====================================

        window.clear(sf::Color(126, 146, 176));

        window.setView(camera);

        // =================================
        // BACKGROUND
        // =================================

        float viewLeft =
            camera.getCenter().x - camera.getSize().x / 2.f;

        float viewRight =
            camera.getCenter().x + camera.getSize().x / 2.f;

        int firstSection = std::max(
            0,
            static_cast<int>(std::floor(viewLeft / backgroundWidth)) - 1
        );

        int lastSection = std::min(
            backgroundRepeats - 1,
            static_cast<int>(std::floor(viewRight / backgroundWidth)) + 1
        );

        for (int section = firstSection;
             section <= lastSection;
             section++) {

            backgroundSprite.setPosition({
                section * backgroundWidth,
                0.f
            });

            window.draw(backgroundSprite);
        }

        // =================================
        // UNDERGROUND
        // =================================

        sf::RectangleShape underground(
            sf::Vector2f(
                backgroundWidth * backgroundRepeats,
                10000.f
            )
        );

        underground.setPosition({0.f, 790.f});
        underground.setFillColor(sf::Color(12, 17, 34));

        window.draw(underground);

        // =================================
        // TERRAIN
        // =================================

        terrain.draw(window);

        // Ground items use their animated GIF icon and gently bob in place.
        for (const auto& item : groundItems) {
            if (item.collected) continue;
            const sf::Texture* itemTexture =
                terrain.getAnimatedNPCTexture(item.gifNumber);
            if (!itemTexture) continue;
            sf::Sprite itemSprite(*itemTexture);
            itemSprite.setScale({item.scale, item.scale});
            itemSprite.setPosition({
                item.position.x,
                item.position.y + std::sin(item.bobTimer * 2.5f) * 20.f
            });
            window.draw(itemSprite);
        }

        // ================================
        // DRAW ZOMBIES
        // =================================

        std::size_t renderedNpcCount = 0;
        if (showCoordinates && debugFontLoaded) {
            for (const auto& spawn : terrain.getNPCSpawns()) {
                const float markerX = spawn.position.x;
                if (markerX < viewLeft - 250.f || markerX > viewRight + 250.f)
                    continue;

                sf::Text spawnMarker(debugFont);
                spawnMarker.setCharacterSize(18);
                spawnMarker.setFillColor(sf::Color(255, 220, 80));
                spawnMarker.setOutlineColor(sf::Color::Black);
                spawnMarker.setOutlineThickness(2.f);
                const std::string markerName = spawn.type == "gif"
                    ? ("GIF " + std::to_string(spawn.animatedNumber))
                    : spawn.type;
                spawnMarker.setString(markerName);
                spawnMarker.setPosition(spawn.position);
                window.draw(spawnMarker);
            }
        }

        for (const auto& zombie : zombies) {

            if (showCoordinates)
                continue; // Hide live NPCs; spawn labels are shown above.

            const float zombieDrawX = zombie.body.getPosition().x;
            if (zombieDrawX < viewLeft - 250.f ||
                zombieDrawX > viewRight + 250.f)
                continue;

            if (!zombie.alive && !zombie.dying)
                continue;

            if (zombie.gifNpc) {
                if (!zombie.alive) continue;
                const sf::Texture* gifTexture =
                    terrain.getAnimatedNPCTexture(zombie.gifNumber);
                if (!gifTexture) continue;
                sf::Sprite gifSprite(*gifTexture);
                if (zombie.facingRight) {
                    gifSprite.setScale({zombie.scale, zombie.scale});
                    gifSprite.setPosition(zombie.body.getPosition());
                } else {
                    gifSprite.setScale({-zombie.scale, zombie.scale});
                    gifSprite.setPosition({
                        zombie.body.getPosition().x + zombie.body.getSize().x,
                        zombie.body.getPosition().y
                    });
                }
                window.draw(gifSprite);
                ++renderedNpcCount;
                if (!zombie.alive) continue;
                const float barWidth = zombie.body.getSize().x;
                sf::RectangleShape healthBackground({barWidth, 5.f});
                healthBackground.setPosition({
                    zombie.body.getPosition().x, zombie.body.getPosition().y - 12.f
                });
                healthBackground.setFillColor(sf::Color(60, 0, 0));
                window.draw(healthBackground);
                sf::RectangleShape healthFill({
                    barWidth * std::max(0.f, zombie.health / zombie.maxHealth), 5.f
                });
                healthFill.setPosition(healthBackground.getPosition());
                healthFill.setFillColor(sf::Color(200, 30, 30));
                window.draw(healthFill);
                continue;
            }

            sf::Sprite zombieSprite(zombieTexture);

            int row = 0;
            int frame = zombie.animationFrame;

            if (zombie.dying) {

                row = 5;
                frame = std::min(12, zombie.deathFrame);
            }
            else if (zombie.attacking) {

                row = 1;

                frame = std::min(
                    6,
                    static_cast<int>(zombie.attackTimer / 0.07f)
                );
            }
            else {

                float zombieCenter =
                    zombie.body.getPosition().x +
                    zombie.body.getSize().x / 2.f;

                float playerCenter =
                    player.getPosition().x +
                    player.getSize().x / 2.f;

                float horizontalDistance =
                    std::abs(playerCenter - zombieCenter);

                if (zombie.alerted && horizontalDistance <= 1600.f) {

                    row = 2;
                }
                else {

                    row = 0;
                }
            }

            zombieSprite.setTextureRect(
                sf::IntRect(
                    {frame * 32, row * 32},
                    {32, 32}
                )
            );

            if (zombie.facingRight) {

                zombieSprite.setScale({
                    zombie.scale,
                    zombie.scale
                });

                zombieSprite.setPosition({
                    zombie.body.getPosition().x - 15.f * zombie.scale,
                    zombie.body.getPosition().y - 5.f * zombie.scale
                });
            }
            else {

                zombieSprite.setScale({
                    -zombie.scale,
                    zombie.scale
                });

                zombieSprite.setPosition({
                    zombie.body.getPosition().x +
                        zombie.body.getSize().x +
                        15.f * zombie.scale,

                    zombie.body.getPosition().y - 5.f * zombie.scale
                });
            }

            window.draw(zombieSprite);
            ++renderedNpcCount;

            // ZOMBIE HEALTH BAR

            if (!zombie.alive)
                continue;

            float barWidth = zombie.body.getSize().x;

            sf::RectangleShape healthBackground({barWidth, 5.f});

            healthBackground.setPosition({
                zombie.body.getPosition().x,
                zombie.body.getPosition().y - 12.f
            });

            healthBackground.setFillColor(sf::Color(60, 20, 20));

            window.draw(healthBackground);

            sf::RectangleShape healthFill({
                barWidth * std::max(0.f, zombie.health / std::max(1.f, zombie.maxHealth)),
                5.f
            });

            healthFill.setPosition(healthBackground.getPosition());
            healthFill.setFillColor(sf::Color(220, 40, 40));

            window.draw(healthFill);
        }

        // =================================
        // DRAW PLAYER
        // =================================

        window.draw(playerSprite);
        terrain.drawForeground(window);

        // =================================
        // SCREEN-SPACE HEALTH BAR
        // =================================

        window.setView(window.getDefaultView());

        sf::RectangleShape playerHealthBackground({200.f, 18.f});

        playerHealthBackground.setPosition({20.f, 20.f});
        playerHealthBackground.setFillColor(sf::Color(60, 20, 20));

        window.draw(playerHealthBackground);

        sf::RectangleShape playerHealthFill({
            200.f * std::max(0.f, playerHealth / 100.f),
            18.f
        });

        playerHealthFill.setPosition({20.f, 20.f});
        playerHealthFill.setFillColor(sf::Color(40, 200, 80));

        window.draw(playerHealthFill);

        if (scrollOpen) {
            sf::RectangleShape dimmer({1200.f, 700.f});
            dimmer.setFillColor(sf::Color(0, 0, 0, 225));
            window.draw(dimmer);

            for (const auto& item : groundItems) {
                if (!item.scrollTexture) continue;
                sf::Sprite scrollSprite(*item.scrollTexture);
                const sf::Vector2u imageSize = item.scrollTexture->getSize();
                if (imageSize.x == 0 || imageSize.y == 0) break;
                const float fitScale = std::min(
                    1050.f / static_cast<float>(imageSize.x),
                    620.f / static_cast<float>(imageSize.y)
                );
                scrollSprite.setScale({fitScale, fitScale});
                scrollSprite.setPosition({
                    (1200.f - static_cast<float>(imageSize.x) * fitScale) * 0.5f,
                    (700.f - static_cast<float>(imageSize.y) * fitScale) * 0.5f
                });
                window.draw(scrollSprite);
                break;
            }

            if (debugFontLoaded) {
                sf::Text closeHint(debugFont);
                closeHint.setCharacterSize(18);
                closeHint.setFillColor(sf::Color::White);
                closeHint.setString("Press ESC to close");
                closeHint.setPosition({20.f, 665.f});
                window.draw(closeHint);
            }
        }

        if (showCoordinates && debugFontLoaded && !scrollOpen) {

            const int playerX = static_cast<int>(
                std::round(player.getPosition().x)
            );

            const int playerY = static_cast<int>(
                std::round(player.getPosition().y)
            );

            sf::Vector2f supportOrigin{};
            const bool hasSupport = terrain.getSupportOrigin(
                player.getGlobalBounds(), supportOrigin
            );
            const int supportX = hasSupport
                ? static_cast<int>(std::round(supportOrigin.x)) : 0;
            const int supportY = hasSupport
                ? static_cast<int>(std::round(supportOrigin.y)) : 0;
            const float fps = measuredFrameTime > 0.f
                ? 1.f / measuredFrameTime : 0.f;

            debugText.setString(
                "Player: X " + std::to_string(playerX) +
                "  Y " + std::to_string(playerY) +
                "\nStanding on: " + (hasSupport
                    ? (std::string("X ") + std::to_string(supportX) +
                       "  Y " + std::to_string(supportY))
                    : std::string("none")) +
                "\nFPS: " + std::to_string(static_cast<int>(std::round(fps))) +
                "  Rendered objects: " +
                std::to_string(terrain.getRenderedObjectCount() + renderedNpcCount)
            );

            window.draw(debugText);
        }

        window.display();
    }

    return 0;
}
