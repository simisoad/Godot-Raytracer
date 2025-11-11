#include "bvh_node.h"

namespace godot {

    void BVHNodeCPP::_bind_methods() {
        ClassDB::bind_method(D_METHOD("set_aabb", "aabb"), &BVHNodeCPP::set_aabb);
        ClassDB::bind_method(D_METHOD("get_aabb"), &BVHNodeCPP::get_aabb);
        ClassDB::bind_method(D_METHOD("set_children", "children"), &BVHNodeCPP::set_children);
        ClassDB::bind_method(D_METHOD("get_children"), &BVHNodeCPP::get_children);
        ClassDB::bind_method(D_METHOD("set_triangles", "triangles"), &BVHNodeCPP::set_triangles);
        ClassDB::bind_method(D_METHOD("get_triangles"), &BVHNodeCPP::get_triangles);
        ClassDB::bind_method(D_METHOD("is_leaf"), &BVHNodeCPP::is_leaf);

        ADD_PROPERTY(PropertyInfo(Variant::AABB, "aabb"), "set_aabb", "get_aabb");
        ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "children"), "set_children", "get_children");
        ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "triangles"), "set_triangles", "get_triangles");
    }

}