#include "world.hpp"
#include <raylib.h>
#include <raymath.h>
#include "assets.hpp"
#include "toast.hpp"
#include "entities/spawnable.hpp"
#include "entities/person.hpp"
#include "utils/math.hpp"
#include "utils/display.hpp"
#include "utils/physics.hpp"
#include "utils/raylib.hpp"
#include "physics/rigidbody.hpp"
#include "context.hpp"
#include "constants.hpp"
#include "common/names.hpp"
#include "entities/knife.hpp"
#include "effects/blood.hpp"

enum class ClearType {
	all,
	living,
	corpses,
};

bool WorldItem::operator==(const Rigidbody &other) const
{
	if (const Entity *ent = std::get_if<Entity>(&item))
		return *ent->rigidbody == other;

	if (const Person *per = std::get_if<Person>(&item)) {
		/* return true if any body parts have @other rigidbody */
		for (const auto &bp : per->body_parts) {
			if (*bp.rigidbody == other)
				return true;
		}
	}

	return false;
}

static bool personIsUpright(Person &person, b2ShapeId ground)
{
	for (auto &bp : person.body_parts) {
		Rigidbody &rb = *bp.rigidbody;

		bool touching = shapeIsTouching(rb.shape_id, ground);
		if (touching && bp.type != BodyPartType::foot)
			return false;
		else if (touching)
			return true;
	}

	return false;
}

static void bodyPartDrawBleeding(const BodyPart &bp)
{
	for (auto &src : bp.bleeding_sources) {
		for (auto &p : src.particles) {
			drawBloodParticle(p);
		}
	}
}

static void worldClearItems(World &world, ClearType t)
{
	if (t == ClearType::all) {
		for (auto &it : world.items) {
			it.destroy();
		}
		world.items.clear();
		return;
	}

	auto pred = [&](WorldItem &i) {
		Person *p = i.get_if<Person>();
		if (!p)
			return false;

		if (t == ClearType::corpses && !p->isBraindead())
			return false;

		i.destroy();
		return true;
	};

	std::erase_if(world.items, pred);
}

static void personValidateBloodParticles(Person &per, World &w)
{
	/* return true if point overlaps world ground shape */
	auto ground_pred = [&](BloodParticle p) {
		return b2Shape_TestPoint(w.ground_shape, p.point);
	};

	for (auto &bp : per.body_parts) {
		for (auto &src : bp.bleeding_sources) {
			std::erase_if(src.particles, ground_pred);
		}
	}
}

static float spawnableDensity(SpawnableType t)
{
	float density = 0;
	switch (t) {
	case SpawnableType::person: density = PERSON_DENSITY; break;
	case SpawnableType::cube_metal: density = 2700; break;
	case SpawnableType::knife: density = 10; break;
	case SpawnableType::brick: density = 100; break;
	default: break;
	}
	return density;
}

static Entity createEntity(const Spawnable &sp, Vector2 pos,
			   PhysicsManager &phys, bool flip)
{
	Entity ent = {
		.texture = asset_manager.getTexture(sp.texture_name),
		.tint = sp.tint,
		.flip = flip,
	};

	Vector2 area = PIXEL_TO_METER * textureSize(ent.texture);
	float density = spawnableDensity(sp.type);

	ent.rigidbody = phys.createRigidbody(pos, area, density, flip);
	b2Body_SetBullet(ent.rigidbody->id, sp.bullet);

	if (sp.type == SpawnableType::knife)
		entityAddKnife(ent, {6.f, 2.f});

	return ent;
}

void World::initialize(b2WorldId world_id)
{
	background = asset_manager.getTexture(WORLD_BACKGROUND_CELL_NAME);
	SetTextureWrap(background, TEXTURE_WRAP_REPEAT);

	background_area = {
		0, 0,
		BACKGROUND_AREA_SIZE.x, BACKGROUND_AREA_SIZE.y
	};

	createWorldBounds(world_id);
}

void World::clearItems()
{
	worldClearItems(*this, ClearType::all);
	toast_manager.notify("cleared items");
}

void World::clearLiving()
{
	worldClearItems(*this, ClearType::living);
	toast_manager.notify("cleared living");
}

void World::clearCorpses()
{
	worldClearItems(*this, ClearType::corpses);
	toast_manager.notify("cleared corpses");
}

void World::undoSpawn()
{
	if (items.empty())
		return;

	items.back().destroy();
	items.pop_back();

	toast_manager.notify("undo spawn");
}

void World::deleteItem(Rigidbody *rb)
{
	auto pred = [&](WorldItem &it) {
		if (it != *rb)
			return false;

		it.destroy();
		return true;
	};

	std::erase_if(items, pred);
}

void World::update(GameContext &context)
{
	for (auto *p : getPeople()) {
		p->is_upright = personIsUpright(*p, ground_shape);
		p->update(context);
		personValidateBloodParticles(*p, *this);
	}
}

