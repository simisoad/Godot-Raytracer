#include "scene_data_holder.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/classes/resource.hpp>

using namespace godot;

// Implementierung von CppTriangle::from_godot_dict
CppTriangle CppTriangle::from_godot_dict(const Dictionary &dict) {
    CppTriangle tri;
    // Hole Daten sicher aus Dictionary (mit Fallbacks)
    tri.v0 = dict.get("v0", Vector3());
    tri.v1 = dict.get("v1", Vector3());
    tri.v2 = dict.get("v2", Vector3());
    tri.n0 = dict.get("n0", Vector3(0,1,0));
    tri.n1 = dict.get("n1", Vector3(0,1,0));
    tri.n2 = dict.get("n2", Vector3(0,1,0));
    tri.face_normal = dict.get("face_normal", Vector3(0,1,0));
    tri.uv0 = dict.get("uv0", Vector2());
    tri.uv1 = dict.get("uv1", Vector2());
    tri.uv2 = dict.get("uv2", Vector2());
    tri.t0 = dict.get("t0", Vector3(1,0,0));
    tri.t1 = dict.get("t1", Vector3(1,0,0));
    tri.t2 = dict.get("t2", Vector3(1,0,0));
    tri.t_sign0 = dict.get("t_sign0", 1.0);
    tri.t_sign1 = dict.get("t_sign1", 1.0);
    tri.t_sign2 = dict.get("t_sign2", 1.0);
    tri.material_index = dict.get("material_index", -1);

    // Berechne AABB und Centroid
    tri.calculate_aabb_and_centroid();
    return tri;
}

// SceneDataHolder-Implementierung
SceneDataHolder::SceneDataHolder() {}
SceneDataHolder::~SceneDataHolder() {}

void SceneDataHolder::_bind_methods() {
    ClassDB::bind_method(D_METHOD("build_data", "triangle_dicts", "materials"), &SceneDataHolder::build_data);
    ClassDB::bind_method(D_METHOD("get_triangle_count"), &SceneDataHolder::get_triangle_count);
    ClassDB::bind_method(D_METHOD("get_triangle_data", "index"), &SceneDataHolder::get_triangle_data);
}

void SceneDataHolder::build_data(
    const TypedArray<Dictionary>& p_triangle_dicts,
    const TypedArray<Resource>& p_materials // Signatur konsistent mit .h
) {
    // Material-Check
    for (int i = 0; i < p_materials.size(); ++i) {
        Ref<Resource> res = p_materials[i];
        if (!res->is_class("RaytracingMaterial")) {
            UtilityFunctions::printerr("Material at index ", i, " is not a RaytracingMaterial!");
        }
    }

    triangles.clear();
    materials = p_materials;

    // Triangle-Verarbeitung
    int count = p_triangle_dicts.size();
    triangles.reserve(count);
    for (int i = 0; i < count; ++i) {
        Variant v = p_triangle_dicts[i];
        if (v.get_type() == Variant::DICTIONARY) {
            Dictionary tri_dict = v;
            triangles.push_back(CppTriangle::from_godot_dict(tri_dict));
        }
    }
}

int SceneDataHolder::get_triangle_count() const {
    return static_cast<int>(triangles.size());
}

Dictionary SceneDataHolder::get_triangle_data(int index) const {
    Dictionary dict;
    if (index >= 0 && index < triangles.size()) {
        const CppTriangle &tri = triangles[index];
        dict["v0"] = tri.v0; dict["v1"] = tri.v1; dict["v2"] = tri.v2;
        dict["n0"] = tri.n0; dict["n1"] = tri.n1; dict["n2"] = tri.n2;
        dict["face_normal"] = tri.face_normal;
        dict["uv0"] = tri.uv0; dict["uv1"] = tri.uv1; dict["uv2"] = tri.uv2;
        dict["t0"] = tri.t0; dict["t1"] = tri.t1; dict["t2"] = tri.t2;
        dict["t_sign0"] = tri.t_sign0; dict["t_sign1"] = tri.t_sign1; dict["t_sign2"] = tri.t_sign2;
        dict["material_index"] = tri.material_index;
        dict["aabb"] = tri.aabb;
        dict["centroid"] = tri.centroid;
    }
    return dict;
}