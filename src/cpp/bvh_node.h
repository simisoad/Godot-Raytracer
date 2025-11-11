#pragma once
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace godot {

    class BVHNodeCPP : public RefCounted {
        GDCLASS(BVHNodeCPP, RefCounted)

    public:
        AABB aabb;
        TypedArray<BVHNodeCPP> children;
        TypedArray<Dictionary> triangles;

        bool is_leaf() const {
            return children.size() == 0;
        }

        void set_aabb(const AABB &p_aabb) { aabb = p_aabb; }
        AABB get_aabb() const { return aabb; }

        void set_children(const TypedArray<BVHNodeCPP> &p_children) { children = p_children; }
        TypedArray<BVHNodeCPP> get_children() const { return children; }

        void set_triangles(const TypedArray<Dictionary> &p_triangles) { triangles = p_triangles; }
        TypedArray<Dictionary> get_triangles() const { return triangles; }

    protected:
        static void _bind_methods();
    };

}