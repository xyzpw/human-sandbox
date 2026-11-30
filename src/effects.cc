#include "effects.hpp"
#include <raylib.h>
#include <raymath.h>
#include <box2d/box2d.h>
#include "effects/camera.hpp"
#include "context.hpp"
#include "utils/physics.hpp"
#include "utils/raylib.hpp"

/*
 * return: amplitude for camera shaker
 */
static float hitEventCameraShakeAmp(const b2ContactHitEvent &hit)
{
	b2BodyType type_a = shapeBodyType(hit.shapeIdA);
	b2BodyType type_b = shapeBodyType(hit.shapeIdB);
	if (type_a == type_b)
		return 0;

	float mass = type_b == b2_staticBody
		? b2Body_GetMass(b2Shape_GetBody(hit.shapeIdA))
		: b2Body_GetMass(b2Shape_GetBody(hit.shapeIdB));

	float ret = 0.04f * mass * hit.approachSpeed;
	if (ret < 5)
		return 0;

	return Clamp(ret, 5, 10);
}

void effectsProcessCollision(GameContext &context)
{
	Camera2D &cam = context.camera;
	CameraShaker &shaker = context.camera_shaker;
	const b2ContactEvents &contacts = context.physics.contact_events;

	float amp = 0;
	for (int i = 0; i < contacts.hitCount; i++) {
		if (shaker.active || cam.zoom < 1)
			break;

		const b2ContactHitEvent &hit = contacts.hitEvents[i];
		if (B2_ID_EQUALS(hit.shapeIdA, hit.shapeIdB))
			continue;

		Vector2 pos_screen = vecScreenPosition(hit.point, cam);
		bool visible = cameraIsVisible(cam, pos_screen);

		if (visible) {
			float f = hitEventCameraShakeAmp(hit);
			if (f > amp)
				amp = f;
		}
	}

	if (amp > 0)
		shaker.initialize(cam.offset, 0.05f, 10, amp);
}
