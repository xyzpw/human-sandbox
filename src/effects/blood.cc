#include "effects/blood.hpp"
#include <raylib.h>
#include <raymath.h>
#include "constants.hpp"
#include "utils/math.hpp"

constexpr Color blood_color = {165, 0, 0, 255};

void drawBloodParticle(const BloodParticle &p)
{
	Vector2 pos = METER_TO_PIXEL * b2ToVec(p.point);
	float radius = METER_TO_PIXEL * p.radius;

	DrawCircleV(pos, radius, blood_color);
}
