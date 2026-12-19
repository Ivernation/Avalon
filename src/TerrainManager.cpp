#include "TerrainManager.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <utility>
#include <cstdint>
#include <cstring>
#include <limits>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gdiplus.h>

TerrainManager::TerrainManager() {
    const std::array<std::string, 7> paths = {
        "assets/Terrain/block-(1).png",
        "assets/Terrain/block-(2).png",
        "assets/Terrain/block-(3).png",
        "assets/Terrain/gradual-back.png",
        "assets/Terrain/gradual-front.png",
        "assets/Terrain/steep-back.png",
        "assets/Terrain/steep-front.png"
    };

    for (std::size_t i = 0; i < paths.size(); ++i) {
        if (!textures[i].loadFromFile(paths[i]))
            std::cerr << "Failed to load terrain texture: " << paths[i] << '\n';
    }

    if (!groundTexture.loadFromFile("assets/Background/ground.png"))
        std::cerr << "Failed to load ground texture!\n";
}

void TerrainManager::setWorldWidth(float width, float newGroundY) {
    worldWidth = std::max(0.f, width);
    groundY = newGroundY;
}

const sf::Texture& TerrainManager::getTexture(TerrainType type) const {
    switch (type) {
        case TerrainType::Block1: return textures[0];
        case TerrainType::Block2: return textures[1];
        case TerrainType::Block3: return textures[2];
        case TerrainType::GradualBack: return textures[3];
        case TerrainType::GradualFront: return textures[4];
        case TerrainType::SteepBack: return textures[5];
        case TerrainType::SteepFront: return textures[6];
    }
    return textures[0];
}

bool TerrainManager::ensureObjectTexture(int number) {
    if (number < 1 || number > 50) return false;
    const std::size_t index = static_cast<std::size_t>(number - 1);
    if (objectTextures[index]) return true;
    if (objectLoadFailed[index]) return false;

    auto texture = std::make_unique<sf::Texture>();
    const std::string path =
        "assets/Terrain/object-(" + std::to_string(number) + ").png";

    if (!texture->loadFromFile(path)) {
        std::cerr << "Could not load requested object texture: " << path << '\n';
        objectLoadFailed[index] = true;
        return false;
    }

    const sf::Image image = texture->copyToImage();
    const sf::Vector2u size = image.getSize();
    objectAlphaMasks[index].resize(
        static_cast<std::size_t>(size.x) * size.y
    );
    for (unsigned int y = 0; y < size.y; ++y) {
        for (unsigned int x = 0; x < size.x; ++x) {
            objectAlphaMasks[index][
                static_cast<std::size_t>(y) * size.x + x
            ] = image.getPixel({x, y}).a;
        }
    }

    objectTextures[index] = std::move(texture);
    return true;
}

bool TerrainManager::ensureAnimatedObjectTexture(int number) {
    if (number < 1 || number > 50) return false;
    const std::size_t index = static_cast<std::size_t>(number - 1);
    if (!animatedObjectFrames[index].empty()) return true;
    if (animatedObjectLoadFailed[index]) return false;

    // SFML does not expose animated GIF frames directly. Windows GDI+ is used
    // here to decode each GIF frame while keeping the rest of the game SFML-only.
    static ULONG_PTR gdiplusToken = 0;
    static bool gdiplusAttempted = false;
    static bool gdiplusReady = false;
    if (!gdiplusAttempted) {
        Gdiplus::GdiplusStartupInput startupInput;
        gdiplusReady =
            Gdiplus::GdiplusStartup(&gdiplusToken, &startupInput, nullptr)
            == Gdiplus::Ok;
        gdiplusAttempted = true;
    }
    if (!gdiplusReady) {
        std::cerr << "Could not initialize Windows GDI+ for animated GIFs.\n";
        animatedObjectLoadFailed[index] = true;
        return false;
    }

    const std::string path =
        "assets/a-terrain/a-object-(" + std::to_string(number) + ").gif";
    const std::wstring widePath(path.begin(), path.end());
    Gdiplus::Bitmap source(widePath.c_str());
    if (source.GetLastStatus() != Gdiplus::Ok) {
        std::cerr << "Could not load animated object GIF: " << path << '\n';
        animatedObjectLoadFailed[index] = true;
        return false;
    }

    const UINT width = source.GetWidth();
    const UINT height = source.GetHeight();
    if (width == 0 || height == 0) {
        animatedObjectLoadFailed[index] = true;
        return false;
    }

    GUID timeDimension = Gdiplus::FrameDimensionTime;
    const UINT frameCount = std::clamp<UINT>(
        source.GetFrameCount(&timeDimension), 1u, 300u
    );

    std::vector<BYTE> propertyBuffer;
    ULONG* frameDelays = nullptr;
    UINT frameDelayCount = 0;
    UINT propertySize = source.GetPropertyItemSize(PropertyTagFrameDelay);
    if (propertySize > 0) {
        propertyBuffer.resize(propertySize);
        auto* property = reinterpret_cast<Gdiplus::PropertyItem*>(
            propertyBuffer.data()
        );
        if (source.GetPropertyItem(
                PropertyTagFrameDelay, propertySize, property
            ) == Gdiplus::Ok) {
            frameDelays = reinterpret_cast<ULONG*>(property->value);
            frameDelayCount = property->length / sizeof(ULONG);
        }
    }

    auto& frames = animatedObjectFrames[index];
    frames.reserve(frameCount);

    for (UINT frameIndex = 0; frameIndex < frameCount; ++frameIndex) {
        if (source.SelectActiveFrame(&timeDimension, frameIndex) != Gdiplus::Ok)
            continue;

        Gdiplus::Bitmap frameBitmap(width, height, PixelFormat32bppARGB);
        Gdiplus::Graphics graphics(&frameBitmap);
        graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
        graphics.DrawImage(&source, 0, 0, width, height);

        Gdiplus::Rect rect(0, 0, static_cast<INT>(width), static_cast<INT>(height));
        Gdiplus::BitmapData bitmapData{};
        if (frameBitmap.LockBits(
                &rect,
                Gdiplus::ImageLockModeRead,
                PixelFormat32bppARGB,
                &bitmapData
            ) != Gdiplus::Ok) {
            continue;
        }

        std::vector<std::uint8_t> rgba(
            static_cast<std::size_t>(width) * height * 4
        );
        for (UINT y = 0; y < height; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(
                bitmapData.Scan0
            ) + static_cast<std::ptrdiff_t>(y) * bitmapData.Stride;
            for (UINT x = 0; x < width; ++x) {
                const std::size_t sourceOffset =
                    static_cast<std::size_t>(x) * 4;
                const std::size_t targetOffset =
                    (static_cast<std::size_t>(y) * width + x) * 4;
                // GDI+ ARGB memory is BGRA on little-endian Windows.
                rgba[targetOffset + 0] = row[sourceOffset + 2];
                rgba[targetOffset + 1] = row[sourceOffset + 1];
                rgba[targetOffset + 2] = row[sourceOffset + 0];
                rgba[targetOffset + 3] = row[sourceOffset + 3];
            }
        }
        frameBitmap.UnlockBits(&bitmapData);

        sf::Image image({width, height}, rgba.data());
        AnimatedFrame frame;
        if (!frame.texture.loadFromImage(image))
            continue;

        frame.size = {width, height};
        frame.alpha.resize(static_cast<std::size_t>(width) * height);
        for (std::size_t pixel = 0; pixel < frame.alpha.size(); ++pixel)
            frame.alpha[pixel] = rgba[pixel * 4 + 3];

        ULONG delayHundredths = 10;
        if (frameDelays && frameIndex < frameDelayCount)
            delayHundredths = frameDelays[frameIndex];
        if (delayHundredths == 0)
            delayHundredths = 10;
        frame.duration = std::max(0.02f, delayHundredths * 0.01f);
        frames.push_back(std::move(frame));
    }

    if (frames.empty()) {
        std::cerr << "GIF contained no readable frames: " << path << '\n';
        animatedObjectLoadFailed[index] = true;
        return false;
    }

    animatedCurrentFrame[index] = 0;
    animatedFrameTimer[index] = 0.f;
    std::cout << "Loaded animated object " << number << " with "
              << frames.size() << " GIF frames.\n";
    return true;
}

const sf::Texture* TerrainManager::getObjectTexture(
    const ObjectPiece& object
) const {
    const std::size_t index = static_cast<std::size_t>(object.number - 1);
    if (object.animated) {
        const auto& frames = animatedObjectFrames[index];
        if (frames.empty()) return nullptr;
        const int frame = std::clamp(
            animatedCurrentFrame[index], 0,
            static_cast<int>(frames.size()) - 1
        );
        return &frames[static_cast<std::size_t>(frame)].texture;
    }
    return objectTextures[index].get();
}

sf::Vector2u TerrainManager::getObjectSize(const ObjectPiece& object) const {
    const sf::Texture* texture = getObjectTexture(object);
    return texture ? texture->getSize() : sf::Vector2u{};
}

