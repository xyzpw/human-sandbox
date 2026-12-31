#pragma once

#include <vector>
#include <raylib.h>
#include <raymath.h>
#include <box2d/box2d.h>
#include "entity.hpp"
#include "common/types.hpp"
#include "physics/joint.hpp"
#include "components/container.hpp"
#include "effects/blood.hpp"

struct GameContext;

constexpr Color PERSON_TINT = {190, 190, 190, 255};
constexpr float PERSON_DENSITY = 70.f / 0.4876f;
constexpr float PERSON_CONSCIOUS_THRESHOLD = 0.5f;
constexpr float	PERSON_BLOOD_VOLUME = 5.6f;

struct PoseConfig {
	float base_frequency;
	float arm_frequency;
	float torso_bottom_frequency;
	float leg_frequency;
	float base_damping;
};

constexpr PoseConfig pose_configs[(int)PoseType::_count] = {
	(PoseConfig){
		.base_frequency = 0.23,
		.arm_frequency = 0.2,
		.torso_bottom_frequency = 1,
		.leg_frequency = 0.6,
		.base_damping = 0.85,
	},
	(PoseConfig){
		.base_frequency = 6,
		.arm_frequency = 7,
		.torso_bottom_frequency = 7,
		.leg_frequency = 10,
		.base_damping = 0.97,
	},
};

struct BodyPartBleedSource {
	b2Vec2 position_local;
	b2Vec2 direction;
	float speed = 0;
	float rate;
	std::vector<BloodParticle> particles;
	float accumulated = 0;
};

struct BodyPart : Entity {
	BodyPartType type;
	JointRev joint;
	bool background;

	float impact_resistance;
	// force required to break bone
	float break_force;
	// torque required to break bone
	float break_force_torque;
	float artery_flow_rate = 0;

	float health;
	Container blood;
	float internal_bleeding = 0;
	float bleeding = 0;
	float bone_integrity;
	float stress_torque;
	float stress_constraint;
	std::vector<BodyPartBleedSource> bleeding_sources;

	bool broken = false;

	/*
	 * load default data, e.g. constants
	 */
	void loadDefaults(BodyPartType t);

	/*
	 * influence motor speed in joints
	 * @val: motor speed
	 * @influence: normalized influence
	 */
	void influenceMotorSpeed(float val, float influence)
	{
		if (!joint)
			return;

		float cur = joint.getMotorSpeed();
		float next = Lerp(cur, val, influence);
		joint.setMotorSpeed(next);
	}

	void disable();
	void breakBone();

	float healthLowest() const
	{
		return health < bone_integrity ? health : bone_integrity;
	}

	bool hasHeart() const { return type == BodyPartType::torso_top; }
	bool hasBrain() const { return type == BodyPartType::head; }
	bool isTorso() const
	{
		int i = (int)type;
		return i > 0 && i <= (int)BodyPartType::torso_bottom;
	}

	int getDistanceToBrain() const
	{
		int tp = (int)type;
		if (tp <= (int)BodyPartType::torso_bottom)
			return tp;

		return tp - 2;
	}
};

struct Person {
	std::vector<BodyPart> body_parts;

	PoseType pose;

	bool brain_damaged = false;
	float consciousness;
	float heartrate;

	bool is_falling = false;
	bool is_upright = false;

	void create(GameContext &context, Vector2 pos, bool flip = false);
	void destroy();

	void update(GameContext &context);

	void setPose(PoseType t);

	void kill();

	bool hasHeartbeat() const { return heartrate > 0; }
	bool isBraindead() const { return body_parts[0].health <= 0; }
	bool isConscious() const
	{
		return consciousness >= PERSON_CONSCIOUS_THRESHOLD;
	}
	/*
	 * set consciousness
	 *
	 * note: consciousness will be clamped between 0 and 1
	 */
	void setConsciousness(float f)
	{
		bool con_prev = isConscious();
		consciousness = Clamp(f, 0, 1);
		bool con_after = isConscious();

		if (con_prev && !con_after)
			setPose(PoseType::rest);
		else if (!con_prev && con_after)
			setPose(PoseType::standing);
	}

	BodyPart *getBodyPart(BodyPartType t, bool background)
	{
		for (auto &p : body_parts) {
			if (p.type == t && p.background == background)
				return &p;
		}
		return nullptr;
	}
	BodyPart &getHead() { return body_parts[0]; }
};
