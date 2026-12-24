#pragma once
#include <Object.hpp>
#include <Player.hpp>
#include <vector>
#include <unordered_map>


/**
 * In order to use the simulator, you must create a Level. The Level class is
 * the root class of everything else, containing both objects and player states,
 * as well as the main update function. See Level.cpp for implementation info.
 */
class Level {
	/// Called by constructor, applies level settings to the initial player state
	void initLevelSettings(std::string const& lvlSettings, Player& player);

	struct MoveTrigger {
		Vec2D pos;
		float dx = 0.f;
		float dy = 0.f;
		float duration = 0.f;
		int targetGroup = 0;
		bool touchTriggered = false;
		int easing = 0;
	};
	struct ToggleTrigger {
		Vec2D pos;
		int targetGroup = 0;
		bool activateGroup = true;
		bool touchTriggered = false;
	};
	std::vector<MoveTrigger> moveTriggers;
	std::vector<ToggleTrigger> toggleTriggers;
	std::vector<std::pair<size_t, size_t>> movableIndices;
	std::unordered_map<int, bool> groupActive;
	void updateMovingObjects(int frameIndex);
	void updateGroupStates(int frameIndex);
 public:
 	/**
 	 * All player states are stored, including previous states. This way, Pathfinder
 	 * is able to seamlessly rewind when searching for solutions.
 	 */
	std::vector<Player> gameStates;

	size_t objectCount = 0;

	/// Sections are used just like real GD. See Object.hpp for more info on ObjectContainer.
	std::vector<std::vector<ObjectContainer>> sections;

	float length = 0.0;

 	static constexpr uint32_t sectionSize = 100;
 	bool debug = false;

 	Level(std::string const& lvlString);

 	/// The main update function. Every frame is associated with a press/release state.
 	Player& runFrame(bool pressed, float dt = 1/240.);

 	/// Go back to a certain frame. Used in Pathfinder.
 	void rollback(int frame);

	bool isGroupActive(class Object const& obj) const;
 	int currentFrame() const;
 	Player const& getState(int frame) const;
 	Player& latestState();
};