const std::vector<std::uint8_t>* TerrainManager::getObjectAlphaMask(
    const ObjectPiece& object
) const {
    const std::size_t index = static_cast<std::size_t>(object.number - 1);
    if (object.animated) {
        const auto& frames = animatedObjectFrames[index];
        if (frames.empty()) return nullptr;
        const int frame = std::clamp(
            animatedCurrentFrame[index], 0,
            static_cast<int>(frames.size()) - 1
        );
        return &frames[static_cast<std::size_t>(frame)].alpha;
    }
    return objectAlphaMasks[index].empty() ? nullptr : &objectAlphaMasks[index];
}

bool TerrainManager::objectAlphaOverlaps(
    const sf::FloatRect& bounds,
    const ObjectPiece& object
) const {
    const sf::Vector2u size = getObjectSize(object);
    const auto* alpha = getObjectAlphaMask(object);
    if (size.x == 0 || size.y == 0 || !alpha || object.scale <= 0.f)
        return false;

    const float left = std::max(bounds.position.x, object.x);
    const float top = std::max(bounds.position.y, object.y);
    const float right = std::min(
        bounds.position.x + bounds.size.x,
        object.x + static_cast<float>(size.x) * object.scale
    );
    const float bottom = std::min(
        bounds.position.y + bounds.size.y,
        object.y + static_cast<float>(size.y) * object.scale
    );
    if (right <= left || bottom <= top) return false;

    const int xStart = std::clamp(
        static_cast<int>(std::floor((left - object.x) / object.scale)),
        0, static_cast<int>(size.x)
    );
    const int yStart = std::clamp(
        static_cast<int>(std::floor((top - object.y) / object.scale)),
        0, static_cast<int>(size.y)
    );
    const int xEnd = std::clamp(
        static_cast<int>(std::ceil((right - object.x) / object.scale)),
        0, static_cast<int>(size.x)
    );
    const int yEnd = std::clamp(
        static_cast<int>(std::ceil((bottom - object.y) / object.scale)),
        0, static_cast<int>(size.y)
    );

    for (int texY = yStart; texY < yEnd; ++texY) {
        for (int texX = xStart; texX < xEnd; ++texX) {
            const std::size_t pixel =
                static_cast<std::size_t>(texY) * size.x +
                static_cast<std::size_t>(texX);
            if (pixel >= alpha->size() || (*alpha)[pixel] <= 8)
                continue;

            const float pixelLeft = object.x + texX * object.scale;
            const float pixelTop = object.y + texY * object.scale;
            const bool pixelOverlaps =
                pixelLeft < bounds.position.x + bounds.size.x &&
                pixelLeft + object.scale > bounds.position.x &&
                pixelTop < bounds.position.y + bounds.size.y &&
                pixelTop + object.scale > bounds.position.y;
            if (pixelOverlaps)
                return true;
        }
    }
    return false;
}

bool TerrainManager::getObjectContactGap(
    const sf::FloatRect& playerBounds,
    const ObjectPiece& object,
    float direction,
    float maxDistance,
    float& gap
) const {
    const sf::Vector2u size = getObjectSize(object);
    const auto* alpha = getObjectAlphaMask(object);
    if (size.x == 0 || size.y == 0 || !alpha || object.scale <= 0.f)
        return false;

    const float playerLeft = playerBounds.position.x;
    const float playerRight = playerLeft + playerBounds.size.x;
    const float playerTop = playerBounds.position.y;
    const float playerBottom = playerTop + playerBounds.size.y;

    // A player standing on the object's upper opaque surface is supported by
    // it, not blocked by its side. Ignore this object for horizontal movement.
    float topSurfaceUnderPlayer = std::numeric_limits<float>::max();
    const int supportX0 = std::clamp(
        static_cast<int>(std::floor((playerLeft - object.x) / object.scale)),
        0, static_cast<int>(size.x)
    );
    const int supportX1 = std::clamp(
        static_cast<int>(std::ceil((playerRight - object.x) / object.scale)),
        0, static_cast<int>(size.x)
    );
    for (int tx = supportX0; tx < supportX1; ++tx) {
        for (unsigned int ty = 0; ty < size.y; ++ty) {
            const std::size_t pixel = static_cast<std::size_t>(ty) * size.x +
                                      static_cast<std::size_t>(tx);
            if (pixel < alpha->size() && (*alpha)[pixel] > 8) {
                topSurfaceUnderPlayer = std::min(
                    topSurfaceUnderPlayer, object.y + ty * object.scale
                );
                break;
            }
        }
    }
    if (topSurfaceUnderPlayer < std::numeric_limits<float>::max() &&
        playerBottom >= topSurfaceUnderPlayer - 3.f &&
        playerBottom <= topSurfaceUnderPlayer + 3.f)
        return false;

    const int tyStart = std::clamp(
        static_cast<int>(std::floor((playerTop - object.y) / object.scale)),
        0, static_cast<int>(size.y)
    );
    const int tyEnd = std::clamp(
        static_cast<int>(std::ceil((playerBottom - object.y) / object.scale)),
        0, static_cast<int>(size.y)
    );

    float bestPositive = std::numeric_limits<float>::max();
    float bestOverlap = -std::numeric_limits<float>::max();
    for (int ty = tyStart; ty < tyEnd; ++ty) {
        const float pixelTop = object.y + ty * object.scale;
        if (pixelTop >= playerBottom || pixelTop + object.scale <= playerTop)
            continue;
        for (unsigned int tx = 0; tx < size.x; ++tx) {
            const std::size_t pixel = static_cast<std::size_t>(ty) * size.x + tx;
            if (pixel >= alpha->size() || (*alpha)[pixel] <= 8) continue;
            const float pixelLeft = object.x + tx * object.scale;
            const float pixelRight = pixelLeft + object.scale;
            float candidateGap = 0.f;
            if (direction > 0.f) {
                if (pixelRight <= playerRight) continue;
                candidateGap = pixelLeft - playerRight;
            } else {
                if (pixelLeft >= playerLeft) continue;
                candidateGap = playerLeft - pixelRight;
            }
            if (candidateGap > maxDistance) continue;
            if (candidateGap >= 0.f)
                bestPositive = std::min(bestPositive, candidateGap);
            else
                bestOverlap = std::max(bestOverlap, candidateGap);
        }
    }
    if (bestOverlap > -std::numeric_limits<float>::max()) {
        gap = bestOverlap;
        return true;
    }
    if (bestPositive < std::numeric_limits<float>::max()) {
        gap = bestPositive;
        return true;
    }
    return false;
}

bool TerrainManager::loadAnimatedNPC(int number) {
    if (number < 1 || number > 50) return false;
    const std::size_t index = static_cast<std::size_t>(number - 1);
    pinnedAnimatedObjects[index] = true;
    return ensureAnimatedObjectTexture(number);
}

const sf::Texture* TerrainManager::getAnimatedNPCTexture(int number) const {
    if (number < 1 || number > 50) return nullptr;
    const auto& frames = animatedObjectFrames[static_cast<std::size_t>(number - 1)];
    if (frames.empty()) return nullptr;
    const int frame = std::clamp(
        animatedCurrentFrame[static_cast<std::size_t>(number - 1)],
        0, static_cast<int>(frames.size()) - 1
    );
    return &frames[static_cast<std::size_t>(frame)].texture;
}

sf::Vector2u TerrainManager::getAnimatedNPCSize(int number) const {
    const sf::Texture* texture = getAnimatedNPCTexture(number);
    return texture ? texture->getSize() : sf::Vector2u{};
}

void TerrainManager::updateStreaming(const sf::FloatRect& playerBounds) {
    const float px = playerBounds.position.x + playerBounds.size.x * 0.5f;
    const float py = playerBounds.position.y + playerBounds.size.y * 0.5f;
    std::array<bool, 50> neededStatic{};
    std::array<bool, 50> neededAnimated{};
    neededAnimated = pinnedAnimatedObjects;

    auto markTextureNeeded = [&](int number, float x, float y, float scale,
                                 bool animated) {
        if (number < 1 || number > 50) return;
        const std::size_t index = static_cast<std::size_t>(number - 1);
        float width = 100.f * scale;
        float height = 100.f * scale;
        if (animated && !animatedObjectFrames[index].empty()) {
            width = static_cast<float>(animatedObjectFrames[index][0].size.x) * scale;
            height = static_cast<float>(animatedObjectFrames[index][0].size.y) * scale;
        } else if (!animated && objectTextures[index]) {
            width = static_cast<float>(objectTextures[index]->getSize().x) * scale;
            height = static_cast<float>(objectTextures[index]->getSize().y) * scale;
        }
        const float ox = x + width * 0.5f;
        const float oy = y + height * 0.5f;
        if (std::abs(ox - px) <= OBJECT_STREAM_X &&
            std::abs(oy - py) <= OBJECT_STREAM_Y) {
            if (animated) neededAnimated[index] = true;
            else neededStatic[index] = true;
        }
    };

    for (const auto& object : objects)
        markTextureNeeded(object.number, object.x, object.y, object.scale,
                          object.animated);
    // Touch hazards must also be available to NPCs, which can be farther from
    // the player than the normal object-streaming radius.
    for (const auto& hazard : hazards) {
        if (hazard.number >= 1 && hazard.number <= 50)
            neededStatic[static_cast<std::size_t>(hazard.number - 1)] = true;
    }
    for (const auto& placed : objects) {
        if (placed.animated && placed.damagesPlayer &&
            placed.number >= 1 && placed.number <= 50) {
            neededAnimated[static_cast<std::size_t>(placed.number - 1)] = true;
        }
    }
    for (const auto& npc : npcSpawns) {
        if (npc.type == "gif")
            markTextureNeeded(npc.animatedNumber, npc.position.x, npc.position.y,
                              npc.scale, true);
    }

    for (std::size_t i = 0; i < objectTextures.size(); ++i) {
        if (neededStatic[i]) ensureObjectTexture(static_cast<int>(i + 1));
        else {
            objectTextures[i].reset();
            objectAlphaMasks[i].clear();
        }
        if (neededAnimated[i]) ensureAnimatedObjectTexture(static_cast<int>(i + 1));
        else {
            animatedObjectFrames[i].clear();
            animatedCurrentFrame[i] = 0;
            animatedFrameTimer[i] = 0.f;
        }
    }
}

