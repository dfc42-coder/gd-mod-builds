#pragma once
#include <util.hpp>
#include <unordered_map>
#include <cstring>
#include <optional>
#include <array>
#include <cstdint>

struct ObjectContainer;
struct Player;

struct Object : public Entity {
    /// NOT object id. A unique ID associated with each Object for direct comparisons
    int id;

    /**
     * In GD, some objects have their collision checks later than others (blocks, hazards). 
     * A higher prio numbers means collisions are processed later.
     */
    int prio;

    Vec2D basePos;
    Vec2D offset;
    std::array<int, 16> groups{};
    uint8_t groupCount = 0;
    bool noTouch = false;

    bool hasGroup(int g) const {
        for (uint8_t i = 0; i < groupCount; ++i) if (groups[i] == g) return true;
        return false;
    }
    bool addGroup(int g) {
        if (g <= 0 || hasGroup(g)) return false;
        if (groupCount < groups.size()) { groups[groupCount++] = g; return true; }
        return false;
    }

    Object() = default;
    Object(Vec2D size, std::unordered_map<int, std::string>&& fields);

    /// Determines if the object should be counted as colliding with the player.
    virtual bool touching(Player const&) const;

    /// Where all of the collision magic happens.
    virtual void collide(Player&) const;

    /// Create an object from a given level string mapping.
    static std::optional<ObjectContainer> create(std::unordered_map<int, std::string>&& ob);
};

/**
 * In the simulator, there are many classes that subclass Object. Some of these add member variables
 * and all of them have virtual overrides. Under normal circumstances, this would require every Object
 * class to be dynamically allocated, which is inefficient.
 * 
 * ObjectContainer provides a solution to this by storing every created Object subclass in a padded
 * container class. Doing this instead of dynamic allocation not only saves time from heap allocation,
 * it also allows for better CPU caching since all Object classes are stored contiguously in memory.
 */
struct ObjectContainer {
    alignas(Object) char buffer[sizeof(Object) + 0x10] = {0};

    ObjectContainer(ObjectContainer& cont) { memcpy(buffer, cont.buffer, sizeof(buffer)); }
    ObjectContainer(ObjectContainer const& cont) { memcpy(buffer, cont.buffer, sizeof(buffer)); }

    template <class T>
    ObjectContainer(T&& obj) {
        static_assert(sizeof(T) <= sizeof(buffer));
        memcpy(buffer, (void*)&obj, sizeof(T));
    }
    Object const* operator->() const {
        return reinterpret_cast<Object const*>(buffer);
    }
    Object* operator->() {
        return reinterpret_cast<Object*>(buffer);
    }
};
