#include <Hazard.hpp>
#include <Player.hpp>
#include <cmath>

Hazard::Hazard(Vec2D size, std::unordered_map<int, std::string>&& fields) : Object(size, std::move(fields)) {
	// Hazards are processed last, after everything else
	prio = 2;
}

bool Sawblade::touching(Player const& p) const {
	// Closest point on the player's solid AABB to the saw center.
	float cx = std::clamp(pos.x, p.getLeft(), p.getRight());
	float cy = std::clamp(pos.y, p.getBottom(), p.getTop());
	float dx = cx - pos.x;
	float dy = cy - pos.y;
	float radius = size.x * 0.5f;
	return dx * dx + dy * dy <= radius * radius;
}

void Hazard::collide(Player& p) const {
	p.dead = true;
}