void TerrainManager::updateAnimations(float deltaTime) {
    const float dt = std::max(0.f, deltaTime);
    for (std::size_t i = 0; i < animatedObjectFrames.size(); ++i) {
        auto& frames = animatedObjectFrames[i];
        if (frames.size() <= 1) continue;
        animatedFrameTimer[i] += dt;
        int& current = animatedCurrentFrame[i];
        current = std::clamp(current, 0, static_cast<int>(frames.size()) - 1);
        int safety = 0;
        while (animatedFrameTimer[i] >= frames[static_cast<std::size_t>(current)].duration
               && safety++ < 20) {
            animatedFrameTimer[i] -=
                frames[static_cast<std::size_t>(current)].duration;
            current = (current + 1) % static_cast<int>(frames.size());
        }
    }
}

bool TerrainManager::isSolid(TerrainType) const {
    return true;
}

bool TerrainManager::loadLevel(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        std::cerr << "Failed to open level: " << filename << '\n';
        return false;
    }

    pieces.clear();
    objects.clear();
    hazards.clear();
    groundHoles.clear();
    npcSpawns.clear();
    itemSpawns.clear();
    ladderAreas.clear();
    checkpoints.clear();
    renderedObjectCount = 0;
    heldObjectIndex = -1;
    for (auto& texture : objectTextures) texture.reset();
    for (auto& mask : objectAlphaMasks) mask.clear();
    for (auto& frames : animatedObjectFrames) frames.clear();
    animatedCurrentFrame.fill(0);
    animatedFrameTimer.fill(0.f);
    objectLoadFailed.fill(false);
    animatedObjectLoadFailed.fill(false);
    pinnedAnimatedObjects.fill(false);

    std::string line;
    std::size_t lineNumber = 0;

    while (std::getline(file, line)) {
        ++lineNumber;
        if (line.empty() || line[0] == '#') continue;

        std::istringstream row(line);
        std::string marker;
        if (!(row >> marker)) continue;

        if (marker == ".o" || marker == ".i") {
            int number = 0;
            float x = 0.f, y = 0.f, scale = 1.f;
            char collision = 'p';
            char movement = 's';
            float drag = 100.f;
            char damageFlag = 'n';
            char layerFlag = 'l';
            float damagePerUpdate = 0.f;

            if (!(row >> number >> x >> y >> scale >> collision)) {
                std::cerr << "Invalid " << marker << " entry on line "
                          << lineNumber << '\n';
                continue;
            }

            // Optional movement settings remain backward-compatible.
            if (!(row >> movement)) {
                movement = 's';
                row.clear();
            } else if (movement == 'd') {
                if (!(row >> drag)) {
                    std::cerr << "Missing drag value on line "
                              << lineNumber << '\n';
                    continue;
                }
            }

            // .i-only settings: damage toggle, draw layer, damage per update.
            // Older .i entries default to no damage and behind the player.
            if (marker == ".i") {
                if (!(row >> damageFlag)) {
                    row.clear();
                    damageFlag = 'n';
                    layerFlag = 'l';
                    damagePerUpdate = 0.f;
                } else {
                    if (!(row >> layerFlag)) {
                        std::cerr << "Missing .i draw-layer flag on line "
                                  << lineNumber << '\n';
                        continue;
                    }
                    if (damageFlag == 'r') {
                        if (!(row >> damagePerUpdate)) {
                            std::cerr << "Missing .i damage value on line "
                                      << lineNumber << '\n';
                            continue;
                        }
                    } else {
                        // Keep the final value optional for non-damaging items.
                        if (!(row >> damagePerUpdate)) {
                            row.clear();
                            damagePerUpdate = 0.f;
                        }
                    }
                }
            }

            if (number < 1 || number > 50 ||
                (collision != 'p' && collision != 'e') ||
                (movement != 'd' && movement != 's') ||
                (marker == ".i" &&
                 ((damageFlag != 'r' && damageFlag != 'n') ||
                  (layerFlag != 'w' && layerFlag != 'l') ||
                  damagePerUpdate < 0.f))) {
                std::cerr << "Invalid " << marker << " entry on line "
                          << lineNumber << '\n';
                continue;
            }

            drag = std::clamp(drag, 0.f, 300.f);
            ObjectPiece object{};
            object.number = number;
            object.x = x;
            object.y = y;
            object.scale = scale;
            object.solid = (collision == 'e');
            object.movable = (movement == 'd');
            object.drag = drag;
            object.animated = (marker == ".i");
            object.damagesPlayer = (marker == ".i" && damageFlag == 'r');
            object.drawInFront = (marker == ".i" && layerFlag == 'w');
            object.damagePerUpdate =
                object.damagesPlayer ? damagePerUpdate : 0.f;
            objects.push_back(object);
            continue;
        }

        if (marker == ".r") {
            HazardPiece hazard{};
            if (!(row >> hazard.number >> hazard.x >> hazard.y >> hazard.damage)) {
                std::cerr << "Invalid .r entry on line " << lineNumber << '\n';
                continue;
            }

            char collision = 'p';
            if (!(row >> collision)) {
                row.clear();
                collision = 'p'; // Backward-compatible default.
            }

            if (hazard.number < 1 || hazard.number > 50 ||
                hazard.damage < 0.f || (collision != 'p' && collision != 'e')) {
                std::cerr << "Invalid .r object number, damage or p/e flag on line "
                          << lineNumber << '\n';
                continue;
            }

            // .r has no scale field. It uses the existing object scale of 0.25.
            hazard.solid = (collision == 'e');
            hazards.push_back(hazard);
            continue;
        }

        if (marker == ".m") {
            LadderArea ladder{};
            if (!(row >> ladder.x >> ladder.y >> ladder.height) ||
                ladder.height <= 0.f) {
                std::cerr << "Invalid .m entry on line " << lineNumber << '\n';
                continue;
            }
            // Width is optional so all existing .m entries remain valid.
            // Format: .m x y height [width]
            if (!(row >> ladder.width)) {
                ladder.width = 50.f;
                row.clear();
            }
            if (ladder.width <= 0.f) {
                std::cerr << "Invalid .m width on line " << lineNumber << '\n';
                continue;
            }
            ladderAreas.push_back(ladder);
            continue;
        }

        if (marker == ".u") {
            ItemSpawn item;
            if (!(row >> item.gifNumber >> item.position.x >> item.position.y
                      >> item.scale >> item.type >> item.pngNumber) ||
                item.gifNumber < 1 || item.gifNumber > 50 || item.scale <= 0.f ||
                (item.type != 's' && item.type != 'p') ||
                (item.type == 's' && (item.pngNumber < 1 || item.pngNumber > 50))) {
                std::cerr << "Invalid .u item entry on line " << lineNumber << '\n';
                continue;
            }
            // Potion entries deliberately ignore the PNG field.
            if (item.type == 'p') item.pngNumber = 0;
            itemSpawns.push_back(item);
            continue;
        }

        if (marker == ".s") {
            NPCSpawn spawn;
            spawn.type = "gif";
            float jumpHeight = 750.f;
            spawn.attackRange = 20.f;
            if (!(row >> spawn.animatedNumber >> spawn.position.x >> spawn.position.y
                      >> spawn.scale >> spawn.damage >> spawn.health >> spawn.speed
                      >> jumpHeight)) {
                std::cerr << "Invalid .s GIF NPC entry on line " << lineNumber << '\n';
                continue;
            }
            // Optional attack range may precede an optional item-drop suffix.
            std::string optionalToken;
            if (row >> optionalToken) {
                if (optionalToken != ".u") {
                    std::istringstream rangeValue(optionalToken);
                    if (!(rangeValue >> spawn.attackRange)) {
                        std::cerr << "Invalid .s attack range on line " << lineNumber << '\n';
                        continue;
                    }
                    optionalToken.clear();
                    row >> optionalToken;
                }
                if (!optionalToken.empty()) {
                    if (optionalToken != ".u" ||
                        !(row >> spawn.dropGifNumber >> spawn.dropScale
                              >> spawn.dropType >> spawn.dropPngNumber) ||
                        spawn.dropGifNumber < 1 || spawn.dropGifNumber > 50 ||
                        spawn.dropScale <= 0.f ||
                        (spawn.dropType != 's' && spawn.dropType != 'p') ||
                        (spawn.dropType == 's' &&
                         (spawn.dropPngNumber < 1 || spawn.dropPngNumber > 50))) {
                        std::cerr << "Invalid .u NPC drop on line " << lineNumber << '\n';
                        continue;
                    }
                    if (spawn.dropType == 'p') spawn.dropPngNumber = 0;
                }
            }
            if (spawn.animatedNumber < 1 || spawn.animatedNumber > 50 ||
                spawn.scale <= 0.f || spawn.health <= 0.f || spawn.speed < 0.f ||
                jumpHeight < 0.f || spawn.attackRange < 0.f) {
                std::cerr << "Invalid .s GIF NPC values on line " << lineNumber << '\n';
                continue;
            }
            spawn.jumpStrength = -jumpHeight;
            npcSpawns.push_back(spawn);
            continue;
        }

        if (marker == ".n") {
            NPCSpawn spawn;
            if (!(row >> spawn.type >> spawn.position.x >> spawn.position.y
                      >> spawn.scale >> spawn.damage >> spawn.health >> spawn.speed)) {
                std::cerr << "Invalid .n entry on line " << lineNumber << '\n';
                continue;
            }
            std::string dropMarker;
            if (row >> dropMarker) {
                if (dropMarker != ".u" ||
                    !(row >> spawn.dropGifNumber >> spawn.dropScale
                          >> spawn.dropType >> spawn.dropPngNumber) ||
                    spawn.dropGifNumber < 1 || spawn.dropGifNumber > 50 ||
                    spawn.dropScale <= 0.f ||
                    (spawn.dropType != 's' && spawn.dropType != 'p') ||
                    (spawn.dropType == 's' &&
                     (spawn.dropPngNumber < 1 || spawn.dropPngNumber > 50))) {
                    std::cerr << "Invalid .u NPC drop on line " << lineNumber << '\n';
                    continue;
                }
                if (spawn.dropType == 'p') spawn.dropPngNumber = 0;
            }
            npcSpawns.push_back(spawn);
            continue;
        }

        if (marker == ".q") {
            sf::Vector2f checkpoint{};
            if (!(row >> checkpoint.x >> checkpoint.y)) {
                std::cerr << "Invalid .q checkpoint entry on line " << lineNumber << '\n';
                continue;
            }
            checkpoints.push_back(checkpoint);
            continue;
        }

        if (marker == ".g") {
            GroundHole hole{};
            hole.width = 0.f;

            if (!(row >> hole.x)) {
                std::cerr << "Invalid .g entry on line " << lineNumber << '\n';
                continue;
            }

            // Format: .g x [width]. Ground Y is automatic.
            if (!(row >> hole.width)) {
                hole.width = 0.f;
                row.clear();
            }

            groundHoles.push_back(hole);
            continue;
        }

        // Backwards compatibility for the previous terrain format.
        float x = 0.f, y = 0.f, scale = 1.f;
        if (!(row >> x >> y >> scale)) {
            std::cerr << "Unknown or invalid level entry on line "
                      << lineNumber << ": " << marker << '\n';
            continue;
        }

        TerrainType type;
        bool valid = true;
        if      (marker == "block1")        type = TerrainType::Block1;
        else if (marker == "block2")        type = TerrainType::Block2;
        else if (marker == "block3")        type = TerrainType::Block3;
        else if (marker == "gradual-back")  type = TerrainType::GradualBack;
        else if (marker == "gradual-front") type = TerrainType::GradualFront;
        else if (marker == "steep-back")    type = TerrainType::SteepBack;
        else if (marker == "steep-front")   type = TerrainType::SteepFront;
        else if (marker == "ground")        continue; // Ground is automatic now.
        else valid = false;

        if (valid) pieces.push_back({type, x, y, scale});
        else std::cerr << "Unknown level object on line " << lineNumber
                       << ": " << marker << '\n';
    }

    std::cout << "Loaded " << pieces.size() << " terrain pieces, "
              << objects.size() << " objects, " << npcSpawns.size()
              << " NPCs and " << groundHoles.size() << " ground holes.\n";
    return true;
}

