#include "entities/person.hpp"
#include <raylib.h>
#include <raymath.h>
#include <box2d/box2d.h>
#include <string>
#include <cassert>
#include <cmath>
#include "entities/person_movement.hpp"
#include "common/types.hpp"
#include "assets.hpp"
#include "utils/math.hpp"
#include "utils/raylib.hpp"
#include "utils/physics.hpp"
#include "constants.hpp"
#include "context.hpp"
#include "physics/joint.hpp"
#include "physics/manager.hpp"
#include "components/container.hpp"
#include "effects/blood.hpp"

// squared acceleration at which loss of consciousness occurs
constexpr float loc_accel_sq = 89 * 89;
// loss of conscious rate per acceleration threshold
constexpr float accel_loc_rate = 0.11f * (1 - PERSON_CONSCIOUS_THRESHOLD);
// loss of consciousness rate when there is no heartbeat
constexpr float heart_loc_rate = 0.125f * (1 - PERSON_CONSCIOUS_THRESHOLD);
// rate at which consciousness is regained
constexpr float loc_recover_rate = 0.2f * PERSON_CONSCIOUS_THRESHOLD;
// rate of decay in bleeding rate
constexpr float bleeding_decay_rate = 1 / (4.5f * 60);
// blood volume per body part
constexpr float bodypart_blood = PERSON_BLOOD_VOLUME / 14;

/*
 * convert impact energy to health damage
 */
static float impactDamage(float energy, const BodyPart &bp)
{
	if (bp.hasBrain()) {
		float dmg = hillEquation(energy, 100, 6);
		return dmg > 0.99f ? 1 : dmg;
	}

	return energy / (2 * bp.impact_resistance);
}

/*
 * check if person should have two same body parts, i.e. one as background
 *
 * return: true if person has two same body parts
 */
static bool bodyPartIsPaired(BodyPartType t)
{
	return (int)t > (int)BodyPartType::torso_bottom;
}

/*
 * return: offset position from person to body part
 */
static Vector2 personBodyPartOffset(BodyPartType t)
{
	using enum BodyPartType;
	switch (t) {
	case head:
	        return {0, -25.5};
	case torso_top:
	        return {0, -13};
	case torso_bottom:
	        return {0, 13};
	case arm_upper:
	        return {0, -9};
	case arm_lower:
	        return {0, 5};
	case leg_upper:
	        return {0, 27};
	case leg_lower:
	        return {0, 42};
	case foot:
	        return {2, 52};
	default:
		 return {};
	}
}

/*
 * return: position for joint creation
 */
static b2Vec2 bodyPartJointPosition(const BodyPart &bp, bool top = false)
{
	b2Vec2 pos = bp.rigidbody->getPosition();
	Vector2 size = textureSize(bp.texture);
	float dy = 0.5f * size.y * PIXEL_TO_METER;
	if (!top)
		dy = -dy;
	return {
		pos.x,
		pos.y + dy
	};
}

/*
 * connect two body parts with a joint
 * @a: first body part connected to joint
 * @b: second body part connected to joint
 * @top: if true, use position at top of first body part;
 *       otherwise, use position at bottom
 */
static void bodyPartAddJoint(b2WorldId world, BodyPart &a, BodyPart &b,
			     bool top = false)
{
	b2BodyId id_a = a.rigidbody->id;
	b2BodyId id_b = b.rigidbody->id;

	b2Vec2 pos = bodyPartJointPosition(a, top);
	JointRev rev(world, id_a, id_b, pos, false);
	rev.enableSpring(true);
	rev.enableMotor(true);
	rev.setMotorSpeed(0);

	b.joint = rev;
}

/*
 * set shape filters for collision
 */
