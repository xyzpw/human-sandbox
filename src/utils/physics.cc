#include "utils/physics.hpp"
#include "utils/math.hpp"
#include <box2d/box2d.h>
#include <vector>

float bodyAngle(b2BodyId body)
{
	b2Rot r = b2Body_GetRotation(body);
	return std::atan2f(r.s, r.c);
}

float shapeMass(b2ShapeId id)
{
	return b2Body_GetMass(b2Shape_GetBody(id));
}

float hitReducedMass(const b2ContactHitEvent &event)
{
	float m1 = shapeMass(event.shapeIdA);
	float m2 = shapeMass(event.shapeIdB);

	if (shapeBodyType(event.shapeIdA) != b2_dynamicBody)
		return m2;
	if (shapeBodyType(event.shapeIdB) != b2_dynamicBody)
		return m1;

	return m1 * m2 / (m1 + m2);
}

b2BodyType shapeBodyType(b2ShapeId s)
{
	return b2Body_GetType(b2Shape_GetBody(s));
}

bool shapeIsTouching(b2ShapeId a, b2ShapeId b)
{
	int capacity = b2Shape_GetContactCapacity(a);
	std::vector<b2ContactData> data(capacity);
	int count = b2Shape_GetContactData(a, data.data(), capacity);

	for (int i = 0; i < count; ++i) {
		b2ContactData contact = data[i];

		if (B2_ID_EQUALS(contact.shapeIdA, b) ||
		    B2_ID_EQUALS(contact.shapeIdB, b))
			return true;
	}

	return false;
}

b2Vec2 centerOfMass(const std::vector<b2BodyId> &bodies)
{
	b2Vec2 ret = {};
	float mass = 0;

	for (const auto &id : bodies) {
		b2Vec2 pos = b2Body_GetPosition(id);
		float m = b2Body_GetMass(id);

		mass += m;
		ret = ret + pos * m;
	}

	ret = ret / mass;
	return ret;
}