bool TerrainManager::isGroundHole(int tileIndex, float tileX) const {
    if (groundTexture.getSize().x == 0) return false;
    const float tileWidth =
        static_cast<float>(groundTexture.getSize().x) * groundScale;
    const float tileRight = tileX + tileWidth;

    for (const auto& hole : groundHoles) {
        if (hole.width <= 0.f) {
            // A simple .g x removes exactly the tile containing x.
            const int holeTile =
                static_cast<int>(std::floor(hole.x / tileWidth));
            if (tileIndex == holeTile) return true;
        }
        else if (tileX < hole.x + hole.width && tileRight > hole.x) {
            // An optional width removes every tile touched by the gap.
            return true;
        }
    }
    return false;
}

void TerrainManager::updateObjectPhysics(float deltaTime) {
    const float dt = std::clamp(deltaTime, 0.f, 0.05f);
    constexpr float objectGravity = 1200.f;

    auto overlapsHorizontally = [](const sf::FloatRect& a, const sf::FloatRect& b) {
        return a.position.x < b.position.x + b.size.x &&
               a.position.x + a.size.x > b.position.x;
    };

    std::vector<float> previousObjectY(objects.size());
    for (std::size_t i = 0; i < objects.size(); ++i)
        previousObjectY[i] = objects[i].y;

    for (std::size_t i = 0; i < objects.size(); ++i) {
        auto& object = objects[i];
        if (!object.movable) continue;

        // Movable objects must keep simulating even when they are far from the
        // player, so make sure their own texture/dimensions are available.
        if (object.animated)
            ensureAnimatedObjectTexture(object.number);
        else
            ensureObjectTexture(object.number);

        const sf::Vector2u size = getObjectSize(object);
        if (size.x == 0 || size.y == 0 || object.scale <= 0.f) continue;

        const sf::FloatRect bounds(
            {object.x, object.y},
            {static_cast<float>(size.x) * object.scale,
             static_cast<float>(size.y) * object.scale}
        );
        const float previousBottom = bounds.position.y + bounds.size.y;

        object.onGround = false;
        object.velocityY += objectGravity * dt;
        const float proposedBottom =
            previousBottom + object.velocityY * dt;

        float landingSurface = std::numeric_limits<float>::max();

        // Terrain platforms.
        for (const auto& piece : pieces) {
            const auto& texture = getTexture(piece.type);
            if (texture.getSize().x == 0 || texture.getSize().y == 0) continue;
            const sf::FloatRect platform(
                {piece.x, piece.y},
                {static_cast<float>(texture.getSize().x) * piece.scale,
                 static_cast<float>(texture.getSize().y) * piece.scale}
            );
            if (!overlapsHorizontally(bounds, platform)) continue;
            if (previousBottom <= platform.position.y + 4.f &&
                proposedBottom >= platform.position.y)
                landingSurface = std::min(landingSurface, platform.position.y);
        }

        // Other solid objects can support a falling movable object.
        for (std::size_t j = 0; j < objects.size(); ++j) {
            if (j == i || !objects[j].solid) continue;
            if (objects[j].animated)
                ensureAnimatedObjectTexture(objects[j].number);
            else
                ensureObjectTexture(objects[j].number);
            const sf::Vector2u otherSize = getObjectSize(objects[j]);
            if (otherSize.x == 0 || otherSize.y == 0) continue;
            const sf::FloatRect platform(
                {objects[j].x, objects[j].y},
                {static_cast<float>(otherSize.x) * objects[j].scale,
                 static_cast<float>(otherSize.y) * objects[j].scale}
            );
            if (!overlapsHorizontally(bounds, platform)) continue;
            const float previousPlatformTop = previousObjectY[j];
            const float currentPlatformTop = platform.position.y;
            if (previousBottom <= previousPlatformTop + 4.f &&
                proposedBottom >= std::min(previousPlatformTop, currentPlatformTop))
                landingSurface = std::min(landingSurface, currentPlatformTop);
        }

        // Automatically generated ground, respecting .g holes.
        if (worldWidth > 0.f && bounds.position.x < worldWidth &&
            bounds.position.x + bounds.size.x > 0.f &&
            previousBottom <= groundY + 4.f && proposedBottom >= groundY) {
            const float tileWidth =
                static_cast<float>(groundTexture.getSize().x) * groundScale;
            if (tileWidth > 0.f) {
                const int firstTile = std::max(
                    0, static_cast<int>(std::floor(bounds.position.x / tileWidth))
                );
                const int lastTile = std::min(
                    static_cast<int>(std::ceil(worldWidth / tileWidth)) - 1,
                    static_cast<int>(std::floor(
                        (bounds.position.x + bounds.size.x) / tileWidth
                    ))
                );
                for (int tile = firstTile; tile <= lastTile; ++tile) {
                    const float tileX = static_cast<float>(tile) * tileWidth;
                    if (isGroundHole(tile, tileX)) continue;
                    if (bounds.position.x < tileX + tileWidth &&
                        bounds.position.x + bounds.size.x > tileX) {
                        landingSurface = std::min(landingSurface, groundY);
                        break;
                    }
                }
            }
        }

        if (landingSurface != std::numeric_limits<float>::max()) {
            object.y = landingSurface - bounds.size.y;
            object.velocityY = 0.f;
            object.onGround = true;
        } else {
            object.y += object.velocityY * dt;
        }
    }
}