static void bodyPartSetLayers(BodyPart &bp)
{
	using enum BodyPartType;

	uint16_t cat, ex;
	switch (bp.type) {
	case head:
	case torso_top:
	case torso_middle:
	case torso_bottom:
		cat = COLLISION_CENTER;
		ex = COLLISION_ARMS | COLLISION_LEGS;
		break;
	case arm_upper:
	case arm_lower:
		cat = bp.background ? COLLISION_ARM_BG : COLLISION_ARM_FG;
		ex = bp.background ? COLLISION_ARM_FG : COLLISION_ARM_BG;
		ex |= COLLISION_CENTER;
		break;
	case leg_upper:
	case leg_lower:
	case foot:
		cat = bp.background ? COLLISION_LEG_BG : COLLISION_LEG_FG;
		ex = bp.background ? COLLISION_LEG_FG : COLLISION_LEG_BG;
		ex |= COLLISION_CENTER;
		break;
	default:
		return;
	}

	bp.rigidbody->setCollisionCategory(cat);
	bp.rigidbody->setCollisionMask(COLLISION_ALL & ~ex);
}

static float poseBodyPartHertz(PoseType p, BodyPartType bp)
{
	using enum BodyPartType;

	const PoseConfig &conf = pose_configs[(int)p];

	if (bp == torso_bottom)
		return conf.torso_bottom_frequency;
	int i = (int)bp;
	if (i < (int)arm_upper)
		return conf.base_frequency;
	else if (i < (int)leg_upper)
		return conf.arm_frequency;
	else
		return conf.leg_frequency;
}

static bool shapeIsStabbing(b2ShapeId val)
{
	b2Filter filt = b2Shape_GetFilter(val);
	return filt.categoryBits & COLLISION_STABBING;
}

static void bodyPartCheckStab(BodyPart &bp, const b2ContactHitEvent &hit)
{
	Rigidbody &rb = *bp.rigidbody;
	b2ShapeId other = getHitOtherShape(rb.shape_id, hit);
	if (!b2Shape_IsValid(other) || !shapeIsStabbing(other))
		return;

	float mass = hitReducedMass(hit);
	float energy = 0.5f * mass * hit.approachSpeed * hit.approachSpeed;
	b2Vec2 pos_local = hit.point - rb.getPosition();

	if (energy > 3) {
		bool artery = randFloat() < energy / 30;
		float bleed = artery ? bp.artery_flow_rate : 2e-4f;
		b2Vec2 dir = b2Normalize(pos_local);

		BodyPartBleedSource src = {
			.position_local = pos_local,
			.direction = dir,
			.speed = 1000.f / (4 * B2_PI) * bleed,
			.rate = bleed,
		};

		bp.bleeding += bleed;
		bp.bleeding_sources.push_back(src);
	}
}

static void bodyPartCheckHit(BodyPart &bp, Person &per,
			     const b2ContactHitEvent &hit)
{
	if (B2_ID_EQUALS(hit.shapeIdA, hit.shapeIdB))
		return;

	Rigidbody &rb = *bp.rigidbody;
	if (!B2_ID_EQUALS(hit.shapeIdA, rb.shape_id) &&
	    !B2_ID_EQUALS(hit.shapeIdB, rb.shape_id))
		return;

	float mass = hitReducedMass(hit);
	float energy = 0.5f * mass * hit.approachSpeed * hit.approachSpeed;
	float force = mass * hit.approachSpeed / PHYSICS_STEP_TIME;

	if (energy > bp.impact_resistance) {
		float dmg = impactDamage(energy, bp);

		bp.health -= dmg;
		bp.internal_bleeding += 3e-6f * energy;
	}

	if (bp.hasBrain() && energy > 22) {
		float p = inverseLerp(22, 150, energy);

		per.setConsciousness(std::fmin(1 - p, per.consciousness));
		per.brain_damaged |= randFloat() < p;
	}

	if (force > bp.break_force) {
		float f = force / (2 * bp.break_force);
		bp.stress_constraint = clamp01(bp.stress_constraint + f);
	}
}

/*
 * handle each hit event on body part, e.g. impact damage
 */
static void bodyPartCheckHitEvents(BodyPart &bp, Person &per,
				   const b2ContactEvents &events)
{
	for (int i = 0; i < events.hitCount; ++i) {
		bodyPartCheckHit(bp, per, events.hitEvents[i]);
		bodyPartCheckStab(bp, events.hitEvents[i]);
	}
}

