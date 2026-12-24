#include <sstream>
#include <cmath>
#include <algorithm>
#include <iomanip>
#include <Level.hpp>

void Level::initLevelSettings(std::string const& lvlSettings, Player& player) {
	std::unordered_map<std::string, std::string> obj;

	std::stringstream ss2(lvlSettings);
	std::string k, v;
	while (std::getline(ss2, k, ',')) {
		std::getline(ss2, v, ',');
		obj[k] = v;
	}

	// Helper to make a default value for nonexistant keys
	auto get_or = [&obj](std::string const& key, std::string const& def) {
		if (auto it = obj.find(key); it != obj.end())
			return it->second.c_str();
		return def.c_str();
	};

	player.speed = atoi(get_or("kA4", "0"));

	// Robtop stores 1x speed as 0 and slow speed as 1. Very silly
	if (player.speed == 0)
		player.speed = 1;
	else if (player.speed == 1)
		player.speed = 0;

	if ((player.small = atoi(get_or("kA3", "0"))))
		player.size = player.size * 0.6;

	player.upsideDown = atoi(get_or("kA11", "0"));
	player.vehicle = Vehicle::from(static_cast<VehicleType>(atoi(get_or("kA2", "0"))));

	player.floor = 0;
	player.ceiling = player.vehicle.bounds;
}

Level::Level(std::string const& lvlString) {
	// Split by ';' to parse level string
	std::stringstream ss(lvlString);
	std::string objstr;
	bool first = true;

	// First player state
	auto player = Player();

	while (std::getline(ss, objstr, ';')) {
		// First entry is level settings object
		if (first) {
			initLevelSettings(objstr, player);
			first = false;
			continue;
		}

		std::unordered_map<int, std::string> obj;

		std::stringstream ss2(objstr);
		std::string k, v;
		while (std::getline(ss2, k, ',')) {
			std::getline(ss2, v, ',');
			if (atoi(k.c_str()) > 0)
				obj[atoi(k.c_str())] = v;
		}

		if (obj[1] == "31") {
			initLevelSettings(objstr, player);
			player.pos.x = stod_def(obj[2], 0);
			player.pos.y = stod_def(obj[3], 0);
		}

		if (obj[1] == "901") {
			MoveTrigger t;
			t.pos = { stod_def(obj[2], 0.f), stod_def(obj[3], 0.f) };
			t.dx = stod_def(obj[28], 0.f);
			t.dy = stod_def(obj[29], 0.f);
			t.duration = stod_def(obj[10], 0.f);
			t.targetGroup = atoi(obj[51].c_str());
			t.touchTriggered = obj[11] == "1";
			t.easing = atoi(obj[30].c_str());
			if (t.targetGroup > 0 && (t.dx != 0.f || t.dy != 0.f)) moveTriggers.push_back(t);
			continue;
		}
		if (obj[1] == "1049") {
			ToggleTrigger t;
			t.pos = { stod_def(obj[2], 0.f), stod_def(obj[3], 0.f) };
			t.targetGroup = atoi(obj[51].c_str());
			t.activateGroup = obj[56].empty() || obj[56] != "0";
			t.touchTriggered = obj[11] == "1";
			if (t.targetGroup > 0) toggleTriggers.push_back(t);
			continue;
		}

		if (auto ob_o = Object::create(std::move(obj))) {
			auto ob = ob_o.value();

			// Unique ID
			ob->id = objectCount++;

			// Sections are divided by x position in increments of 100
			size_t sectionPos = std::max(.0f, ob->pos.x / sectionSize);
			if (sectionPos >= sections.size())
				sections.resize(sectionPos + 1);
			sections[sectionPos].push_back(ob);

			if (ob->pos.x > length)
				length = ob->pos.x + 100;
		}
	}

	// Collect movable objects by section/index (copy-safe, no dangling pointers).
	for (size_t si = 0; si < sections.size(); ++si) {
		for (size_t oi = 0; oi < sections[si].size(); ++oi) {
			if (sections[si][oi]->groupCount > 0) movableIndices.push_back({si, oi});
		}
	}

	player.level = this;
	gameStates.push_back(player);
}

void Level::updateMovingObjects(int frameIndex) {
	if (movableIndices.empty()) return;
	for (auto [si, oi] : movableIndices) {
		auto& oc = sections[si][oi];
		(oc)->pos = (oc)->basePos;
	}
	if (moveTriggers.empty()) return;
	struct ActiveTrig { int idx; int start; float scale; };
	std::vector<ActiveTrig> active;
	for (int ti = 0; ti < static_cast<int>(moveTriggers.size()); ++ti) {
		auto const& t = moveTriggers[ti];
		int first = -1;
		// Activation frame can only move forward while the timeline grows; scan history.
		for (int i = static_cast<int>(gameStates.size()) - 1; i >= 1; --i) {
			auto const& st = gameStates[i];
			bool xReached = st.pos.x >= t.pos.x - 15.f;
			bool yReached = !t.touchTriggered || std::abs(st.pos.y - t.pos.y) <= 45.f;
			if (!(xReached && yReached)) break;
			first = i;
		}
		if (first < 0) continue;
		double durationFrames = static_cast<double>(t.duration) * 240.0;
		double progress = durationFrames <= 0.0 ? 1.0 : (static_cast<double>(frameIndex - first)) / durationFrames;
		progress = std::clamp(progress, 0.0, 1.0);
		if (t.easing >= 1 && t.easing <= 3) {
			if (t.easing == 1) progress = progress * progress;
			else if (t.easing == 2) progress = 1.0 - (1.0 - progress) * (1.0 - progress);
			else progress = progress * progress * (3.0 - 2.0 * progress);
		}
		active.push_back({ti, first, static_cast<float>(progress)});
	}
	if (active.empty()) return;
	for (auto [si, oi] : movableIndices) {
		auto& oc = sections[si][oi];
		Vec2D total{0.f, 0.f};
		for (auto const& a : active) {
			auto const& t = moveTriggers[a.idx];
			bool match = false;
			for (uint8_t gi = 0; gi < (oc)->groupCount; ++gi)
				if ((oc)->groups[gi] == t.targetGroup) { match = true; break; }
			if (!match) continue;
			total.x += t.dx * a.scale;
			total.y += t.dy * a.scale;
		}
		(oc)->offset = total;
		(oc)->pos = (oc)->basePos + total;
	}
}