void TerrainManager::draw(sf::RenderWindow& window) const {
    renderedObjectCount = 0;
    const sf::View& view = window.getView();
    float viewLeft = view.getCenter().x - view.getSize().x * 0.5f - 232.f;
    float viewRight = view.getCenter().x + view.getSize().x * 0.5f + 232.f;

    for (const auto& piece : pieces) {
        const sf::Texture& texture = getTexture(piece.type);
        const float width = static_cast<float>(texture.getSize().x) * piece.scale;
        if (piece.x + width < viewLeft || piece.x > viewRight) continue;

        sf::Sprite sprite(texture);
        sprite.setPosition({piece.x, piece.y});
        sprite.setScale({piece.scale, piece.scale});
        window.draw(sprite);
        ++renderedObjectCount;
    }

    for (const auto& placed : objects) {
        if (placed.drawInFront) continue;
        const sf::Texture* texture = getObjectTexture(placed);
        if (!texture) continue;

        const float width = static_cast<float>(texture->getSize().x) * placed.scale;
        if (placed.x + width < viewLeft || placed.x > viewRight) continue;

        sf::Sprite sprite(*texture);
        sprite.setPosition({placed.x, placed.y});
        sprite.setScale({placed.scale, placed.scale});
        window.draw(sprite);
        ++renderedObjectCount;
    }

    // Draw touch-damage objects using the same streamed object textures.
    for (const auto& hazard : hazards) {
        const auto& texture =
            objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        if (!texture) continue;

        const float width =
            static_cast<float>(texture->getSize().x) * hazard.scale;
        if (hazard.x + width < viewLeft || hazard.x > viewRight) continue;

        sf::Sprite sprite(*texture);
        sprite.setPosition({hazard.x, hazard.y});
        sprite.setScale({hazard.scale, hazard.scale});
        window.draw(sprite);
        ++renderedObjectCount;
    }

    // Generate only the visible ground tiles, while the ground itself spans
    // the complete width of the 300 repeated background sections.
    if (groundTexture.getSize().x == 0 || worldWidth <= 0.f) return;

    const float tileWidth =
        static_cast<float>(groundTexture.getSize().x) * groundScale;
    if (tileWidth <= 0.f) return;

    const int firstTile = std::max(0, static_cast<int>(std::floor(viewLeft / tileWidth)));
    const int lastTile = std::min(
        static_cast<int>(std::ceil(worldWidth / tileWidth)) - 1,
        static_cast<int>(std::floor(viewRight / tileWidth))
    );

    for (int tile = firstTile; tile <= lastTile; ++tile) {
        const float x = static_cast<float>(tile) * tileWidth;
        if (isGroundHole(tile, x)) continue;

        sf::Sprite sprite(groundTexture);
        sprite.setScale({groundScale, groundScale});
        sprite.setPosition({x, groundY - 7.f * groundScale});
        window.draw(sprite);
        ++renderedObjectCount;
    }
}

void TerrainManager::drawForeground(sf::RenderWindow& window) const {
    const sf::View& view = window.getView();
    const float viewLeft = view.getCenter().x - view.getSize().x * 0.5f - 232.f;
    const float viewRight = view.getCenter().x + view.getSize().x * 0.5f + 232.f;

    for (const auto& placed : objects) {
        if (!placed.drawInFront) continue;

        const sf::Texture* texture = getObjectTexture(placed);
        if (!texture) continue;

        const float width = static_cast<float>(texture->getSize().x) * placed.scale;
        if (placed.x + width < viewLeft || placed.x > viewRight) continue;

        sf::Sprite sprite(*texture);
        sprite.setPosition({placed.x, placed.y});
        sprite.setScale({placed.scale, placed.scale});
        window.draw(sprite);
        ++renderedObjectCount;
    }
}

bool TerrainManager::isBlockedHorizontally(const sf::FloatRect& bounds) const {
    for (const auto& piece : pieces) {
        if (!isSolid(piece.type)) continue;
        const sf::Texture& texture = getTexture(piece.type);
        const sf::FloatRect target(
            {piece.x, piece.y},
            {
                static_cast<float>(texture.getSize().x) * piece.scale,
                static_cast<float>(texture.getSize().y) * piece.scale
            }
        );

        if (bounds.position.x < target.position.x + target.size.x &&
            bounds.position.x + bounds.size.x > target.position.x &&
            bounds.position.y < target.position.y + target.size.y &&
            bounds.position.y + bounds.size.y > target.position.y)
            return true;
    }

    for (const auto& hazard : hazards) {
        if (!hazard.solid) continue;
        const auto& texture = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        if (!texture) continue;
        const sf::FloatRect target(
            {hazard.x, hazard.y},
            {static_cast<float>(texture->getSize().x) * hazard.scale,
             static_cast<float>(texture->getSize().y) * hazard.scale}
        );
        if (bounds.position.x < target.position.x + target.size.x &&
            bounds.position.x + bounds.size.x > target.position.x &&
            bounds.position.y < target.position.y + target.size.y &&
            bounds.position.y + bounds.size.y > target.position.y)
            return true;
    }

    for (const auto& placed : objects) {
        if (placed.solid && objectAlphaOverlaps(bounds, placed))
            return true;
    }
    return false;
}

bool TerrainManager::hasSupportAt(
    const sf::FloatRect& actorBounds,
    float direction
) const {
    const float footY = actorBounds.position.y + actorBounds.size.y;
    const float edgeX = direction >= 0.f
        ? actorBounds.position.x + actorBounds.size.x + 3.f
        : actorBounds.position.x - 3.f;

    // A tiny downward probe checks the same terrain, placed objects, solid
    // hazards and ground-hole rules used by normal character collision.
    sf::RectangleShape probe({4.f, 5.f});
    probe.setPosition({edgeX - 2.f, footY - 1.f});
    float probeVelocity = 1.f;
    return checkCollision(probe, footY, probeVelocity);
}

bool TerrainManager::getSupportOrigin(
    const sf::FloatRect& actorBounds,
    sf::Vector2f& origin
) {
    const float footY = actorBounds.position.y + actorBounds.size.y;
    float bestDifference = 6.f;
    bool found = false;

    for (const auto& piece : pieces) {
        const sf::Texture& texture = getTexture(piece.type);
        const float width = static_cast<float>(texture.getSize().x) * piece.scale;
        const bool horizontal = actorBounds.position.x < piece.x + width &&
            actorBounds.position.x + actorBounds.size.x > piece.x;
        const float difference = std::abs(footY - piece.y);
        if (horizontal && difference < bestDifference) {
            bestDifference = difference;
            origin = {piece.x, piece.y};
            found = true;
        }
    }

    for (const auto& placed : objects) {
        if (!placed.solid) continue;
        const sf::Vector2u size = getObjectSize(placed);
        const auto* alpha = getObjectAlphaMask(placed);
        if (size.x == 0 || size.y == 0 || !alpha || placed.scale <= 0.f)
            continue;
        const int x0 = std::clamp(static_cast<int>(std::floor(
            (actorBounds.position.x - placed.x) / placed.scale)), 0,
            static_cast<int>(size.x));
        const int x1 = std::clamp(static_cast<int>(std::ceil(
            (actorBounds.position.x + actorBounds.size.x - placed.x) / placed.scale)),
            0, static_cast<int>(size.x));
        float surface = std::numeric_limits<float>::max();
        for (int tx = x0; tx < x1; ++tx) {
            for (unsigned int ty = 0; ty < size.y; ++ty) {
                const std::size_t pixel = static_cast<std::size_t>(ty) * size.x +
                    static_cast<std::size_t>(tx);
                if (pixel < alpha->size() && (*alpha)[pixel] > 8) {
                    surface = std::min(surface, placed.y + ty * placed.scale);
                    break;
                }
            }
        }
        const float difference = std::abs(footY - surface);
        if (surface < std::numeric_limits<float>::max() && difference < bestDifference) {
            bestDifference = difference;
            origin = {placed.x, placed.y};
            found = true;
        }
    }

    for (const auto& hazard : hazards) {
        if (!hazard.solid) continue;
        const float roughSize = 1000.f * hazard.scale;
        if (actorBounds.position.x > hazard.x + roughSize ||
            actorBounds.position.x + actorBounds.size.x < hazard.x - roughSize ||
            actorBounds.position.y > hazard.y + roughSize ||
            actorBounds.position.y + actorBounds.size.y < hazard.y - roughSize)
            continue;
        if (!ensureObjectTexture(hazard.number)) continue;
        const auto& texture = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        const float width = static_cast<float>(texture->getSize().x) * hazard.scale;
        const bool horizontal = actorBounds.position.x < hazard.x + width &&
            actorBounds.position.x + actorBounds.size.x > hazard.x;
        const float difference = std::abs(footY - hazard.y);
        if (horizontal && difference < bestDifference) {
            bestDifference = difference;
            origin = {hazard.x, hazard.y};
            found = true;
        }
    }

    if (groundTexture.getSize().x > 0 && worldWidth > 0.f) {
        const float tileWidth = static_cast<float>(groundTexture.getSize().x) * groundScale;
        if (tileWidth > 0.f && std::abs(footY - groundY) < bestDifference) {
            const float centreX = actorBounds.position.x + actorBounds.size.x * 0.5f;
            const int tile = static_cast<int>(std::floor(centreX / tileWidth));
            const float tileX = static_cast<float>(tile) * tileWidth;
            if (!isGroundHole(tile, tileX)) {
                origin = {tileX, groundY};
                found = true;
            }
        }
    }
    return found;
}

