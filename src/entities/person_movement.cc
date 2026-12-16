#include "entities/person_movement.hpp"
#include "entities/person.hpp"
#include <box2d/box2d.h>
#include <box2d/math_functions.h>
#include <cmath>
#include "utils/math.hpp"
#include "utils/physics.hpp"

static float personStandingPointX(Person &per)
{
	const BodyPart *a = per.getBodyPart(BodyPartType::foot, true);
	const BodyPart *b = per.getBodyPart(BodyPartType::foot, false);

	float x = a->rigidbody->getPosition().x;
	x += b->rigidbody->getPosition().x;
	x *= 0.5f;
	return x;
}

static b2Vec2 personCenterOfMass(Person &per)
{
	std::vector<b2BodyId> vec;
	vec.reserve(per.body_parts.size());

	for (auto &bp : per.body_parts) {
		vec.push_back(bp.rigidbody->id);
	}

	return centerOfMass(vec);
}

void personStandUpright(Person &person)
{
	using enum BodyPartType;

	b2Vec2 center = personCenterOfMass(person);
	float root_x = personStandingPointX(person);

	float root_offset_x = root_x - center.x;
	if (std::fabsf(root_offset_x) > 0.5f)
		return;

	for (auto &bp : person.body_parts) {
		BodyPartType type = bp.type;
		if (type == head || type == arm_upper ||
		    type == arm_lower || type == foot)
			continue;

		if (bp.health <= 0 || bp.broken)
			continue;

		Rigidbody &rb = *bp.rigidbody;

		float angle = 0 - bodyAngle(rb.id);
		float ang_vel = b2Body_GetAngularVelocity(rb.id);

		const float kp = 110;
		const float kd = 14;

		float tor = kp * angle - kd * ang_vel;
		b2Body_ApplyTorque(rb.id, tor, true);
	}
}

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