static void bodyPartCheckConstraintForces(BodyPart &bp, Person &per)
{
	if (!bp.joint)
		return;

	float force_sq = b2LengthSquared(bp.joint.getConstraintForce());

	if (force_sq <= bp.break_force * bp.break_force)
		return;

	float force = std::sqrtf(force_sq);
	float f = (force / bp.break_force) * GetFrameTime();
	bp.stress_constraint = clamp01(bp.stress_constraint + f);
}

/*
 * handle torque damage applied to body part joints
 */
static void bodyPartCheckTorque(BodyPart &bp, Person &per)
{
	JointRev &rev = bp.joint;
	if (!rev)
		return;

	float tor = std::fabs(rev.getTorque());
	float stress = tor / bp.break_force_torque - 1;
	bp.stress_torque = clamp01(stress * GetFrameTime());
}

static void bodyPartUpdateStress(BodyPart &bp, Camera2D cam)
{
	float dt = GetFrameTime();
	bool snap = false;

	if (bp.stress_torque == 0) {
		if (isOpenUnitInterval(bp.bone_integrity)) {
			float f = bp.bone_integrity * 0.1f;
			bp.bone_integrity += f * dt;
		}
	} else {
		snap = bp.stress_torque > bp.bone_integrity && !bp.broken;
		bp.bone_integrity = clamp01(bp.bone_integrity - bp.stress_torque);
	}

	if (bp.stress_constraint == 1) {
		bp.bone_integrity = 0;
	}

	if (bp.bone_integrity == 0 && !bp.broken) {
		bp.breakBone();
	}

	if (snap) {
		Vector2 p = bodyScreenPosition(bp.rigidbody->id, cam);
		float vol = Normalize(cam.zoom, CAMERA_ZOOM_MIN, CAMERA_ZOOM_MAX);
		if (cameraIsVisible(cam, p))
			asset_manager.playSound("bone_snap.mp3", vol);
	}

	float f = bp.stress_constraint * dt;
	bp.stress_constraint = clamp01(bp.stress_constraint - f);
	bp.stress_torque = 0;
}

static void bodyPartUpdateBleeding(BodyPart &bp)
{
	if (bp.internal_bleeding == 0 && bp.bleeding == 0)
		return;

	float dt = GetFrameTime();
	float decay = bleeding_decay_rate * dt;
	float internal_prev = bp.internal_bleeding;
	float prev = bp.bleeding;

	bp.internal_bleeding -= bp.internal_bleeding * decay;
	bp.internal_bleeding = std::fmaxf(bp.internal_bleeding, 0);
	bp.bleeding -= bp.bleeding * decay;
	bp.bleeding = std::fmaxf(bp.bleeding, 0);

	/* reduce rate in bleeding sources */
	for (auto &src : bp.bleeding_sources) {
		src.rate -= src.rate * decay;
		src.rate = std::fmaxf(src.rate, 0);
	}

	if (bp.internal_bleeding < 1e-6f)
		bp.internal_bleeding = 0;
	if (bp.bleeding < 1e-6f)
		bp.bleeding = 0;

	bp.blood.volume -= 0.5f * (internal_prev + bp.internal_bleeding) * dt;
	bp.blood.volume -= 0.5f * (prev + bp.bleeding) * dt;
	bp.blood.volume = Clamp(bp.blood.volume, 0, bp.blood.volume_max);

	if (bp.blood.volumeFrac() < 0.6f && bp.health > 0)
		bp.health = 0;
}

static void personUpdateCirculation(Person &per)
{
	auto connect = [&](int a_index, int b_index) {
		BodyPart &a = per.body_parts[a_index];
		BodyPart &b = per.body_parts[b_index];
		containerUpdateEqualize(a.blood, b.blood);
	};

	// top torso to head
	connect(1, 0);
	// top torso to middle torso
	connect(1, 2);
	// middle torso to lower torso
	connect(2, 3);
	// top torso to upper arms
	connect(1, 4);
	connect(1, 5);
	// upper arm to lower arm
	connect(4, 6);
	connect(5, 7);
	// lower torso to upper leg
	connect(3, 8);
	connect(3, 9);
	// upper leg to lower leg
	connect(8, 10);
	connect(9, 11);
	// lower leg to foot
	connect(10, 12);
	connect(11, 13);
}

