#include "entities/knife.hpp"
#include <raylib.h>
#include <box2d/box2d.h>
#include "constants.hpp"
#include "common/types.hpp"
#include "utils/raylib.hpp"
#include "utils/physics.hpp"
#include "physics/rigidbody.hpp"

void entityAddKnife(Entity &ent, Vector2 blade_size)
{
	Rigidbody &rb = *ent.rigidbody;
	b2Rot rot = rb.getRotation();
	Vector2 size = textureSize(ent.texture);
	b2Vec2 area = {PIXEL_TO_METER * size.x, PIXEL_TO_METER * size.y};
	b2Vec2 handle_area = {PIXEL_TO_METER * (size.x - blade_size.x),
			      PIXEL_TO_METER * size.y};
	b2Vec2 blade_area = {PIXEL_TO_METER * blade_size.x,
			     PIXEL_TO_METER * blade_size.y};
	b2Vec2 handle_offset = {-0.5f * (area.x - handle_area.x), 0};
	b2Vec2 blade_offset = {0.5f * (area.x - blade_area.x), 0};

	b2Polygon handle_poly = vecMakeOffsetBox(handle_area,
						 handle_offset, rot);
	b2Shape_SetPolygon(rb.shape_id, &handle_poly);

	b2Polygon blade_poly = vecMakeOffsetBox(blade_area,
						blade_offset, rot);
	b2ShapeDef blade_def = rb.shape_def;
	blade_def.filter.categoryBits |= COLLISION_STABBING;
	b2CreatePolygonShape(rb.id, &blade_def, &blade_poly);

	b2Body_UpdateMassFromShapes(rb.id);
	b2Body_SetSafetyFactor(rb.id, 0.01f);
}