float TerrainManager::getTouchHazardDamage(
    const sf::FloatRect& bounds
) {
    float totalDamage = 0.f;

    for (const auto& hazard : hazards) {
        if (!ensureObjectTexture(hazard.number)) continue;
        const auto& texture =
            objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        if (!texture) continue;

        const sf::FloatRect target(
            {hazard.x, hazard.y},
            {
                static_cast<float>(texture->getSize().x) * hazard.scale,
                static_cast<float>(texture->getSize().y) * hazard.scale
            }
        );

        const bool touching =
            bounds.position.x < target.position.x + target.size.x &&
            bounds.position.x + bounds.size.x > target.position.x &&
            bounds.position.y < target.position.y + target.size.y &&
            bounds.position.y + bounds.size.y > target.position.y;

        if (touching)
            totalDamage += hazard.damage;
    }

    // Animated .i objects can independently deal contact damage.
    // Alpha-mask overlap keeps transparent parts of the GIF/object harmless.
    for (const auto& placed : objects) {
        if (!placed.animated || !placed.damagesPlayer ||
            placed.damagePerUpdate <= 0.f)
            continue;
        ensureAnimatedObjectTexture(placed.number);
        if (objectAlphaOverlaps(bounds, placed))
            totalDamage += placed.damagePerUpdate;
    }

    return totalDamage;
}

float TerrainManager::resolvePlayerHorizontalMovement(
    const sf::FloatRect& playerBounds,
    float requestedMovement,
    float deltaTime
) {
    if (std::abs(requestedMovement) < 0.0001f)
        return 0.f;

    const float direction = requestedMovement > 0.f ? 1.f : -1.f;
    const float requestedDistance = std::abs(requestedMovement);

    // Find the closest solid object that is actually IN FRONT of the player.
    // This directional test is important: an object behind the player must
    // never be treated as something being pushed when the player walks away.
    std::size_t nearestIndex = objects.size();
    float nearestGap = requestedDistance + 1.f;
    float nearestPenetration = 0.f;
    float nearestContactGap = requestedDistance + 1.f;
    sf::FloatRect nearestBounds{};
    float nearestHazardGap = requestedDistance + 1.f;

    // Solid hazards are fixed blockers, just like fixed objects.
    for (const auto& hazard : hazards) {
        if (!hazard.solid) continue;
        const auto& texture = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        if (!texture) continue;
        const sf::FloatRect target(
            {hazard.x, hazard.y},
            {static_cast<float>(texture->getSize().x) * hazard.scale,
             static_cast<float>(texture->getSize().y) * hazard.scale}
        );
        const bool vertical =
            playerBounds.position.y < target.position.y + target.size.y - 0.5f &&
            playerBounds.position.y + playerBounds.size.y > target.position.y + 0.5f;
        if (!vertical) continue;
        float gap = direction > 0.f
            ? target.position.x - (playerBounds.position.x + playerBounds.size.x)
            : playerBounds.position.x - (target.position.x + target.size.x);
        if (gap >= -0.5f && gap <= requestedDistance)
            nearestHazardGap = std::min(nearestHazardGap, std::max(0.f, gap));
    }

    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto& placed = objects[i];
        if (!placed.solid)
            continue;

        const sf::Vector2u objectSize = getObjectSize(placed);
        if (objectSize.x == 0 || objectSize.y == 0)
            continue;

        const sf::FloatRect target(
            {placed.x, placed.y},
            {
                static_cast<float>(objectSize.x) * placed.scale,
                static_cast<float>(objectSize.y) * placed.scale
            }
        );

        float gap = 0.f;
        if (!getObjectContactGap(
                playerBounds, placed, direction, requestedDistance, gap
            ))
            continue;

        // The gap is measured to the nearest opaque pixel, not the image's
        // outer rectangle. Transparent margins and holes remain walk-through.
        const float forwardGap = std::max(0.f, gap);
        if (nearestIndex == objects.size() || forwardGap < nearestGap) {
            nearestIndex = i;
            nearestGap = forwardGap;
            nearestContactGap = gap;
            nearestPenetration = std::max(0.f, -gap);
            nearestBounds = target;
        }
    }

    if (nearestHazardGap <= nearestGap)
        return direction * nearestHazardGap;

    if (nearestIndex != objects.size()) {
        auto& placed = objects[nearestIndex];

        // A fixed object is completely immovable. No position is ever changed.
        if (!placed.movable || placed.drag <= 0.f)
            return direction * nearestContactGap;

        const float penetration = nearestPenetration;
        const float requestedPush =
            std::max(0.f, requestedDistance - nearestGap) + penetration;

        if (requestedPush <= 0.f)
            return direction * nearestGap;

        // Drag is the maximum movement speed in pixels per second.
        float allowedPush = std::min(
            requestedPush,
            std::clamp(placed.drag, 0.f, 300.f) *
                std::max(0.f, deltaTime)
        );

        if (allowedPush <= 0.0001f)
            return direction * (penetration > 0.f ? -penetration : nearestGap);

        // Limit the push so the object cannot enter terrain or another solid
        // object. If there is a small gap, the object may move exactly to it.
        for (const auto& piece : pieces) {
            const sf::Texture& terrainTexture = getTexture(piece.type);
            const sf::FloatRect obstacle(
                {piece.x, piece.y},
                {
                    static_cast<float>(terrainTexture.getSize().x) * piece.scale,
                    static_cast<float>(terrainTexture.getSize().y) * piece.scale
                }
            );

            const bool vertical =
                nearestBounds.position.y < obstacle.position.y + obstacle.size.y &&
                nearestBounds.position.y + nearestBounds.size.y > obstacle.position.y;

            if (!vertical)
                continue;

            const float objectCenterX =
                nearestBounds.position.x + nearestBounds.size.x * 0.5f;
            const float obstacleCenterX =
                obstacle.position.x + obstacle.size.x * 0.5f;

            if (direction > 0.f && obstacleCenterX > objectCenterX) {
                const float gap =
                    obstacle.position.x -
                    (nearestBounds.position.x + nearestBounds.size.x);
                allowedPush = std::min(allowedPush, std::max(0.f, gap));
            }
            else if (direction < 0.f && obstacleCenterX < objectCenterX) {
                const float gap =
                    nearestBounds.position.x -
                    (obstacle.position.x + obstacle.size.x);
                allowedPush = std::min(allowedPush, std::max(0.f, gap));
            }
        }

        for (const auto& hazard : hazards) {
            if (!hazard.solid) continue;
            const auto& hazardTexture =
                objectTextures[static_cast<std::size_t>(hazard.number - 1)];
            if (!hazardTexture) continue;
            const sf::FloatRect obstacle(
                {hazard.x, hazard.y},
                {static_cast<float>(hazardTexture->getSize().x) * hazard.scale,
                 static_cast<float>(hazardTexture->getSize().y) * hazard.scale}
            );
            const bool vertical =
                nearestBounds.position.y < obstacle.position.y + obstacle.size.y &&
                nearestBounds.position.y + nearestBounds.size.y > obstacle.position.y;
            if (!vertical) continue;
            const float objectCenterX =
                nearestBounds.position.x + nearestBounds.size.x * 0.5f;
            const float obstacleCenterX =
                obstacle.position.x + obstacle.size.x * 0.5f;
            if (direction > 0.f && obstacleCenterX > objectCenterX) {
                const float gap = obstacle.position.x -
                    (nearestBounds.position.x + nearestBounds.size.x);
                allowedPush = std::min(allowedPush, std::max(0.f, gap));
            }
            else if (direction < 0.f && obstacleCenterX < objectCenterX) {
                const float gap = nearestBounds.position.x -
                    (obstacle.position.x + obstacle.size.x);
                allowedPush = std::min(allowedPush, std::max(0.f, gap));
            }
        }

        for (std::size_t j = 0; j < objects.size(); ++j) {
            if (j == nearestIndex || !objects[j].solid)
                continue;

            const sf::Vector2u otherSize = getObjectSize(objects[j]);
            if (otherSize.x == 0 || otherSize.y == 0)
                continue;

            const sf::FloatRect obstacle(
                {objects[j].x, objects[j].y},
                {
                    static_cast<float>(otherSize.x) * objects[j].scale,
                    static_cast<float>(otherSize.y) * objects[j].scale
                }
            );

            const bool vertical =
                nearestBounds.position.y < obstacle.position.y + obstacle.size.y &&
                nearestBounds.position.y + nearestBounds.size.y > obstacle.position.y;

            if (!vertical)
                continue;

            const float objectCenterX =
                nearestBounds.position.x + nearestBounds.size.x * 0.5f;
            const float obstacleCenterX =
                obstacle.position.x + obstacle.size.x * 0.5f;

            if (direction > 0.f && obstacleCenterX > objectCenterX) {
                const float gap =
                    obstacle.position.x -
                    (nearestBounds.position.x + nearestBounds.size.x);
                allowedPush = std::min(allowedPush, std::max(0.f, gap));
            }
            else if (direction < 0.f && obstacleCenterX < objectCenterX) {
                const float gap =
                    nearestBounds.position.x -
                    (obstacle.position.x + obstacle.size.x);
                allowedPush = std::min(allowedPush, std::max(0.f, gap));
            }
        }

        if (allowedPush <= 0.0001f)
            return direction * (penetration > 0.f ? -penetration : nearestGap);

        const float objectMovement = direction * allowedPush;
        placed.x += objectMovement;

        // Keep the player and the object moving together only while contact
        // is maintained. The player cannot outrun the object's drag speed.
        const float playerPushMovement = penetration > 0.f
            ? std::max(0.f, allowedPush - penetration)
            : nearestGap + allowedPush;
        return direction * playerPushMovement;
    }

    // No placed object is in the way. Sweep the player against terrain.
    sf::FloatRect proposedPlayer = playerBounds;
    proposedPlayer.position.x += requestedMovement;

    for (const auto& piece : pieces) {
        const sf::Texture& texture = getTexture(piece.type);
        const sf::FloatRect target(
            {piece.x, piece.y},
            {
                static_cast<float>(texture.getSize().x) * piece.scale,
                static_cast<float>(texture.getSize().y) * piece.scale
            }
        );

        const bool overlap =
            proposedPlayer.position.x < target.position.x + target.size.x &&
            proposedPlayer.position.x + proposedPlayer.size.x > target.position.x &&
            proposedPlayer.position.y < target.position.y + target.size.y &&
            proposedPlayer.position.y + proposedPlayer.size.y > target.position.y;

        if (overlap)
            return 0.f;
    }

    return requestedMovement;
}