static void personCheckAcceleration(Person &per)
{
	BodyPart &head = per.getHead();

	if (!per.isBraindead()) {
		float acc_sq = b2LengthSquared(head.rigidbody->acceleration);

		if (acc_sq > loc_accel_sq) {
			float loc = std::sqrtf(acc_sq / loc_accel_sq);
			loc *= accel_loc_rate * GetFrameTime();

			per.setConsciousness(per.consciousness - loc);
		}
	}
}

static void personUpdateFalling(Person &per)
{
	if (!per.isConscious()) {
		if (per.is_falling) {
			per.setPose(PoseType::rest);
			per.is_falling = false;
		}
		return;
	}

	BodyPart &head = per.getHead();
	b2Vec2 head_vel = head.rigidbody->getVelocity();
	float speed_y = std::fabs(head_vel.y);

	if (speed_y < 3) {
		if (per.is_falling) {
			per.setPose(PoseType::standing);
			per.is_falling = false;
		}
		return;
	} else if (!per.is_falling) {
		for (auto &bp : per.body_parts) {
			if (bp.joint)
				bp.joint.set_max_torque(100);
		}
	}

	per.is_falling = true;

	personAnimateFalling(per);
}

static void personUpdateConsciousness(Person &per)
{
	using enum PoseType;

	const BodyPart &head = per.getHead();
	bool heart = per.hasHeartbeat();
	bool braindead = per.isBraindead();

	if (braindead && per.consciousness > 0)
		per.setConsciousness(0);

	if (!braindead && heart && per.consciousness < 1) {
		float f = loc_recover_rate * head.health * GetFrameTime();
		per.setConsciousness(per.consciousness + f);
	}

	if (!braindead && !head.blood.isFull()) {
		float frac = head.blood.volumeFrac();
		float f = 1 - inverseLerp(0.5f, 0.32f, frac);
		if (f < per.consciousness)
			per.setConsciousness(f);
	}

	if (!heart && per.consciousness > 0) {
		float f = heart_loc_rate * GetFrameTime();
		per.setConsciousness(per.consciousness - f);
	}
}

static void personUpdateHeartrate(Person &per)
{
	static const float heart_baseline = PERSON_BLOOD_VOLUME / 0.07f;

	/* set to 0 if top torso is dead */
	BodyPart &heart_bp = per.body_parts[(int)BodyPartType::torso_top];
	if (heart_bp.health <= 0) {
		per.heartrate = 0;
		return;
	}

	float rate = 0;
	for (auto &bp : per.body_parts) {
		rate += bp.blood.volume;
	}
	rate = PERSON_BLOOD_VOLUME / rate * heart_baseline;

	per.heartrate = Clamp(rate, 0, 180);
}

/*
 * process the damage of each body part
 */
static void personUpdateBodyDamage(Person &per, const GameContext &cont)
{
	using enum BodyPartType;

	const b2ContactEvents &contacts = cont.physics.contact_events;

	bool paralyze = false;
	bool heart_stopped = !per.hasHeartbeat();

	if (per.isBraindead() && !heart_stopped) {
		float f = GetFrameTime() / 15;
		per.body_parts[(int)torso_top].health -= f;
	}

	for (auto &bp : per.body_parts) {
		bodyPartCheckHitEvents(bp, per, contacts);
		bodyPartCheckConstraintForces(bp, per);
		bodyPartCheckTorque(bp, per);
		bodyPartUpdateStress(bp, cont.camera);
		bodyPartUpdateBleeding(bp);

		if (heart_stopped) {
			bp.health -= (1.f / 300) * GetFrameTime();
		}

		if (per.isBraindead())
			continue;

		if (bp.broken && bp.type == torso_top) {
			per.kill();
		}

		if (bp.type == torso_middle && bp.broken)
			paralyze = true;

		if (paralyze)
			bp.disable();
	}

	personCheckAcceleration(per);
}