void World::spawnItem(GameContext &context, const Spawnable &s,
		      Vector2 position, bool flip)
{
	PhysicsManager &phys = context.physics;

	if (s.type == SpawnableType::person) {
		spawnPerson(context, position, flip);
		return;
	}

	Entity ent = createEntity(s, position, phys, flip);
	items.emplace_back(ent);

	toast_manager.notify("spawn {}", s.name);
}

void World::spawnPerson(GameContext &context, Vector2 position, bool flip)
{
	Person person{};
	person.create(context, position, flip);
	person.setPose(PoseType::standing);
	items.emplace_back(person);

	toast_manager.notify("spawn person");
}

Rigidbody *World::getBodyAt(Vector2 position)
{
	b2Vec2 vec = vecToB2(position * PIXEL_TO_METER);
	Rigidbody *result = nullptr;

	/*
	 * find body at position and set result
	 *
	 * return: true on success
	 */
	auto fn = [&](Entity &e) {
		Rigidbody &rb = *e.rigidbody;
		if (b2Body_GetShapeCount(rb.id) == 0)
			return false;

		b2ShapeId shapes[8];
		int n = b2Body_GetShapes(rb.id, shapes, 8);
		for (int i = 0; i < n; ++i) {
			if (b2Shape_TestPoint(shapes[i], vec)) {
				result = &rb;
				return true;
			}
		}
		return false;
	};

	for (auto &it : getEntities()) {
		if (fn(*it))
			return result;
	}
	return nullptr;
}

std::vector<Entity *> World::getEntities()
{
	std::vector<Entity *> result;
	for (auto &it : items) {
		if (Person *p = it.get_if<Person>()) {
			for (auto &bp : p->body_parts) {
				result.push_back(&bp);
			}
		}
		if (Entity *ent = it.get_if<Entity>())
			result.push_back(ent);
	}
	return result;
}

std::vector<Person *> World::getPeople()
{
	std::vector<Person *> result;
	for (auto &it : items) {
		Person *p = it.get_if<Person>();
		if (p)
			result.push_back(p);
	}
	return result;
}

int World::getRigidbodyItemId(Rigidbody *rb)
{
	for (auto &it : items) {
		if (it == *rb)
			return it.id;
	}

	return -1;
}

void World::drawForeground() const
{
	auto fn = [&](const Entity &e) {
		const Rigidbody &rb = *e.rigidbody;

		float rot = -bodyAngle(rb.id) * RAD2DEG;
		Vector2 pos = b2ToVec(rb.getPosition() * METER_TO_PIXEL);
		drawTextureCenter(e.texture, pos, rot,
				  e.flip, e.tint);
	};

	for (const auto &it : items) {
		if (const Person *p = it.get_if<Person>()) {
			for (const auto &bp : p->body_parts) {
				fn(bp);
				bodyPartDrawBleeding(bp);
			}
			continue;
		}
		fn(*it.get_if<Entity>());
	}
}

void World::drawBackground() const
{
	Rectangle src{
		0.f, 0.f,
		background_area.width,
		background_area.height
	};

	DrawTexturePro(background, src, background_area, Vector2Zeros, 0, WHITE);
}

void World::createWorldBounds(b2WorldId world_id)
{
	const static float thickness = 100;
	float x = background_area.x * PIXEL_TO_METER;
	float y = background_area.y * PIXEL_TO_METER;
	float width = background_area.width * PIXEL_TO_METER;
	float height = background_area.height * PIXEL_TO_METER;

	auto fn_wall = [&](b2Vec2 p, float thick_x, float thick_y) {
		b2BodyDef bdef = b2DefaultBodyDef();
		bdef.type = b2_staticBody;
		bdef.position = p;

		b2BodyId bid = b2CreateBody(world_id, &bdef);
		b2Polygon box = b2MakeBox(0.5f * thick_x, 0.5f * thick_y);
		b2ShapeDef shape = b2DefaultShapeDef();
		shape.filter.categoryBits = COLLISION_ALL;
		shape.material.friction = 0.5f;
		shape.material.restitution = 0;
		shape.enableContactEvents = true;
		shape.enableHitEvents = true;
		b2ShapeId shape_id = b2CreatePolygonShape(bid, &shape, &box);

		return shape_id;
	};

	b2Vec2 points[4] = {
		{x + width * 0.5f, y + thickness * 0.5f},          // top
		{x + width * 0.5f, y - height - thickness * 0.5f}, // bottom
		{x + width + thickness * 0.5f, y - height * 0.5f}, // right
		{x - thickness * 0.5f, y - height * 0.5f}          // left
	};

	fn_wall(points[0], width, thickness);
	ground_shape = fn_wall(points[1], width, thickness);
	fn_wall(points[2], thickness, width);
	fn_wall(points[3], thickness, width);
}
