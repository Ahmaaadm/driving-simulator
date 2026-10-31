#pragma once

#include <godot_cpp/core/object.hpp>

// A reference to a node that may be freed while we hold it (a car swapped out, a scene
// changing): it stores the node's instance ID and returns nullptr once the node is gone,
// instead of a dangling pointer.
template <typename T>
class NodeRef {
public:
	void set(T *p_node) { id = p_node ? p_node->get_instance_id() : godot::ObjectID(); }
	T *get() const { return godot::Object::cast_to<T>(godot::ObjectDB::get_instance(id)); }

private:
	godot::ObjectID id;
};