static void personUpdateBloodParticles(Person &per, const PhysicsManager &phys)
{
	float dt = GetFrameTime();

	auto blood_accum = [&](BodyPartBleedSource &src, BodyPart &bp) {
		src.accumulated += src.rate * dt;
		if (src.accumulated < 0.001f)
			return;

		Rigidbody &rb = *bp.rigidbody;
		b2Rot rot = rb.getRotation();
		b2Vec2 dir = b2RotateVector(rot, src.direction);

		BloodParticle pe = {
			.point = rb.getWorldPoint(src.position_local),
			.velocity = dir * src.speed,
			.radius = PIXEL_TO_METER * 250 * src.accumulated,
		};
		src.particles.push_back(pe);
		src.accumulated = 0;
	};

	for (auto &bp : per.body_parts) {
		for (auto &src : bp.bleeding_sources) {
			for (auto &p : src.particles) {
				p.velocity += GRAVITY * dt;
				if (p.velocity.y < -6)
					p.velocity.y = -6;
				p.point += p.velocity * dt;
			}

			if (!bp.blood.isEmpty())
				blood_accum(src, bp);
		}
	}
}

void BodyPart::loadDefaults(BodyPartType t)
{
	using enum BodyPartType;

	type = t;
	tint = PERSON_TINT;
	health = 1;
	bone_integrity = 1;
	blood.volume_max = bodypart_blood;
	blood.transfer_rate = PERSON_BLOOD_VOLUME / 60;
	blood.refill();

	switch (t) {
	case head:
		impact_resistance = 80;
		break_force = 500;
		break_force_torque = 80;
		artery_flow_rate = 0.0024f;
		texture = asset_manager.getTexture("person_head.png");
		break;
	case torso_top:
	case torso_middle:
	case torso_bottom:
		impact_resistance = t == torso_top ? 250 : 300;
		break_force = t == torso_top ? 3000 : 1275;
		break_force_torque = t == torso_top ? 80 : 1000;
		artery_flow_rate = t == torso_top ? 0.011f : 0.0066f;
		texture = asset_manager.getTexture("person_body.png");
		break;
	case arm_upper:
	case arm_lower:
		impact_resistance = 500;
		break_force = 2000;
		break_force_torque = 400;
		artery_flow_rate = t == arm_upper ? 0.001f : 0.0006f;
		texture = asset_manager.getTexture("person_limb.png");
		break;
	case leg_upper:
	case leg_lower:
		impact_resistance = 500;
		break_force = t == leg_upper ? 4000 : 2500;
		break_force_torque = 400;
		artery_flow_rate = t == leg_upper ? 0.0058f : 0.001f;
		texture = asset_manager.getTexture("person_limb.png");
		break;
	case foot:
		impact_resistance = 500;
		break_force = 1861;
		break_force_torque = 200;
		artery_flow_rate = 0.0009f;
		texture = asset_manager.getTexture("person_foot.png");
		break;
	default:
		break;
	}
}

void BodyPart::disable()
{
	float hz = poseBodyPartHertz(PoseType::rest, type);
	float damp = pose_configs[(int)PoseType::rest].base_damping;

	if (joint) {
		joint.set_hertz(hz);
		joint.set_damping_ratio(damp);
		joint.setMotorSpeed(0);
	}
}

void BodyPart::breakBone()
{
	if (isTorso() && getDistanceToBrain() != 1) {
		joint.set_limits(-0.6f, 0.6f);
	} else if (joint) {
		joint.enable_limit(false);
	}

	bone_integrity = 0;
	broken = true;
}