bool TerrainManager::checkCollision(
    sf::RectangleShape& object,
    float previousBottom,
    float& velocityY
) const {
    bool onGround = false;
    sf::FloatRect bounds = object.getGlobalBounds();

    // Existing terrain pieces.
    for (const auto& piece : pieces) {
        if (!isSolid(piece.type)) continue;
        const sf::Texture& texture = getTexture(piece.type);
        const sf::FloatRect target(
            {piece.x, piece.y},
            {
                static_cast<float>(texture.getSize().x) * piece.scale,
                static_cast<float>(texture.getSize().y) * piece.scale
            }
        );

        const bool horizontal =
            bounds.position.x < target.position.x + target.size.x &&
            bounds.position.x + bounds.size.x > target.position.x;
        const bool landing =
            previousBottom <= target.position.y + 4.f &&
            bounds.position.y + bounds.size.y >= target.position.y;

        if (horizontal && landing && velocityY >= 0.f) {
            object.setPosition({object.getPosition().x,
                                target.position.y - bounds.size.y});
            velocityY = 0.f;
            onGround = true;
            bounds = object.getGlobalBounds();
        }
    }

    // Solid user-placed objects. Collision follows the PNG/GIF alpha channel,
    // so transparent holes do not become invisible walls.
    for (const auto& placed : objects) {
        if (!placed.solid) continue;
        const sf::Vector2u size = getObjectSize(placed);
        const auto* alpha = getObjectAlphaMask(placed);
        if (size.x == 0 || size.y == 0 || !alpha || placed.scale <= 0.f)
            continue;

        float bestSurface = std::numeric_limits<float>::max();
        const int texXStart = std::clamp(
            static_cast<int>(std::floor(
                (bounds.position.x - placed.x) / placed.scale
            )),
            0, static_cast<int>(size.x)
        );
        const int texXEnd = std::clamp(
            static_cast<int>(std::ceil(
                (bounds.position.x + bounds.size.x - placed.x) / placed.scale
            )),
            0, static_cast<int>(size.x)
        );

        if (velocityY >= 0.f) {
            for (int texX = texXStart; texX < texXEnd; ++texX) {
                const float pixelLeft = placed.x + texX * placed.scale;
                if (pixelLeft >= bounds.position.x + bounds.size.x ||
                    pixelLeft + placed.scale <= bounds.position.x)
                    continue;

                for (unsigned int texY = 0; texY < size.y; ++texY) {
                    const std::size_t pixel =
                        static_cast<std::size_t>(texY) * size.x +
                        static_cast<std::size_t>(texX);
                    if (pixel >= alpha->size() || (*alpha)[pixel] <= 8)
                        continue;

                    const float surfaceY =
                        placed.y + static_cast<float>(texY) * placed.scale;
                    if (previousBottom <= surfaceY + 4.f &&
                        bounds.position.y + bounds.size.y >= surfaceY) {
                        bestSurface = std::min(bestSurface, surfaceY);
                    }
                    break;
                }
            }
        }

        if (bestSurface != std::numeric_limits<float>::max()) {
            object.setPosition({
                object.getPosition().x,
                bestSurface - bounds.size.y
            });
            velocityY = 0.f;
            onGround = true;
            bounds = object.getGlobalBounds();
        }
    }

    // Solid .r hazards can also be stood on when their collision flag is e.
    for (const auto& hazard : hazards) {
        if (!hazard.solid) continue;
        const auto& texture = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        if (!texture) continue;
        const sf::FloatRect target(
            {hazard.x, hazard.y},
            {static_cast<float>(texture->getSize().x) * hazard.scale,
             static_cast<float>(texture->getSize().y) * hazard.scale}
        );
        const bool horizontal =
            bounds.position.x < target.position.x + target.size.x &&
            bounds.position.x + bounds.size.x > target.position.x;
        const bool landing =
            previousBottom <= target.position.y + 4.f &&
            bounds.position.y + bounds.size.y >= target.position.y;
        if (horizontal && landing && velocityY >= 0.f) {
            object.setPosition({object.getPosition().x,
                                target.position.y - bounds.size.y});
            velocityY = 0.f;
            onGround = true;
            bounds = object.getGlobalBounds();
        }
        else {
            const float previousTop = previousBottom - bounds.size.y;
            const float targetBottom = target.position.y + target.size.y;
            const bool hittingCeiling =
                horizontal && velocityY < 0.f &&
                previousTop >= targetBottom - 4.f &&
                bounds.position.y <= targetBottom;
            if (hittingCeiling) {
                object.setPosition({object.getPosition().x, targetBottom});
                velocityY = 0.f;
                bounds = object.getGlobalBounds();
            }
        }
    }

    // Automatically generated ground, with any .g gaps omitted.
    if (groundTexture.getSize().x > 0 && worldWidth > 0.f) {
        const float tileWidth =
            static_cast<float>(groundTexture.getSize().x) * groundScale;

        if (tileWidth > 0.f) {
            const int firstTile = std::max(
                0, static_cast<int>(std::floor(bounds.position.x / tileWidth))
            );
            const int lastTile = std::min(
                static_cast<int>(std::ceil(worldWidth / tileWidth)) - 1,
                static_cast<int>(std::floor(
                    (bounds.position.x + bounds.size.x) / tileWidth
                ))
            );

            const bool landing =
                previousBottom <= groundY &&
                bounds.position.y + bounds.size.y >= groundY;

            if (landing && velocityY >= 0.f) {
                for (int tile = firstTile; tile <= lastTile; ++tile) {
                    const float tileX = static_cast<float>(tile) * tileWidth;
                    if (isGroundHole(tile, tileX)) continue;

                    if (bounds.position.x < tileX + tileWidth &&
                        bounds.position.x + bounds.size.x > tileX) {
                        object.setPosition({object.getPosition().x,
                                            groundY - bounds.size.y});
                        velocityY = 0.f;
                        onGround = true;
                        break;
                    }
                }
            }
        }
    }

    return onGround;
}