void Level::updateGroupStates(int frameIndex) {
	groupActive.clear();
	if (toggleTriggers.empty()) return;
	struct Activated { int first; int target; bool activate; };
	std::vector<Activated> active;
	for (auto const& t : toggleTriggers) {
		int first = -1;
		for (int i = static_cast<int>(gameStates.size()) - 1; i >= 1; --i) {
			auto const& st = gameStates[i];
			bool xReached = st.pos.x >= t.pos.x - 15.f;
			bool yReached = !t.touchTriggered || std::abs(st.pos.y - t.pos.y) <= 45.f;
			if (!(xReached && yReached)) break;
			first = i;
		}
		if (first >= 1 && first <= frameIndex) active.push_back({first, t.targetGroup, t.activateGroup});
	}
	std::stable_sort(active.begin(), active.end(), [](Activated const& a, Activated const& b) {
		return a.first < b.first;
	});
	for (auto const& a : active) groupActive[a.target] = a.activate;
}

bool Level::isGroupActive(Object const& obj) const {
	if (obj.groupCount == 0) return true;
	if (groupActive.empty()) return true;
	for (uint8_t i = 0; i < obj.groupCount; ++i) {
		auto it = groupActive.find(obj.groups[i]);
		if (it == groupActive.end() || it->second) return true;
	}
	return false;
}

Player& Level::runFrame(bool pressed, float dt) {
	Player p = gameStates.back();

	// Can't play if you're dead
	if (p.dead)
		return gameStates.back();

	p.dt = dt;
	p.preCollision(pressed);
	if (sections.empty()) {
		if (!p.dead) p.postCollision();
		gameStates.push_back(p);
		return gameStates.back();
	}
	updateMovingObjects(static_cast<int>(gameStates.size()));
	updateGroupStates(static_cast<int>(gameStates.size()));

	// Objects from previous, current, and next section are all collision tested
	size_t sectionIdx = std::min(std::max(0, (int)(p.pos.x / sectionSize)), (int)sections.size() - 1);
	auto prevSection = &sections[sectionIdx == 0 ? 0 : sectionIdx - 1];
	auto currSection = &sections[sectionIdx];
	auto nextSection = &sections[sectionIdx + 1 >= sections.size() ? sections.size() - 1 : sectionIdx + 1];

	// If at start or end of level, previous/next section is invalid so don't use it
	std::vector<ObjectContainer>* sections[3] = { prevSection, nullptr, nullptr };
	if (currSection != prevSection)
		sections[1] = currSection;
	if (nextSection != currSection)
		sections[2] = nextSection;

	// Blocks are hazards processed separately
	std::vector<ObjectContainer> blocks;
	std::vector<ObjectContainer> hazards;
	blocks.reserve(100);
	hazards.reserve(100);

	size_t numCollisions = 0;

	for (auto section : sections) {
		if (section == nullptr) continue;
		for (auto& o : *section) {
			if (p.dead) break;
			if (o->prio == 1)
				blocks.push_back(o);
			else if (o->prio == 2)
				hazards.push_back(o);
			else if (o->touching(p)) {
				++numCollisions;
				o->collide(p);
			}
		}
	}

	// Blocks are processed in descending order
	for (int i = blocks.size() - 1; i >= 0; --i) {
		if (p.dead) break;
		auto& b = blocks[i];
		if (b->touching(p)) {
			++numCollisions;
			b->collide(p);
		}
	}

	for (auto& h : hazards) {
		if (p.dead) break;
		if (h->touching(p)) {
			++numCollisions;
			h->collide(p);
			
		}
	}

	if (!p.dead)
		p.postCollision();

	if (debug) {
		std::cout << "Frame " << gameStates.size() << std::fixed << std::setprecision(8)
				  << " X " << p.pos.x << " Y " << p.pos.y - 15 << " Vel " << p.velocity
				  << " Accel " << p.acceleration << " Rot " << p.rotation << " Coll " << numCollisions
 				  << std::endl;

		if (p.button != gameStates.back().button) {
			std::cout << "Input X " << p.pos.x << " Y " << p.pos.y - 15 << std::endl;
		}
	}

	gameStates.push_back(p);
	return gameStates.back();
}


void Level::rollback(int frame) {
	gameStates.resize(frame > 0 ? frame : 1);
}

int Level::currentFrame() const {
	return gameStates.size();
}

Player const& Level::getState(int frame) const {
	if (frame == 0)
		return gameStates[0];
	if (gameStates.size() < frame)
		return gameStates.back();
	return gameStates[frame - 1];
}

Player& Level::latestState() {
	return gameStates.back();
}
