// src/cpp/scene_data_holder.h
#ifndef SCENE_DATA_HOLDER_H
#define SCENE_DATA_HOLDER_H

#include "scene_data.h"
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <vector>

namespace godot {

    class SceneDataHolder : public RefCounted {
        GDCLASS(SceneDataHolder, RefCounted);

    private:
        std::vector<CppTriangle> triangles;
        TypedArray<Resource> materials; // Korrekter Template-Parameter

    protected:
        static void _bind_methods();

    public:
        SceneDataHolder();
        ~SceneDataHolder();

        void build_data(
            const TypedArray<Dictionary>& p_triangle_dicts,
            const TypedArray<Resource>& p_materials // Tippfehler behoben
        );

        int get_triangle_count() const;
        Dictionary get_triangle_data(int index) const;

        const std::vector<CppTriangle>& get_triangles() const { return triangles; }
        const TypedArray<Resource>& get_materials() const { return materials; }
    };

} // namespace godot

#endif // SCENE_DATA_HOLDER_H