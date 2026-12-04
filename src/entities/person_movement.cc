#include "entities/person_movement.hpp"
#include "entities/person.hpp"
#include <box2d/box2d.h>
#include <box2d/math_functions.h>
#include <cmath>
#include "utils/math.hpp"
#include "utils/physics.hpp"

void personAnimateFalling(Person &p)
{
	BodyPart &head = p.body_parts[0];
	float speed_y = std::fabs(head.rigidbody->getVelocity().y);

	for (auto &bp : p.body_parts) {
		int dist = bp.getDistanceToBrain();
		if (dist < 2)
			continue;

		bool torso = bp.isTorso();
		bool arm = !torso && dist < 4;

		float rad = 0;
		float influence = 1;

		if (torso) {
			rad = PI;
			influence = clamp01(1.5f * speed_y);
		} else if (arm) {
			rad = speed_y < 14 ? 1.2f : (dist == 2 ? -1.5f : 1);
			influence = inverseLerp(3, 7, speed_y);
		} else {
			rad = dist == 4 ? 1.5f : -1;
			influence = clamp01(speed_y);
		}

		bp.influenceMotorSpeed(rad, influence);
	}
}
