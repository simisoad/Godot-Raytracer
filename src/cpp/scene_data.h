// src/cpp/scene_data.h (Version 1)
#ifndef SCENE_DATA_H
#define SCENE_DATA_H

#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/dictionary.hpp> // Für from_godot_dict

namespace godot {

    // Nur die Dreiecksdaten erstmal
    struct CppTriangle {
        Vector3 v0, v1, v2;
        Vector3 n0, n1, n2; // Geglättete Vertex-Normalen
        Vector3 face_normal;
        Vector2 uv0, uv1, uv2;
        Vector3 t0, t1, t2; // Tangenten
        real_t t_sign0 = 1.0, t_sign1 = 1.0, t_sign2 = 1.0; // Bitangent Signs

        // Precalculated (können auch später in C++ berechnet werden)
        AABB aabb;
        Vector3 centroid;

        int material_index = -1; // Index in ein separates Material-Array

        // Default-Konstruktor (optional, aber gut)
        CppTriangle() = default;

        // Hilfsfunktion zum Befüllen aus einem Dictionary
        // Wir implementieren sie später in einer .cpp Datei
        static CppTriangle from_godot_dict(const Dictionary &dict);

        // Hilfsfunktion zum Berechnen von AABB/Centroid (kann man hier machen)
        void calculate_aabb_and_centroid() {
            Vector3 min_p = v0.min(v1).min(v2);
            Vector3 max_p = v0.max(v1).max(v2);
            aabb = AABB(min_p, max_p - min_p);
            centroid = (v0 + v1 + v2) / 3.0f;
        }
    };

} // namespace godot

#endif // SCENE_DATA_H