#pragma once

#include <SFML/Graphics.hpp>
#include <array>
#include <vector>
#include <string>
#include <memory>
#include <cstdint>
#include <cstddef>

class TerrainManager {
public:
    struct NPCSpawn {
        std::string type;
        sf::Vector2f position;
        float scale = 2.5f;
        float damage = 10.f;
        float health = 50.f;
        float speed = 200.f;
        int animatedNumber = 0;
        float jumpStrength = -750.f;
        float attackRange = 20.f;
        int dropGifNumber = 0;
        float dropScale = 1.f;
        char dropType = 'p';
        int dropPngNumber = 0;
    };

    struct ItemSpawn {
        int gifNumber = 0;
        sf::Vector2f position{};
        float scale = 1.f;
        char type = 'p';
        int pngNumber = 0;
    };

    struct LadderArea {
        float x = 0.f;       // Horizontal centre
        float y = 0.f;       // Bottom of ladder area
        float height = 0.f;
        float width = 50.f; // Horizontal width; defaults to the original 50 px.
    };

    TerrainManager();

    bool loadLevel(const std::string& filename);

    // The ground automatically spans this entire world width.
    void setWorldWidth(float width, float groundY = 729.f);

    // Loads object textures only while their objects are near the player.
    void updateStreaming(const sf::FloatRect& playerBounds);
    void updateAnimations(float deltaTime);
    void updateObjectPhysics(float deltaTime);

    // Animated GIF NPCs use the same decoded frames as animated terrain objects.
    bool loadAnimatedNPC(int number);
    const sf::Texture* getAnimatedNPCTexture(int number) const;
    sf::Vector2u getAnimatedNPCSize(int number) const;

    // Returns the held movable object's drag speed, or -1 when no pull target
    // is close enough. The player uses this speed while pulling.
    float getObjectPullSpeed(
        const sf::FloatRect& playerBounds,
        bool facingRight,
        bool holding
    ) const;

    void draw(sf::RenderWindow& window) const;
    void drawForeground(sf::RenderWindow& window) const;
    std::size_t getRenderedObjectCount() const { return renderedObjectCount; }

    bool checkCollision(
        sf::RectangleShape& object,
        float previousBottom,
        float& velocityY
    ) const;

    bool isBlockedHorizontally(const sf::FloatRect& bounds) const;
    bool hasSupportAt(const sf::FloatRect& actorBounds, float direction) const;
    bool getSupportOrigin(const sf::FloatRect& actorBounds, sf::Vector2f& origin);

    // Moves a pushable object when the player walks into it.
    // Returns the horizontal distance the player is allowed to move.
    float resolvePlayerHorizontalMovement(
        const sf::FloatRect& playerBounds,
        float requestedMovement,
        float deltaTime
    );

    // Returns the combined damage from hazards touching the player.
    float getTouchHazardDamage(const sf::FloatRect& bounds);

    // Pulls the movable object the player is facing while right mouse is held.
    // A newly grabbed object must be within 20 px; once grabbed it stays held
    // until the button is released or the player turns away.
    void updateObjectPull(
        const sf::FloatRect& playerBounds,
        bool facingRight,
        bool holding,
        float deltaTime
    );

    const std::vector<NPCSpawn>& getNPCSpawns() const {
        return npcSpawns;
    }

    const std::vector<LadderArea>& getLadderAreas() const {
        return ladderAreas;
    }

    const std::vector<sf::Vector2f>& getCheckpoints() const {
        return checkpoints;
    }

    const std::vector<ItemSpawn>& getItemSpawns() const {
        return itemSpawns;
    }

private:
    enum class TerrainType {
        Block1,
        Block2,
        Block3,
        GradualBack,
        GradualFront,
        SteepBack,
        SteepFront
    };

    struct TerrainPiece {
        TerrainType type;
        float x;
        float y;
        float scale;
    };

    struct ObjectPiece {
        int number;
        float x;
        float y;
        float scale;
        bool solid;
        bool movable = false;
        float drag = 100.f;
        bool animated = false;
        bool damagesPlayer = false;
        bool drawInFront = false;
        float damagePerUpdate = 0.f;
        float velocityY = 0.f;
        bool onGround = false;
    };

    struct HazardPiece {
        int number;
        float x;
        float y;
        float scale = 0.25f;
        float damage = 0.f;
        bool solid = false;
    };

    struct GroundHole {
        float x;
        float width;
    };

    std::array<sf::Texture, 7> textures;
    sf::Texture groundTexture;

    struct AnimatedFrame {
        sf::Texture texture;
        std::vector<std::uint8_t> alpha;
        sf::Vector2u size{};
        float duration = 0.1f;
    };

    std::array<std::unique_ptr<sf::Texture>, 50> objectTextures{};
    std::array<bool, 50> objectLoadFailed{};
    std::array<std::vector<std::uint8_t>, 50> objectAlphaMasks{};
    std::array<std::vector<AnimatedFrame>, 50> animatedObjectFrames{};
    std::array<int, 50> animatedCurrentFrame{};
    std::array<float, 50> animatedFrameTimer{};
    std::array<bool, 50> animatedObjectLoadFailed{};
    std::array<bool, 50> pinnedAnimatedObjects{};

    std::vector<TerrainPiece> pieces;
    std::vector<ObjectPiece> objects;
    std::vector<HazardPiece> hazards;
    std::vector<GroundHole> groundHoles;
    std::vector<NPCSpawn> npcSpawns;
    std::vector<ItemSpawn> itemSpawns;
    std::vector<LadderArea> ladderAreas;
    std::vector<sf::Vector2f> checkpoints;
    mutable std::size_t renderedObjectCount = 0;
    int heldObjectIndex = -1;

    float worldWidth = 0.f;
    float groundY = 729.f;
    float groundScale = 0.25f;

    static constexpr float OBJECT_STREAM_X = 1800.f;
    static constexpr float OBJECT_STREAM_Y = 1400.f;

    const sf::Texture& getTexture(TerrainType type) const;

    bool ensureObjectTexture(int number);
    bool ensureAnimatedObjectTexture(int number);
    const sf::Texture* getObjectTexture(const ObjectPiece& object) const;
    sf::Vector2u getObjectSize(const ObjectPiece& object) const;
    const std::vector<std::uint8_t>* getObjectAlphaMask(
        const ObjectPiece& object
    ) const;
    bool objectAlphaOverlaps(
        const sf::FloatRect& bounds,
        const ObjectPiece& object
    ) const;
    bool getObjectContactGap(
        const sf::FloatRect& playerBounds,
        const ObjectPiece& object,
        float direction,
        float maxDistance,
        float& gap
    ) const;
    bool isGroundHole(int tileIndex, float tileX) const;

    bool isSolid(TerrainType type) const;
};
