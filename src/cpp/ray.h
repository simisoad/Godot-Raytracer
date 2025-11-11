// ray.h
#pragma once
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include "bvh_node.h"

namespace godot {

    class RayCPP : public RefCounted {
        GDCLASS(RayCPP, RefCounted)

        Vector3 origin;
        Vector3 direction;

    public:
        RayCPP() {}
        RayCPP(Vector3 o, Vector3 d) : origin(o), direction(d.normalized()) {}

        Dictionary intersect_bvh(const Ref<BVHNodeCPP>& root);

        void set_origin(const Vector3& o) { origin = o; }
        Vector3 get_origin() const { return origin; }

        void set_direction(const Vector3& d) { direction = d.normalized(); }
        Vector3 get_direction() const { return direction; }

    protected:
        static void _bind_methods() {
            ClassDB::bind_method(D_METHOD("intersect_bvh", "root"), &RayCPP::intersect_bvh);
            ClassDB::bind_method(D_METHOD("set_origin", "origin"), &RayCPP::set_origin);
            ClassDB::bind_method(D_METHOD("get_origin"), &RayCPP::get_origin);
            ClassDB::bind_method(D_METHOD("set_direction", "direction"), &RayCPP::set_direction);
            ClassDB::bind_method(D_METHOD("get_direction"), &RayCPP::get_direction);

            ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "origin"), "set_origin", "get_origin");
            ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "direction"), "set_direction", "get_direction");
        }
    };

}