void Person::create(GameContext &context, Vector2 pos, bool flip)
{
	using enum BodyPartType;

	b2WorldId world = context.physics.world_id;
	PhysicsManager &phys = context.physics;

	static const int body_parts_size = 14;
	body_parts.reserve(body_parts_size);

	auto fn_connect = [&](BodyPart &prev, BodyPart &curr,
			      bool top = false) {
		bodyPartAddJoint(world, prev, curr, top);
	};

	consciousness = 1;

	int size = (int)BodyPartType::_count;
	for (int i = 0; i < size; i++) {
		BodyPartType type = (BodyPartType)i;
		BodyPart bp{.type = type, .background = true};

		bp.loadDefaults(type);
		bp.flip = flip;

		Vector2 off = personBodyPartOffset(type);
		Vector2 bp_area = textureSize(bp.texture) * PIXEL_TO_METER;
		Vector2 bp_pos = pos + off;
		bp.rigidbody = phys.createRigidbody(bp_pos, bp_area,
						    PERSON_DENSITY, flip);
		Rigidbody &rb = *bp.rigidbody;

		b2Shape_SetRestitution(rb.shape_id, 0);
		b2Shape_SetFriction(rb.shape_id, 0.5f);

		b2Body_EnableSleeping(rb.id, false);
		bodyPartSetLayers(bp);

		/* connect torso with joints */
		if (i > 0 && i < 4) {
			fn_connect(body_parts[i - 1], bp, false);
		}

		body_parts.push_back(bp);

		/* add foreground body part */
		if (bodyPartIsPaired(type)) {
			BodyPart tmp = bp; // copy of current
			tmp.background = false;
			// re-initialize
			tmp.rigidbody = phys.createRigidbody(bp_pos, bp_area,
							     PERSON_DENSITY,
							     flip);
			bodyPartSetLayers(tmp);
			body_parts.push_back(tmp);
		}
	}

	/* top torso to upper arm*/
	fn_connect(body_parts[1], body_parts[4], true);
	fn_connect(body_parts[1], body_parts[5], true); // foreground
	/* upper arm to lower arm*/
	fn_connect(body_parts[4], body_parts[6]);
	fn_connect(body_parts[5], body_parts[7]); // foreground
	/* lower torso to upper leg */
	fn_connect(body_parts[3], body_parts[8]);
	fn_connect(body_parts[3], body_parts[9]); // foreground
	/* upper leg to lower leg */
	fn_connect(body_parts[8], body_parts[10]);
	fn_connect(body_parts[9], body_parts[11]); // foreground
	/* lower leg to foot */
	fn_connect(body_parts[10], body_parts[12]);
	fn_connect(body_parts[11], body_parts[13]); // foreground

	/*
	 * set and enable revolute joint limits
	 */
	auto fn_limit = [&](BodyPart &bp, float lo, float hi) {
		JointRev &rev = bp.joint;
		rev.set_limits(lo, hi);
		rev.enable_limit(true);
	};

	// neck
	fn_limit(body_parts[1], -0.8f, 0.8f);

	/* torso */
	fn_limit(body_parts[2], -0.35f, 0.35f);
	fn_limit(body_parts[3], -0.35f, 0.35f);

	/* shoulder */
	fn_limit(body_parts[4], -2.6f, 2.6f);
	fn_limit(body_parts[5], -2.6f, 2.6f);

	/* elbow */
	fn_limit(body_parts[6], -0.1f, 2);
	fn_limit(body_parts[7], -0.1f, 2);

	/* legs */
	fn_limit(body_parts[8], -0.25f, 1.5f);
	fn_limit(body_parts[9], -0.25f, 1.5f);
	fn_limit(body_parts[10], -2, 0.1f);
	fn_limit(body_parts[11], -2, 0.1f);

	/* foot */
	fn_limit(body_parts[12], -0.1f, 0.15f);
	fn_limit(body_parts[13], -0.1f, 0.15f);

	personUpdateHeartrate(*this);
	setPose(PoseType::rest);
}

void Person::destroy()
{
	for (auto &bp : body_parts) {
		bp.rigidbody->destroy();
	}
}

void Person::update(GameContext &context)
{
	if (context.physics.paused)
		return;

	if (pose == PoseType::standing && is_upright) {
		personStandUpright(*this);
	}

	personUpdateHeartrate(*this);
	personUpdateCirculation(*this);
	personUpdateFalling(*this);
	personUpdateBodyDamage(*this, context);
	personUpdateConsciousness(*this);
	personUpdateBloodParticles(*this, context.physics);
}

void Person::setPose(PoseType p)
{
	using enum BodyPartType;

	float damp = pose_configs[(int)p].base_damping;
	for (auto &bp : body_parts) {
		if (!bp.joint)
			continue;

		float hz = poseBodyPartHertz(p, bp.type);
		bp.joint.set_hertz(hz);
		bp.joint.set_damping_ratio(damp);
		bp.joint.setMotorSpeed(0);
		bp.joint.set_max_torque(0);
	}

	pose = p;
}

void Person::kill()
{
	setPose(PoseType::rest);

	body_parts[0].health = std::fmin(0, body_parts[0].health);
	consciousness = 0;
}
