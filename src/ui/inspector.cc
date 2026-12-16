#include "ui/inspector.hpp"
#include <raylib.h>
#include <string>
#include <sstream>
#include "physics/rigidbody.hpp"
#include "entities/person.hpp"
#include "world.hpp"

struct InspectorWorldItem {
	Rigidbody *rigidbody = nullptr;
	Person *person = nullptr;
	BodyPart *body_part = nullptr;
	bool success = false;
};

static InspectorWorldItem inspectorFindItem(const Inspector &inspector,
					    World &world,
					    int item_id)
{
	InspectorWorldItem ret;

	for (auto &it : world.items) {
		if (it.id != item_id)
			continue;

		if (Entity *ent = it.get_if<Entity>()) {
			ret.rigidbody = ent->rigidbody;
			ret.success = true;
			break;
		}

		Person *p = it.get_if<Person>();
		if (!p)
			break;

		ret.person = p;
		ret.body_part = &p->body_parts[inspector.body_part_index];
		ret.rigidbody = ret.body_part->rigidbody;
		ret.success = true;
		break;
	}

	return ret;
}

static int rigidbodyBodyPartIndex(Rigidbody *rb, World &world)
{
	for (auto &per : world.getPeople()) {
		int n = per->body_parts.size();
		for (int i = 0; i < n; ++i) {
			Rigidbody *tmp = per->body_parts[i].rigidbody;
			if (tmp == rb)
				return i;
		}
	}

	return -1;
}

void Inspector::inspect(World &world, Rigidbody *rb)
{
	target_id = world.getRigidbodyItemId(rb);
	body_part_index = rigidbodyBodyPartIndex(rb, world);

	float width = 300, height = 500;
	window = {
		GetScreenWidth() - width * 1.25f,
		10,
		width, height
	};

	update_timer = 0;
	is_open = true;
}

void Inspector::close()
{
	is_open = false;
}

void Inspector::update(World &world)
{
	if (!is_open)
		return;

	update_timer -= GetFrameTime();
	if (update_timer > 0)
		return;

	stream.str("");
	stream.clear();

	InspectorWorldItem item = inspectorFindItem(*this, world, target_id);
	if (!item.success) {
		close();
		return;
	}

	if (item.person) {
		Person *per = item.person;
		float consciousness = per->consciousness * 100;

		float blood = 0;
		for (auto &bp : per->body_parts) {
			blood += bp.blood_volume;
		}

		stream << TextFormat("\nheartrate: %.0f", per->heartrate);
		stream << TextFormat("\nconsciousness: %.0f%%", consciousness);
		stream << TextFormat("\ntotal blood: %.1f L", blood);
	}
	if (item.body_part) {
		BodyPart *bp = item.body_part;

		stream << TextFormat("\nhealth: %.2f", bp->health);
	}

	update_timer = 0.1f;
}

void Inspector::draw() const
{
	static const int fontsize = 20;
	static const Color text_color = {204, 204, 204, 255};

	DrawRectangleRec(window, color);

	std::string s = stream.str();
	int x = window.x + 0.25f * fontsize;
	int y = window.y;
	DrawText(s.c_str(), x, y, fontsize, text_color);
}
