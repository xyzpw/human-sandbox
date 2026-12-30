#pragma once

#include <box2d/box2d.h>

struct BloodParticle {
	b2Vec2 point;
	b2Vec2 velocity;
	float radius;
};

void drawBloodParticle(const BloodParticle &p);