float TerrainManager::getObjectPullSpeed(
    const sf::FloatRect& playerBounds,
    bool facingRight,
    bool holding
) const {
    if (!holding) return -1.f;
    const float direction = facingRight ? 1.f : -1.f;

    if (heldObjectIndex >= 0 &&
        heldObjectIndex < static_cast<int>(objects.size())) {
        const auto& held = objects[static_cast<std::size_t>(heldObjectIndex)];
        if (held.movable && held.drag > 0.f) {
            const sf::Vector2u size = getObjectSize(held);
            if (size.x == 0 || size.y == 0) return 0.f;
            sf::FloatRect testBounds(
                {held.x - direction * 2.f, held.y},
                {static_cast<float>(size.x) * held.scale,
                 static_cast<float>(size.y) * held.scale}
            );
            auto overlaps = [](const sf::FloatRect& a, const sf::FloatRect& b) {
                return a.position.x < b.position.x + b.size.x &&
                       a.position.x + a.size.x > b.position.x &&
                       a.position.y < b.position.y + b.size.y &&
                       a.position.y + a.size.y > b.position.y;
            };
            for (const auto& piece : pieces) {
                const auto& tex = getTexture(piece.type);
                const sf::FloatRect obstacle(
                    {piece.x, piece.y},
                    {static_cast<float>(tex.getSize().x) * piece.scale,
                     static_cast<float>(tex.getSize().y) * piece.scale}
                );
                if (overlaps(testBounds, obstacle)) return 0.f;
            }
            for (std::size_t i = 0; i < objects.size(); ++i) {
                if (i == static_cast<std::size_t>(heldObjectIndex) || !objects[i].solid)
                    continue;
                if (objectAlphaOverlaps(testBounds, objects[i])) return 0.f;
            }
            for (const auto& hazard : hazards) {
                if (!hazard.solid) continue;
                const auto& tex = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
                if (!tex) continue;
                const sf::FloatRect obstacle(
                    {hazard.x, hazard.y},
                    {static_cast<float>(tex->getSize().x) * hazard.scale,
                     static_cast<float>(tex->getSize().y) * hazard.scale}
                );
                if (overlaps(testBounds, obstacle)) return 0.f;
            }
            return std::clamp(held.drag, 0.f, 300.f);
        }
    }

    float closestGap = 20.01f;
    float result = -1.f;
    int resultIndex = -1;
    for (std::size_t candidateIndex = 0; candidateIndex < objects.size(); ++candidateIndex) {
        const auto& candidate = objects[candidateIndex];
        if (!candidate.movable || candidate.drag <= 0.f)
            continue;
        const sf::Vector2u size = getObjectSize(candidate);
        if (size.x == 0 || size.y == 0) continue;
        const sf::FloatRect bounds(
            {candidate.x, candidate.y},
            {static_cast<float>(size.x) * candidate.scale,
             static_cast<float>(size.y) * candidate.scale}
        );
        sf::FloatRect playerContact = playerBounds;
        if (!objectAlphaOverlaps(playerContact, candidate) &&
            !(playerBounds.position.y < bounds.position.y + bounds.size.y &&
              playerBounds.position.y + playerBounds.size.y >= bounds.position.y - 3.f))
            continue;
        const float gap = direction > 0.f
            ? bounds.position.x - (playerBounds.position.x + playerBounds.size.x)
            : playerBounds.position.x - (bounds.position.x + bounds.size.x);
        if (gap >= -20.f && gap <= 20.f && std::abs(gap) < closestGap) {
            closestGap = std::abs(gap);
            result = std::clamp(candidate.drag, 0.f, 300.f);
            resultIndex = static_cast<int>(candidateIndex);
        }
    }
    if (resultIndex >= 0) {
        const auto& candidate = objects[static_cast<std::size_t>(resultIndex)];
        const sf::Vector2u size = getObjectSize(candidate);
        sf::FloatRect testBounds(
            {candidate.x - direction * 2.f, candidate.y},
            {static_cast<float>(size.x) * candidate.scale,
             static_cast<float>(size.y) * candidate.scale}
        );
        auto overlapsRect = [](const sf::FloatRect& a, const sf::FloatRect& b) {
            return a.position.x < b.position.x + b.size.x &&
                   a.position.x + a.size.x > b.position.x &&
                   a.position.y < b.position.y + b.size.y &&
                   a.position.y + a.size.y > b.position.y;
        };
        for (const auto& piece : pieces) {
            const auto& tex = getTexture(piece.type);
            const sf::FloatRect obstacle(
                {piece.x, piece.y},
                {static_cast<float>(tex.getSize().x) * piece.scale,
                 static_cast<float>(tex.getSize().y) * piece.scale}
            );
            if (overlapsRect(testBounds, obstacle)) return 0.f;
        }
        for (std::size_t i = 0; i < objects.size(); ++i) {
            if (i == static_cast<std::size_t>(resultIndex) || !objects[i].solid)
                continue;
            if (objectAlphaOverlaps(testBounds, objects[i])) return 0.f;
        }
        for (const auto& hazard : hazards) {
            if (!hazard.solid) continue;
            const auto& tex = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
            if (!tex) continue;
            const sf::FloatRect obstacle(
                {hazard.x, hazard.y},
                {static_cast<float>(tex->getSize().x) * hazard.scale,
                 static_cast<float>(tex->getSize().y) * hazard.scale}
            );
            if (overlapsRect(testBounds, obstacle)) return 0.f;
        }
    }
    return result;
}

void TerrainManager::updateObjectPull(
    const sf::FloatRect& playerBounds,
    bool facingRight,
    bool holding,
    float deltaTime
) {
    if (!holding) {
        heldObjectIndex = -1;
        return;
    }

    const float direction = facingRight ? 1.f : -1.f;
    auto getBounds = [&](const ObjectPiece& object) -> sf::FloatRect {
        const sf::Vector2u size = getObjectSize(object);
        return sf::FloatRect(
            {object.x, object.y},
            {static_cast<float>(size.x) * object.scale,
             static_cast<float>(size.y) * object.scale}
        );
    };

    if (heldObjectIndex < 0 || heldObjectIndex >= static_cast<int>(objects.size())) {
        heldObjectIndex = -1;
        float closestGap = 20.01f;
        for (std::size_t i = 0; i < objects.size(); ++i) {
            const auto& candidate = objects[i];
            if (!candidate.movable || candidate.drag <= 0.f)
                continue;
            const sf::FloatRect bounds = getBounds(candidate);
            if (bounds.size.x <= 0.f) continue;
            sf::FloatRect playerContact = playerBounds;
            const bool vertical =
                playerContact.position.y < bounds.position.y + bounds.size.y &&
                playerContact.position.y + playerContact.size.y > bounds.position.y;
            if (!vertical) continue;
            const float gap = direction > 0.f
                ? bounds.position.x - (playerBounds.position.x + playerBounds.size.x)
                : playerBounds.position.x - (bounds.position.x + bounds.size.x);
            if (gap >= -20.f && gap <= 20.f && std::abs(gap) < closestGap) {
                closestGap = std::abs(gap);
                heldObjectIndex = static_cast<int>(i);
            }
        }
    }

    if (heldObjectIndex < 0 || heldObjectIndex >= static_cast<int>(objects.size()))
        return;

    auto& held = objects[static_cast<std::size_t>(heldObjectIndex)];
    if (!held.movable) { heldObjectIndex = -1; return; }
    sf::FloatRect bounds = getBounds(held);
    sf::FloatRect playerContact = playerBounds;
    const bool vertical =
        playerContact.position.y < bounds.position.y + bounds.size.y &&
        playerContact.position.y + playerContact.size.y > bounds.position.y;
    const bool stillInFront = direction > 0.f
        ? bounds.position.x + bounds.size.x > playerBounds.position.x
        : bounds.position.x < playerBounds.position.x + playerBounds.size.x;
    if (!vertical || !stillInFront) { heldObjectIndex = -1; return; }

    // Pull at this object's configured drag speed. The player is capped to the
    // same speed while pulling, so the gap cannot grow just because the player
    // has the normal 300 px/s movement speed.
    float gap = direction > 0.f
        ? bounds.position.x - (playerBounds.position.x + playerBounds.size.x)
        : playerBounds.position.x - (bounds.position.x + bounds.size.x);
    const float pullSpeed = std::clamp(held.drag, 0.f, 300.f);
    const float amount = std::min(
        std::max(0.f, gap), pullSpeed * std::max(0.f, deltaTime)
    );
    if (amount <= 0.f) return;
    const float movement = -direction * amount;
    sf::FloatRect proposed = bounds;
    proposed.position.x += movement;

    auto intersects = [](const sf::FloatRect& a, const sf::FloatRect& b) {
        return a.position.x < b.position.x + b.size.x &&
               a.position.x + a.size.x > b.position.x &&
               a.position.y < b.position.y + b.size.y &&
               a.position.y + a.size.y > b.position.y;
    };

    for (const auto& piece : pieces) {
        const auto& texture = getTexture(piece.type);
        const sf::FloatRect obstacle(
            {piece.x, piece.y},
            {static_cast<float>(texture.getSize().x) * piece.scale,
             static_cast<float>(texture.getSize().y) * piece.scale}
        );
        if (intersects(proposed, obstacle)) return;
    }
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (i == static_cast<std::size_t>(heldObjectIndex) || !objects[i].solid)
            continue;
        if (objectAlphaOverlaps(proposed, objects[i])) return;
    }
    for (const auto& hazard : hazards) {
        if (!hazard.solid) continue;
        const auto& texture = objectTextures[static_cast<std::size_t>(hazard.number - 1)];
        if (!texture) continue;
        const sf::FloatRect obstacle(
            {hazard.x, hazard.y},
            {static_cast<float>(texture->getSize().x) * hazard.scale,
             static_cast<float>(texture->getSize().y) * hazard.scale}
        );
        if (intersects(proposed, obstacle)) return;
    }

    held.x += movement;
}
