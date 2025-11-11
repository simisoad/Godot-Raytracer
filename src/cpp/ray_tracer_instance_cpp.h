// src/cpp/ray_tracer_instance_cpp.h (oder dein Pfad)
#ifndef RAY_TRACER_INSTANCE_CPP_H
#define RAY_TRACER_INSTANCE_CPP_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/image.hpp>     // Für EnvMap Image
#include <godot_cpp/classes/resource.hpp>  // Für RaytracingMaterial Ressourcen
#include "bvh_traverser.h" // Für BVHTraverser::traverse und intersect_any_bvh -> Wird in .cpp gebraucht
#include "ray_math_utils.h" // Für Mathe-Operationen -> Wird in .cpp gebraucht
#include <vector>
#include "material_data.h"


namespace godot {

	//DebugHelper::enable_debug(true);  // Debug einschalten

	class RayTracerInstanceCPP : public RefCounted {
		GDCLASS(RayTracerInstanceCPP, RefCounted);

	private:
		// Szene Daten - von GDScript in configure() gesetzt
		TypedArray<Dictionary> scene_triangles_data; // Nicht mehr benötigt, BVH Blätter haben die Dictionaries
		TypedArray<Resource> scene_materials_data;
		Ref<Image> scene_env_map_image;
		Ref<BVHNodeCPP> scene_bvh_root;
		TypedArray<Dictionary> scene_spheres_data;
		TypedArray<Dictionary> scene_lights_data;
		// +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
		// NEU: Verarbeitete Materialdaten für schnellen Zugriff
		std::vector<CppMaterialData> processed_materials_data;
		// +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
		// Raytracing Einstellungen
		bool settings_path_tracing_enabled;
		bool settings_deterministic_rendering;
		bool use_simple_ambient_for_deterministic_rendering; // NEU: Flag für einfache Ambient-Berechnung
		Color settings_ambient_light_color; // NEU: Ambient Light Farbe für deterministisches Rendering
		int settings_max_depth;
		//real_t settings_ambient_factor; // Nicht mehr direkt in PBR verwendet

		Ref<RandomNumberGenerator> internal_rng;

		struct SceneIntersectionResult {
			bool hit = false;
			real_t lambda = Math_INF;
			Vector3 point;
			Vector3 geometric_normal;
			Dictionary barycentric_coords;
			int object_type = -1; // 0 für Dreieck, 1 für Kugel
			int object_index = -1; // Index im entsprechenden Array oder original_index vom Dreieck
			int material_index = -1;
			Dictionary hit_triangle_dict; // Das Dreiecks-Dictionary vom BVH-Blatt
		};

		// Interne Hilfsfunktionen
		SceneIntersectionResult intersect_scene_objects(const Vector3& ray_origin, const Vector3& ray_direction_normalized);
		Ref<Resource> get_material_from_index(int material_idx) const; // Sollte const sein

		bool is_in_shadow(const Vector3& shadow_ray_origin, const Vector3& L, const real_t distance_to_light) const;

		Vector3 get_light_sample_position(const Vector3& light_base_pos, real_t light_size, int light_samples, int s_idx) const;

		Color calculate_direct_light_internal(
			const SceneIntersectionResult& hit_result,
			const Vector3& V_direction_to_ray_origin,
			const Color& base_albedo,
			real_t roughness, real_t metalness,
			const Vector3& N_shading
		); // Nicht const, da es RNG für Light Sampling nutzen könnte (obwohl hier nicht direkt)
		

		Vector3 get_random_cosine_direction_internal(const Vector3& surface_normal) const; // const
		Color sample_environment_map_internal(const Vector3& direction_to_env_normalized) const; // const
		Vector2 direction_to_equirectangular_uv_internal(const Vector3& dir_normalized) const; // const

		Vector2 interpolate_triangle_uv_internal(const Dictionary& triangle_dict, const Dictionary& barycentric_coords) const; // const
		Basis get_triangle_tbn_internal(const Dictionary& triangle_dict, const Dictionary& barycentric_coords, const Vector3& geometric_vertex_normal_interpolated) const; // const

	protected:
		static void _bind_methods();

	public:
		RayTracerInstanceCPP();
		~RayTracerInstanceCPP();

		void settings(
			const real_t p_cpp_ray_epsilon, // Epsilon für Ray-Intersection
			const real_t p_cpp_tiny_epsilon,
			const real_t p_cpp_ray_epsilon_reflection,// Kleinste Epsilon-Konstante
			const real_t p_deterministic_reflection_probability // Wahrscheinlichkeit für deterministische Reflexion	const real_t p_deterministic_reflection_probability // Wahrscheinlichkeit für deterministische Reflexion
		);

		void configure(
			const TypedArray<Dictionary>& p_all_triangle_data_dictionaries,
			const TypedArray<Resource>& p_scene_materials,
			const Ref<Image>& p_env_map_img,
			const Ref<BVHNodeCPP>& p_bvh,
			const TypedArray<Dictionary>& p_spheres,
			const TypedArray<Dictionary>& p_lights,
			const bool p_path_tracing_enabled,
			const int p_max_depth,
			const bool p_deterministic_rendering,
			const bool p_use_simple_ambient_for_deterministic_rendering,
			const Color& p_ambient_light_color,
			const Ref<RandomNumberGenerator>& p_shared_rng);

		Color trace_ray_internal(const Vector3& ray_origin, const Vector3& ray_direction_normalized, int depth, real_t current_medium_ior, const CppMaterialData* current_medium_mat_ptr); // Hauptfunktion
	};

} // namespace godot
#endif // RAY_TRACER_INSTANCE_CPP_H

/*	Color RayTracerInstanceCPP::trace_ray_internal(
		const Vector3& ray_origin,
		const Vector3& ray_direction_normalized,
		int depth,
		real_t current_medium_ior = 1.0f, // Für Brechung, Standardwert 1.0 (Luft)
		const CppMaterialData* current_medium_mat_ptr = nullptr // Für Absorption Parameter
	)*/