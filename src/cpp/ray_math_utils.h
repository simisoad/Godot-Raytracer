#ifndef RAY_MATH_UTILS_H
#define RAY_MATH_UTILS_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/color.hpp> // Hinzufügen für Color
#include <godot_cpp/classes/image.hpp> // Hinzufügen für Image
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/object.hpp> // Für generisches Object

namespace godot {

	class RayTracerInstanceCPP;

	class RayMathUtils : public RefCounted {
		GDCLASS(RayMathUtils, RefCounted);

	protected:
		static void _bind_methods();

	public:
		RayMathUtils();
		~RayMathUtils();

		static void settings(
			const real_t p_backface_culling_epsilon,
			const real_t p_tiny_float_cpp,
			const real_t p_ray_epsilon,
			const real_t p_parallel_epsilon);
		
		// Baryzentrik-Funktion (bleibt)
		static Dictionary calculate_barycentric(
			const Vector3& p, const Vector3& a, const Vector3& b, const Vector3& c
		);

		// --- NEUE PBR Lighting Funktion ---
		// Berechnet die ausgehende Farbe für EINE Lichtquelle und EINEN Hitpunkt
		// basierend auf PBR-Parametern und eintreffendem Licht.
		static Color calculate_pbr_lighting(
			const Vector3& N,               // Shading Normale (normalisiert)
			const Vector3& V,               // View Vektor (normalisiert)
			const Vector3& L,               // Light Vektor (normalisiert)
			const Color& base_albedo,       // Oberflächen-Grundfarbe (nach Textur)
			const real_t roughness,         // Rauheit (0-1)
			const real_t metalness,         // Metallgrad (0-1)
			const Color& light_radiance     // Eintreffendes Licht (Farbe * Intensität * Attenuation)
		);
		// --- NEU: AABB Intersection ---
		// Verwendet den vorberechneten Kehrwert der Richtung für Effizienz
		// Gibt true zurück bei Treffer, false sonst.
		static bool intersect_aabb(
			const Vector3& ray_origin,
			const Vector3& ray_direction_inv, // Kehrwert: 1.0 / ray.direction
			real_t ray_tmin,                  // Minimaler gültiger t-Wert (oft 0 oder EPSILON)
			real_t ray_tmax,                  // Maximaler gültiger t-Wert (oft INF)
			const Vector3& aabb_min,          // box.position
			const Vector3& aabb_max           // box.position + box.size
		);
		// --- NEU: Plane Intersection ---
		// Gibt ein Dictionary zurück, ähnlich der GDScript Version:
		// {"hit": bool, "lambda": float, "point": Vector3, "normal": Vector3, "barycentric": Dictionary}
		static Dictionary intersect_plane(
			const Vector3& ray_origin,
			const Vector3& ray_direction, // Normale Richtung (nicht Kehrwert)
			const Vector3& v0, const Vector3& v1, const Vector3& v2, // Dreiecksvertices
			const Vector3& n0, const Vector3& n1, const Vector3& n2, // Vertex-Normalen (geglättet)
			const Vector3& face_normal                               // Geometrische Normale (für Ebenentest)
		);
		// Gibt Dictionary zurück: {"hit": bool, "lambda": float, "point": Vector3, "normal": Vector3}
		static Dictionary intersect_sphere(
			const Vector3& ray_origin,
			const Vector3& ray_direction, // Normale Richtung
			const Vector3& sphere_center,
			const real_t sphere_radius
		);
		// NEU: Schneller "Any Hit" Test für ein einzelnes Dreieck
		// Gibt true zurück, wenn der Strahl das Dreieck innerhalb von tmin und tmax trifft
		static bool intersect_triangle_any_hit(
			const Vector3& ray_origin,
			const Vector3& ray_direction, // Muss normalisiert sein
			const Vector3& v0, const Vector3& v1, const Vector3& v2,
			real_t tmin, // z.B. CPP_RAY_EPSILON
			real_t tmax  // z.B. distance_to_light
		);
		static Color sample_texture_cpp(
			const Ref<Image>& p_image, // Übergabe als Referenz auf Godot Image
			const Vector2& p_uv
		);
		static Dictionary calculate_refraction_direction_cpp(
			const Vector3& incident_dir_norm, // Muss normalisiert sein
			const Vector3& N_corrected,       // Korrigierte Normale (normalisiert)
			real_t n1,                        // IOR des Mediums, aus dem der Strahl kommt
			real_t n2                         // IOR des Mediums, in das der Strahl eintritt
		);
		static real_t calculate_fresnel_dielectric_cpp(
			const Vector3& incident_dir, // Bereits normalisiert annehmen
			const Vector3& surface_normal,   // Bereits normalisiert annehmen
			real_t ior_material,         // Brechungsindex des Materials, auf das getroffen wird
			real_t ior_incident = 1.0    // Brechungsindex des Mediums, aus dem der Strahl kommt (Standard: Luft)
		);
		static Color apply_absorption_cpp(
			const Color& t_color,
			real_t distance_in_medium,
			const Color& absorption_color, // Material.absorption_color
			real_t absorption_density     // Material.absorption_density
		);
		static real_t get_halton_sequence_value_cpp(
			int index,
			int base
		);

		static Color adaptive_sample_pixel_cpp(
			int px, int py,
			int min_samples, int max_samples, real_t variance_threshold,
			real_t fov_scale, real_t aspect_ratio, const Vector2& image_size,
			const Vector3& camera_pos,
			const Basis& camera_basis, // NEU: Basis für die Kamera
			bool dof_enabled, real_t dof_focal_distance, real_t dof_aperture_radius,
			const Ref<RayTracerInstanceCPP>& tracer_instance_cpp, // NEUE Zeile
			const Ref<RandomNumberGenerator>& p_rng
		);
		static bool intersect_triangle_core(
			const Vector3& ray_origin, const Vector3& ray_direction,
			const Vector3& v0, const Vector3& v1, const Vector3& v2,
			real_t& out_lambda, // Ausgabeparameter für t (lambda)
			real_t& out_u_bary, // Ausgabeparameter für baryzentrisches u (bezogen auf MT-Kanten)
			real_t& out_v_bary, // Ausgabeparameter für baryzentrisches v (bezogen auf MT-Kanten)
			real_t& out_det     // Ausgabeparameter für die Determinante (für Backface Culling)
		);

		static void fire_single_sample_and_accumulate(
			int px, int py, real_t jitter_x, real_t jitter_y, // Pixel und Jitter
			const Vector2& image_size, real_t aspect_ratio, real_t fov_scale, // Bildparameter
			const Vector3& camera_pos, const Basis& camera_basis,
			bool dof_enabled, real_t dof_focal_distance, real_t dof_aperture_radius,
			const Ref<RayTracerInstanceCPP>& tracer_instance_cpp, // Tracer
			const Ref<RandomNumberGenerator>& rng, // Wichtig: RNG für Linsen-Sampling
			std::vector<Color>& sample_colors_vector, // Für adaptive_sample_pixel_cpp
			Color& accumulated_color_ref             // Für adaptive_sample_pixel_cpp
		);

		static Color calculate_absorption_factor_only(
			real_t distance_in_medium,
			const Color& p_absorption_color, // Material.absorption_color
			real_t p_absorption_density     // Material.absorption_density
		);
	};

} // namespace godot

#endif // RAY_MATH_UTILS_H