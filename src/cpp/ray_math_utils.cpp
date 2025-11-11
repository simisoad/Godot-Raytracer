#include "ray_math_utils.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/core/math.hpp>          // Für godot::Math
#include <cmath>                            // Für std::abs, std::min, std::max
#include <limits>                           // Für infinity                      // Für std::abs, pow, sqrt
#include <algorithm>
#include "ray_tracer_instance_cpp.h"
#include "DebugHelper.h" // Für DebugHelper::print_debug

using namespace godot;

// Konstante für numerische Stabilität

const real_t MY_PI = 3.14159265358979323846f;


real_t backface_culling_epsilon = 1e-9f;
real_t tiny_float_cpp = 1e-9f; // Eigene Konstante für C++
real_t ray_epsilon = 1e-4f; // Epsilon für Ray-Intersection
real_t parallel_epsilon = 1e-6f; // Epsilon für Parallelität

// --- Konstruktor / Destruktor ---
RayMathUtils::RayMathUtils() {}
RayMathUtils::~RayMathUtils() {}

// --- Methodenbindung ---
void RayMathUtils::_bind_methods() {
	// Binde die statische Methode, damit sie aus GDScript aufrufbar ist
	// D_METHOD erstellt die Metadaten für den Editor (Name + Parameter)

	ClassDB::bind_static_method(
		"RayMathUtils", // Klassenname in GDScript
		D_METHOD("settings", "backface_culling_epsilon", "tiny_float_cpp", "ray_epsilon", "parallel_epsilon"), // Methodenname + Parameternamen
		&RayMathUtils::settings // Funktionszeiger auf die C++ Methode
	);

	ClassDB::bind_static_method(
		"RayMathUtils", // Klassenname in GDScript
		D_METHOD("calculate_barycentric", "p", "a", "b", "c"), // Methodenname + Parameternamen
		&RayMathUtils::calculate_barycentric // Funktionszeiger auf die C++ Methode
	);
	// --- NEUE Methode binden ---
	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("calculate_pbr_lighting", "N", "V", "L", "base_albedo", "roughness", "metalness", "light_radiance"),
		&RayMathUtils::calculate_pbr_lighting
	);
	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("intersect_aabb", "ray_origin", "ray_direction_inv", "ray_tmin", "ray_tmax", "aabb_min", "aabb_max"),
		&RayMathUtils::intersect_aabb
	);
	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("intersect_plane", "ray_origin", "ray_direction", "v0", "v1", "v2", "n0", "n1", "n2", "face_normal"),
		&RayMathUtils::intersect_plane
	);
	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("intersect_sphere", "ray_origin", "ray_direction", "sphere_center", "sphere_radius"),
		&RayMathUtils::intersect_sphere
	);
	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("sample_texture_cpp", "image", "uv"),
		&RayMathUtils::sample_texture_cpp
	);

	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("calculate_refraction_direction_cpp", "incident_dir_norm", "N_corrected", "n1", "n2"),
		&RayMathUtils::calculate_refraction_direction_cpp
	);

	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("apply_absorption_cpp", "current_color", "distance_in_medium", "absorption_color", "absorption_density"),
		&RayMathUtils::apply_absorption_cpp
	);
	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("calculate_fresnel_dielectric_cpp", "incident_dir", "surface_normal", "ior_material", "ior_incident"),
		&RayMathUtils::calculate_fresnel_dielectric_cpp,
		DEFVAL(1.0) // Default-Wert für den optionalen 4. Parameter 'ior_incident'
	);

	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("get_halton_sequence_value_cpp", "index", "base"),
		&RayMathUtils::get_halton_sequence_value_cpp
	);

	ClassDB::bind_static_method(
		"RayMathUtils",
		D_METHOD("adaptive_sample_pixel_cpp", "px", "py", "min_samples", "max_samples", "variance_threshold", "fov_scale", "aspect_ratio", "image_size", "camera_pos", "camera_basis", "dof_enabled", "dof_focal_distance", "dof_aperture_radius", "gdscript_raytracer_instance", "rng_instance"),
		&RayMathUtils::adaptive_sample_pixel_cpp
	);

}

void RayMathUtils::settings(const real_t p_backface_culling_epsilon,
	const real_t p_tiny_float_cpp,
	const real_t p_ray_epsilon,
	const real_t p_parallel_epsilon) {
	// Setze die Konstante für Backface Culling
	backface_culling_epsilon = p_backface_culling_epsilon;
	tiny_float_cpp = p_tiny_float_cpp;
	ray_epsilon = p_ray_epsilon;
	parallel_epsilon = p_parallel_epsilon;
}

// --- Implementierung: Baryzentrische Koordinaten ---
Dictionary RayMathUtils::calculate_barycentric(
	const Vector3& p, const Vector3& a, const Vector3& b, const Vector3& c
) {
	// Vektoren vom ersten Vertex a aus bilden
	Vector3 v0 = b - a; // Vektor a -> b
	Vector3 v1 = c - a; // Vektor a -> c
	Vector3 v2 = p - a; // Vektor a -> p (Testpunkt)

	// Punktprodukte berechnen
	real_t d00 = v0.dot(v0); // real_t ist float oder double (standard: float)
	real_t d01 = v0.dot(v1);
	real_t d11 = v1.dot(v1);
	real_t d20 = v2.dot(v0);
	real_t d21 = v2.dot(v1);

	// Nenner für die Cramersche Regel (Determinante)
	real_t denom = d00 * d11 - d01 * d01;

	// Ergebnis-Dictionary vorbereiten
	Dictionary result;

	// Konstante für numerische Stabilität (float-Literal)
	const real_t BARY_EPSILON = 1e-7f;

	// Schutz gegen Division durch Null (degeneriertes Dreieck)
	if (std::abs(denom) < BARY_EPSILON) {
		// Fallback-Werte (Punkt wird als außerhalb betrachtet)
		result["u"] = 0.0f;
		result["v"] = 0.0f;
		result["w"] = 1.0f;
		result["inside"] = false; // Kann nicht "inside" sein
		return result;
	}

	// Baryzentrische Koordinaten v und w berechnen
	// (u ist relativ zu Vertex b, v relativ zu Vertex c in vielen Formeln,
	// aber hier ist es einfacher, v und w zu berechnen und u abzuleiten)
	real_t v_coord = (d11 * d20 - d01 * d21) / denom; // Koordinate für v0 (b-a)
	real_t w_coord = (d00 * d21 - d01 * d20) / denom; // Koordinate für v1 (c-a)
	// Die Koordinate für den Ursprungsvertex a ist dann:
	real_t u_coord = 1.0f - v_coord - w_coord; // Koordinate für a (implizit)

	// Prüfen, ob der Punkt innerhalb des Dreiecks liegt
	// Erlaube kleinen negativen Puffer wegen Fließkomma-Ungenauigkeiten
	const real_t TRI_EPSILON = -0.005f;
	bool inside = (u_coord >= TRI_EPSILON) && (v_coord >= TRI_EPSILON) && (w_coord >= TRI_EPSILON);

	// Ergebnis füllen (Standardkonvention: u für A, v für B, w für C)
	// Unsere Berechnung ergab: u_coord für A, v_coord für B, w_coord für C
	result["u"] = u_coord;
	result["v"] = v_coord;
	result["w"] = w_coord;
	result["inside"] = inside;

	return result;
}

// --- NEUE Implementierung: PBR Lighting ---
Color RayMathUtils::calculate_pbr_lighting(
	const Vector3& N,
	const Vector3& V,
	const Vector3& L,
	const Color& base_albedo,
	const real_t roughness,
	const real_t metalness,
	const Color& light_radiance // Eintreffendes Licht ist schon Farbe*Intensität*Att
) {




	bool is_potentially_problematic_metal_hit = false; //(metalness > 0.95 && base_albedo.b < 0.01);


	/* if (is_potentially_problematic_metal_hit) {
		UtilityFunctions::print("%%%% PBR_METAL_DEBUG Entry: N=", N, " V=", V, " L=", L);
		UtilityFunctions::print("%%%% PBR_METAL_DEBUG Entry: albedo=", base_albedo, " rough=", roughness, " metal=", metalness, " light_rad=", light_radiance);
	}*/


	// Dot-Produkte berechnen (stelle sicher, dass Vektoren normalisiert sind!)
	// Clamp direkt hier für Sicherheit
	real_t NdotL = Math::max(N.dot(L), 0.0f);
	real_t NdotV = Math::max(N.dot(V), 0.0f);

	// Prüfe, ob Licht oder Sicht von hinten kommen (sollte NdotL/V > 0 sein)
	// Wenn nicht, gibt es keine Reflektion für dieses Licht.
	if (NdotL <= 0.0f || NdotV <= 0.0f) { // NdotV auch prüfen! Wichtig für BRDF Nenner.
		// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: Early exit, NdotL or NdotV <= 0");
		return Color(0, 0, 0); // Schwarz zurückgeben
	}

	Vector3 H = (L + V).normalized(); // Halfway Vektor
	real_t NdotH = Math::max(N.dot(H), 0.0f);
	real_t VdotH = Math::max(V.dot(H), 0.0f); // Für Fresnel
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: NdotH=", NdotH, " VdotH=", VdotH);

	// PBR Parameter alpha
	real_t alpha = roughness * roughness;
	alpha = Math::max(alpha, tiny_float_cpp); // Schützen
	real_t alpha_sq = alpha * alpha;

	// --- Fresnel (F) - Schlick Approximation ---
	// Basisreflexion F0 (farbig für Metalle, grau für Dielektrika)
	Color F0_diel_c = Color(0.04f, 0.04f, 0.04f);
	Color F0 = F0_diel_c.lerp(base_albedo, metalness); // Lineare Interpolation
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: F0=", F0);

	// Schlick-Formel (verwende clamp für VdotH)
	real_t VdotH_clamped = Math::clamp(VdotH, 0.0f, 1.0f);
	Color F_color = F0 + (Color(1, 1, 1) - F0) * Math::pow(1.0f - VdotH_clamped, 5.0f);
	F_color = F_color.clamp(); // Sicherstellen, dass im [0,1] Bereich
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: F_color=", F_color);

	// --- Normal Distribution Function (D) - GGX ---
	real_t D_nom = alpha_sq;
	real_t D_denom_term = NdotH * NdotH * (alpha_sq - 1.0f) + 1.0f;
	// Verwende eigene PI-Konstante
	real_t D_denom = MY_PI * Math::max(D_denom_term * D_denom_term, tiny_float_cpp);
	/*if (D_denom < tiny_float_cpp * 0.1f) { // Prüfe auf sehr kleinen Nenner
		UtilityFunctions::printerr("%%%% PBR_METAL_DEBUG WARNING: D_denom is very small: ", D_denom);
	}*/
	real_t D_ggx = D_nom / D_denom;
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: D_ggx=", D_ggx, " (D_nom=", D_nom, ", D_denom=", D_denom, ")");
	// --- Geometry Function (G) - Smith Schlick-GGX ---
	real_t k_ggx = alpha / 2.0f; // Verwende alpha = roughness^2
	real_t G1_v = NdotV / (NdotV * (1.0f - k_ggx) + k_ggx + tiny_float_cpp);
	real_t G1_l = NdotL / (NdotL * (1.0f - k_ggx) + k_ggx + tiny_float_cpp);
	real_t G_smith_ggx = G1_v * G1_l;
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: G_smith_ggx=", G_smith_ggx);
	// --- Specular BRDF Term (Cook-Torrance) ---
	// F * D * G / (4 * NdotL * NdotV)
	real_t spec_denom = 4.0f * NdotV * NdotL + tiny_float_cpp; // Schützen
	/*if (spec_denom < tiny_float_cpp * 0.1f) {
		UtilityFunctions::printerr("%%%% PBR_METAL_DEBUG WARNING: spec_denom is very small: ", spec_denom);
	}*/
	// F_color ist Color, D und G sind float. Multipliziere F_color mit den Skalaren.
	Color specular_brdf = F_color * (D_ggx * G_smith_ggx / spec_denom);
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: specular_brdf=", specular_brdf, " (spec_denom=", spec_denom, ")");
	// --- Diffuse BRDF Term (Lambertian + Energieerhaltung) ---
	real_t kd = (1.0f - metalness); // Diffus nur für Nichtmetalle
	Color diffuse_energy_scale = Color(1, 1, 1).lerp(F_color, -1.0f); // (1 - F)
	// Verwende eigene PI-Konstante
	Color diffuse_brdf = base_albedo * (kd * (diffuse_energy_scale / MY_PI));
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: diffuse_brdf=", diffuse_brdf);
	// --- Kombiniere und multipliziere mit Licht und NdotL ---
	// Ausgehende Farbe = EintreffendesLicht * (DiffuseBRDF + SpecularBRDF) * NdotL
	Color outgoing_radiance = light_radiance * (diffuse_brdf.clamp() + specular_brdf.clamp()) * NdotL;
	// if (is_potentially_problematic_metal_hit) UtilityFunctions::print("%%%% PBR_METAL_DEBUG: outgoing_radiance=", outgoing_radiance);

	/*if (is_potentially_problematic_metal_hit && (outgoing_radiance.r != outgoing_radiance.r || outgoing_radiance.g != outgoing_radiance.g || outgoing_radiance.b != outgoing_radiance.b)) {
		UtilityFunctions::printerr("%%%% PBR_METAL_DEBUG ERROR: PBR produced NaN! Outgoing: ", outgoing_radiance);
		// Hier könntest du noch mehr Details der Eingaben ausgeben, die zu NaN geführt haben.
	}*/
	return outgoing_radiance; // Kein Clamp hier nötig, da Licht schon skaliert ist
}


// Implementierung der Core-Funktion
bool RayMathUtils::intersect_triangle_core(
	const Vector3& ray_origin, const Vector3& ray_direction,
	const Vector3& v0, const Vector3& v1, const Vector3& v2,
	real_t& out_lambda, real_t& out_u_bary, real_t& out_v_bary, real_t& out_det
) {
	const real_t EPSILON_MT = backface_culling_epsilon; // Oder dein tiny_float_cpp, wenn konsistent
	Vector3 edge1 = v1 - v0; // Standard Edges
	Vector3 edge2 = v2 - v0;
	Vector3 pvec = ray_direction.cross(edge2);
	out_det = edge1.dot(pvec); // Speichere die Determinante


	// Test auf Parallelität (wird von den aufrufenden Funktionen für Culling verwendet)
	// Hier nur die grundlegende Prüfung, ob inv_det berechnet werden kann.
	if (Math::abs(out_det) < EPSILON_MT) { // Wenn det zu nah an 0 ist, ist die Berechnung instabil
		return false;
	}

	real_t inv_det = 1.0f / out_det;
	Vector3 tvec = ray_origin - v0;
	out_u_bary = tvec.dot(pvec) * inv_det; // MT u-Parameter

	if (out_u_bary < 0.0f || out_u_bary > 1.0f) {
		return false;
	}

	Vector3 qvec = tvec.cross(edge1);
	out_v_bary = ray_direction.dot(qvec) * inv_det; // MT v-Parameter



	if (out_v_bary < 0.0f || out_u_bary + out_v_bary > 1.0f) {
		return false;
	}

	out_lambda = edge2.dot(qvec) * inv_det;

	return true; // Geometrischer Treffer innerhalb der Dreiecksgrenzen
}


// --- NEU: Implementierung AABB Intersection (Slab Test) ---
bool RayMathUtils::intersect_aabb(
	const Vector3& ray_origin,
	const Vector3& ray_direction_inv,
	real_t ray_tmin_input,       // Eingangs-tmin (z.B. 0)
	real_t ray_tmax_input,       // Eingangs-tmax (z.B. infinity)
	const Vector3& aabb_min,
	const Vector3& aabb_max
) {

	// Kopiere Eingangs-tmin/tmax, um sie zu modifizieren
	real_t tmin = ray_tmin_input;
	real_t tmax = ray_tmax_input;

	// Schleife über X, Y, Z Achsen
	for (int axis = 0; axis < 3; ++axis) {
		// Hole Komponenten für diese Achse
		real_t inv_dir = ray_direction_inv[axis];
		real_t origin_axis = ray_origin[axis];
		real_t min_bound = aabb_min[axis];
		real_t max_bound = aabb_max[axis];

		real_t t0_raw = (min_bound - origin_axis) * inv_dir;
		real_t t1_raw = (max_bound - origin_axis) * inv_dir;

		// Berechne Schnittpunkte t0 und t1 mit den AABB-Ebenen
		real_t t0 = t0_raw;
		real_t t1 = t1_raw;

		// Stelle sicher, dass t0 der Eintritts- und t1 der Austrittspunkt ist
		if (inv_dir < 0.0f) {
			std::swap(t0, t1);
		}
		real_t prev_tmin_for_log = tmin; // Fürs Logging speichern
		real_t prev_tmax_for_log = tmax;
		// Update des Gesamt-tmin und Gesamt-tmax Intervalls
		tmin = Math::max(tmin, t0);
		tmax = Math::min(tmax, t1);


		// Früher Ausstieg: Wenn sich die Intervalle nicht mehr überlappen -> kein Treffer
		if (tmax <= tmin) {
			//if (is_our_target_aabb) {
			//	UtilityFunctions::print("  --> AABB MISS on Axis ", axis, " because tmax (", tmax, ") <= tmin (", tmin, ")");
			//}
			return false;
		}
	}

	// Wenn die Schleife durchläuft, ohne dass tmax <= tmin wurde -> Treffer
	return true;
}

Dictionary RayMathUtils::intersect_plane(
	const Vector3& ray_origin, const Vector3& ray_direction,
	const Vector3& v0, const Vector3& v1, const Vector3& v2,
	const Vector3& n0, const Vector3& n1, const Vector3& n2,
	const Vector3& face_normal_from_gdscript
) {
	Dictionary hit_result;
	hit_result["hit"] = false;

	real_t lambda, u_mt, v_mt, det; // Für Möller-Trumbore Parameter


	if (intersect_triangle_core(ray_origin, ray_direction, v0, v1, v2, lambda, u_mt, v_mt, det)) {
		bool cull_backfaces = true; // Oder als Parameter, wenn du es steuern willst

		if (cull_backfaces) {
			if (det >= -backface_culling_epsilon) { // Standard CCW Culling
				return hit_result;
			}

		}
		else { // Kein Culling, aber Parallelität prüfen
			if (Math::abs(det) < parallel_epsilon) {
				return hit_result;
			}
		}
		// Lambda-Check (Treffer muss vor dem Strahl sein)
		if (lambda > ray_epsilon && lambda < Math_INF) {
			hit_result["hit"] = true;
			hit_result["lambda"] = lambda;
			hit_result["point"] = ray_origin + ray_direction * lambda;

			Dictionary bary;
			bary["u"] = 1.0f - u_mt - v_mt; // Gewicht für v0
			bary["v"] = u_mt;               // Gewicht für v1
			bary["w"] = v_mt;               // Gewicht für v2
			hit_result["barycentric"] = bary;

			Vector3 interpolated_normal = (n0 * real_t(bary["u"]) +
				n1 * real_t(bary["v"]) +
				n2 * real_t(bary["w"])).normalized();

			// HIER KEINE KORREKTUR DER NORMALEN BASIEREND AUF DET FÜR DEN TEST
			if (!cull_backfaces && det < 0.0f) {
				interpolated_normal = -interpolated_normal;
			}

			if (interpolated_normal.length_squared() > tiny_float_cpp) {
				hit_result["normal"] = interpolated_normal.normalized();
			}
			else {
				Vector3 calculated_mt_face_normal = (v1 - v0).cross(v2 - v0); // Standard CCW
				if (!cull_backfaces && det < 0.0f) {
					calculated_mt_face_normal = -calculated_mt_face_normal;
				}
				if (calculated_mt_face_normal.length_squared() > tiny_float_cpp) {
					hit_result["normal"] = calculated_mt_face_normal.normalized();
				}
				else {
					hit_result["normal"] = Vector3(0, 1, 0);
				}
			}

			/*// Test ob Backface-Culling für die Proleme verantwortlich ist.
			if (interpolated_normal.length_squared() > tiny_float_cpp) {
				hit_result["normal"] = interpolated_normal;
			}
			else { // Fallback auf Face-Normale (mit Standard-Wicklung)
				Vector3 calculated_face_normal = (v1 - v0).cross(v2 - v0);
				// HIER AUCH KEINE KORREKTUR BASIEREND AUF DET
				if (calculated_face_normal.length_squared() > tiny_float_cpp) {
					hit_result["normal"] = calculated_face_normal.normalized();
				}
				else {
					hit_result["normal"] = Vector3(0, 1, 0); // Absoluter Fallback
				}
			}*/

			// Keine Invertierung basierend auf det mehr nötig, da wir schon wissen, dass es eine Vorderseite ist (wenn gecullt wurde).
			// Also if (det > -epsilon_for_culling) oben.
			/*if (interpolated_normal.length_squared() > tiny_float_cpp) {
				hit_result["normal"] = interpolated_normal;
			}
			else {
				Vector3 face_n = (v1 - v0).cross(v2 - v0).normalized(); // Standard CCW Normale
				if (face_n.length_squared() > tiny_float_cpp) hit_result["normal"] = face_n;
				else hit_result["normal"] = Vector3(0, 1, 0);
			}*/

			// Kein return hit_result hier, das passiert am Ende
		}
		// Wenn Lambda-Check fehlschlägt, bleibt hit=false
	}
	return hit_result;
}


// --- NEU: Implementierung Sphere Intersection ---
Dictionary RayMathUtils::intersect_sphere(
	const Vector3& ray_origin,
	const Vector3& ray_direction,
	const Vector3& sphere_center,
	const real_t sphere_radius
) {
	Dictionary hit_result;
	hit_result["hit"] = false; // Standard

	Vector3 oc = ray_origin - sphere_center;
	real_t a = ray_direction.dot(ray_direction); // Sollte 1.0 sein, wenn ray_direction normalisiert ist
	real_t b = 2.0f * oc.dot(ray_direction);
	real_t c = oc.dot(oc) - sphere_radius * sphere_radius;

	real_t discriminant = b * b - 4.0f * a * c;

	if (discriminant < 0.0f) {
		return hit_result; // Kein Schnittpunkt
	}

	real_t sqrt_d = Math::sqrt(discriminant);

	// Finde den kleinsten positiven t-Wert (lambda)
	real_t t1 = (-b - sqrt_d) / (2.0f * a);
	real_t t2 = (-b + sqrt_d) / (2.0f * a);

	real_t lambda = -1.0f; // Ungültiger Startwert

	if (t1 > ray_epsilon) { // Prüfe t1 zuerst, da es näher ist
		lambda = t1;
	}
	else if (t2 > ray_epsilon) { // Nur wenn t1 nicht gültig war
		lambda = t2;
	}

	// Wenn kein gültiger positiver Schnittpunkt gefunden wurde
	if (lambda < 0.0f) {
		return hit_result; // Treffer liegt hinter dem Ursprung
	}

	// Treffer gefunden, berechne Details
	Vector3 hit_point = ray_origin + ray_direction * lambda;
	Vector3 normal = (hit_point - sphere_center).normalized();

	hit_result["hit"] = true;
	hit_result["lambda"] = lambda;
	hit_result["point"] = hit_point;
	hit_result["normal"] = normal;

	return hit_result;
}

// intersect_triangle_any_hit(): Gibt nur bool zurück. Wird für Schattenstrahlen im BVH-Traversal verwendet (BVHTraverser::intersect_any_bvh), wo nur die Information "getroffen ja/nein innerhalb der Distanz" benötigt wird.
bool RayMathUtils::intersect_triangle_any_hit(
	const Vector3& ray_origin, const Vector3& ray_direction,
	const Vector3& v0, const Vector3& v1, const Vector3& v2,
	real_t tmin_shadow, real_t tmax_shadow
) {
	real_t lambda, u_bary, v_bary, det;
	if (intersect_triangle_core(ray_origin, ray_direction, v0, v1, v2, lambda, u_bary, v_bary, det)) {
		// Core-Test war erfolgreich, jetzt Backface Culling und Lambda-Check
		if (Math::abs(det) < parallel_epsilon) { // Oder ein spezifisches epsilon_for_shadow_parallelity
			return false;
		}
		if (lambda > tmin_shadow && lambda < tmax_shadow) {
			return true;
		}
	}
	return false;
}

Color RayMathUtils::sample_texture_cpp(
	const Ref<Image>& p_image,
	const Vector2& p_uv
) {
	if (p_image.is_null() || p_image->is_empty()) {
		return Color(1, 0, 1); // Magenta als Fehler-/Fallback-Farbe für fehlendes Bild
	}

	// Hole Bildgröße (einmalig)
	int width = p_image->get_width();
	int height = p_image->get_height();

	if (width == 0 || height == 0) {
		return Color(1, 0, 1); // Fehlerfarbe bei ungültiger Bildgröße
	}

	// UV-Koordinaten clippen und skalieren (wie in deiner GDScript-Version)
	// Godot's Image::get_pixel(x,y) erwartet Integer-Koordinaten.
	// Es gibt auch Image::get_pixelv(Vector2i pos)
	// Standard-Sampling: Nächster Nachbar (Nearest Neighbor)
	// Für bilineares Filtering etc. müsste man manuell interpolieren.

	real_t u = p_uv.x;
	real_t v = p_uv.y;

	//v = 1.0f -v;

	// Einfaches Clamping und Wiederholung (Wrap-Around), Standard für UVs
	// Alternativ: striktes Clamping auf [0,1] ohne Wiederholung, je nach Bedarf
	u = Math::fposmod(u, 1.0f); // u = u - floor(u) -> [0, 1)
	v = Math::fposmod(v, 1.0f); // v = v - floor(v) -> [0, 1)

	// Konvertiere UVs zu Pixelkoordinaten
	// (width - 1) und (height - 1) für korrekte Indizierung bei Skalierung
	int px = static_cast<int>(u * (width - 1) + 0.5f);   // +0.5f für Rundung zum nächsten Pixel
	int py = static_cast<int>(v * (height - 1) + 0.5f);

	// Sicherstellen, dass Pixelkoordinaten im gültigen Bereich sind (sollte durch fposmod nicht nötig sein, aber doppelt sicher)
	px = Math::clamp(px, 0, width - 1);
	py = Math::clamp(py, 0, height - 1);

	// Hole Pixel
	// Du musst sicherstellen, dass das Bild nicht komprimiert ist oder
	// vorher dekomprimiert wurde, wenn get_pixel direkt verwendet wird.
	// Für Standardformate wie PNG/JPG, die von Godot geladen wurden, sollte das passen.
	// Image::get_pixel() ist relativ sicher.
	return p_image->get_pixel(px, py);
}
Dictionary RayMathUtils::calculate_refraction_direction_cpp(
	const Vector3& incident_dir_norm,
	const Vector3& N_corrected,
	real_t n1,
	real_t n2
) {
	Dictionary result;
	if (std::abs(n2) < tiny_float_cpp) { // Schutz vor Division durch Null für eta
		result["tir"] = true; // Kann nicht in ein Medium mit IOR 0 eintreten
		result["direction"] = Vector3(0, 0, 0);
		return result;
	}

	real_t eta = n1 / n2;
	real_t cos_theta_i = -N_corrected.dot(incident_dir_norm); // incident_dir_norm sollte auf N_corrected zeigen

	// Clamp cos_theta_i, um numerische Probleme an Kanten zu vermeiden (obwohl es für korrekte Vektoren positiv sein sollte)
	// Wenn cos_theta_i < 0, bedeutet das, der Strahl kommt von "hinter" der N_corrected, was nicht passieren sollte,
	// wenn N_corrected richtig gesetzt wurde (zeigt immer in die Richtung, aus der der Strahl kam).
	// Sicherer ist, den Absolutwert zu nehmen oder sicherzustellen, dass die Eingangsvektoren korrekt sind.
	// Für den Moment halten wir uns an deine GDScript-Logik, die cos_theta_i direkt verwendet.
	// cos_theta_i = Math::clamp(cos_theta_i, -1.0f, 1.0f); // Wie in GDScript, obwohl idealerweise >= 0

	real_t sin2_theta_t = eta * eta * (1.0f - cos_theta_i * cos_theta_i);

	if (sin2_theta_t > 1.0f + tiny_float_cpp) { // TIR (mit kleiner Toleranz für FP-Fehler)
		result["tir"] = true;
		result["direction"] = Vector3(0, 0, 0); // Keine Richtung bei TIR
		return result;
	}

	// Vermeide sqrt von negativen Zahlen durch FP-Fehler, die sin2_theta_t knapp > 1 machen könnten
	sin2_theta_t = Math::max(0.0f, sin2_theta_t);
	real_t cos_theta_t = Math::sqrt(1.0f - sin2_theta_t);

	// Refraktions-Vektor-Formel
	Vector3 refracted_dir = eta * incident_dir_norm + (eta * cos_theta_i - cos_theta_t) * N_corrected;

	result["tir"] = false;
	result["direction"] = refracted_dir.normalized(); // Wichtig: Ergebnis normalisieren
	return result;
}
// Gibt nur den Dämpfungsfaktor als Farbe zurück
Color RayMathUtils::calculate_absorption_factor_only(
	real_t distance_in_medium,
	const Color& p_absorption_color, // Material.absorption_color
	real_t p_absorption_density     // Material.absorption_density
) {
	if (p_absorption_density < tiny_float_cpp || distance_in_medium < ray_epsilon) {
		return Color(1, 1, 1, 1); // Keine Dämpfung
	}
	real_t sigma_r = -Math::log(Math::max(p_absorption_color.r, 0.0001f)) * p_absorption_density;
	real_t sigma_g = -Math::log(Math::max(p_absorption_color.g, 0.0001f)) * p_absorption_density;
	real_t sigma_b = -Math::log(Math::max(p_absorption_color.b, 0.0001f)) * p_absorption_density;

	return Color(
		Math::exp(-sigma_r * distance_in_medium),
		Math::exp(-sigma_g * distance_in_medium),
		Math::exp(-sigma_b * distance_in_medium),
		1.0f // Alpha bleibt unberührt
	); // Kein Clamp hier, da es ein Faktor ist
}

Color RayMathUtils::apply_absorption_cpp(
	const Color& p_current_color,
	real_t distance_in_medium,
	const Color& p_absorption_color,
	real_t p_absorption_density
) {
	Color factor = calculate_absorption_factor_only(distance_in_medium, p_absorption_color, p_absorption_density);
	return Color(
		p_current_color.r * factor.r,
		p_current_color.g * factor.g,
		p_current_color.b * factor.b,
		p_current_color.a
	).clamp();
}

real_t RayMathUtils::calculate_fresnel_dielectric_cpp(
	const Vector3& incident_dir,    // Eingehender Strahlvektor (normalisiert, zeigt auf die Oberfläche)
	const Vector3& surface_normal,  // Oberflächennormale (normalisiert, zeigt von der Oberfläche weg)
	real_t ior_material,            // IOR des Materials, in das der Strahl eintreten würde (z.B. Glas = 1.5)
	real_t ior_incident             // IOR des Mediums, aus dem der Strahl kommt (z.B. Luft = 1.0)
) {
	// Annahme: incident_dir und surface_normal sind bereits normalisiert.
	// Für Robustheit könnte man sie hier nochmal normalisieren, aber das kostet Performance.
	// Vector3 inc_dir_norm = incident_dir.normalized();
	// Vector3 surf_norm_norm = surface_normal.normalized();

	real_t n1 = ior_incident;
	real_t n2 = ior_material;
	Vector3 N_geom_corrected = surface_normal; // Die Normale, die für die Winkelberechnung verwendet wird

	// Kosinus des Einfallswinkels (zwischen einfallendem Strahl und Normalen)
	// incident_dir zeigt *auf* die Oberfläche. surface_normal zeigt *von* der Oberfläche weg.
	// Das Skalarprodukt ist cos(phi), wobei phi der Winkel zwischen ihnen ist.
	// Für den Schlick-Fresnel brauchen wir den Kosinus des Winkels zwischen Strahl und Normalen,
	// wobei der Strahl als "von der Oberfläche weggehend" oder "in die Oberfläche eintretend" betrachtet wird.
	// Es ist üblich, cos_theta als dot(-incident_dir, N_geom_corrected) oder abs(dot(incident_dir, N_geom_corrected))
	// zu nehmen, je nach Konvention. Wichtig ist, dass cos_theta positiv ist für die Schlick-Formel.

	real_t cos_i = incident_dir.dot(surface_normal); // Ist negativ, wenn Strahl von außen kommt

	if (cos_i > 0.0f) {
		// Strahl kommt von "innen" (aus dem Material mit ior_material), z.B. beim Verlassen des Glases.
		// Tausche die Brechungsindizes.
		real_t temp_ior = n1;
		n1 = n2;
		n2 = temp_ior;
		// Die Normale muss umgedreht werden, damit sie immer noch "aus" dem Medium zeigt,
		// aus dem der Strahl gerade kommt (relativ zur Grenzfläche).
		N_geom_corrected = -surface_normal;
		cos_i = incident_dir.dot(N_geom_corrected); // cos_i wird jetzt wieder negativ sein (oder 0)
		// oder man nimmt direkt den schon berechneten cos_i und arbeitet mit n1/n2 entsprechend
	}
	// Nach dieser Korrektur (falls nötig) ist n1 immer der IOR des Mediums, aus dem der Strahl kommt,
	// und n2 der IOR des Mediums, in das er eintritt.
	// N_geom_corrected zeigt vom eintretenden Medium weg.
	// cos_i ist incident_dir.dot(N_geom_corrected_für_eintritt_von_außen)
	// oder incident_dir.dot(-N_geom_corrected_für_eintritt_von_innen), also immer <= 0.

	// Schlick's Approximation
	// R0 = Reflexionskoeffizient bei senkrechtem Einfall (cos_theta = 1)
	real_t r0_num = (n1 - n2);
	real_t r0_den = (n1 + n2);
	if (std::abs(r0_den) < tiny_float_cpp) { // Vermeide Division durch Null
		return 1.0f; // Theoretisch vollständige Reflexion, wenn IORs gleich sind
	}
	real_t r0 = (r0_num * r0_num) / (r0_den * r0_den); // ( (n1-n2)/(n1+n2) )^2

	// Der Winkel für die Schlick-Formel ist der Winkel zum Lot.
	// Wenn cos_i = incident_dir.dot(surface_normal) (und negativ ist für Eintritt von außen),
	// dann ist cos_theta_for_schlick = -cos_i.
	// Wenn der Strahl von innen kommt und wir die Normale schon geflippt haben,
	// ist cos_i = incident_dir.dot(-surface_normal) (auch negativ),
	// also cos_theta_for_schlick = -cos_i.
	// Wichtig: cos_theta_for_schlick muss im Bereich [0, 1] sein.
	real_t cos_theta_schlick = -cos_i; // Da cos_i (mit korrekter Normalen) <= 0 ist.
	if (n1 > n2) { // Strahl geht von dichterem zu dünnerem Medium (z.B. Glas zu Luft)
		// Prüfe auf Total Internal Reflection (TIR)
		real_t eta = n1 / n2; // Relativer Brechungsindex
		real_t sin2_theta_t = eta * eta * (1.0f - cos_theta_schlick * cos_theta_schlick); // sin_theta_t^2 nach Snellius
		if (sin2_theta_t > 1.0f) {
			return 1.0f; // Vollständige Reflexion bei TIR
		}
		// Für den Fall, dass keine TIR auftritt, muss der cos_theta für die Schlick-Formel
		// eventuell angepasst werden, wenn man durch das dichtere Medium schaut.
		// Die Standard-Schlick-Formel verwendet den Winkel im selteneren Medium.
		// Eine übliche Vereinfachung ist, den cos_theta_schlick (Winkel im Medium n1) zu verwenden.
		// Wenn TIR nicht auftritt, kann man den Brechungswinkel cos_theta_t berechnen:
		// real_t cos_theta_t_internal = Math::sqrt(Math::max(0.0f, 1.0f - sin2_theta_t));
		// Und dann den Schlick-Term mit cos_theta_t_internal berechnen.
		// Aber oft wird einfach der cos_theta_schlick aus dem aktuellen Medium genommen.
		// Für diese Implementierung bleiben wir bei der einfacheren Variante, die den
		// Kosinus des Einfallswinkels (oder Austrittswinkels) im aktuellen Medium n1 verwendet.
	}

	// Clamp cos_theta_schlick für die Potenzfunktion
	cos_theta_schlick = Math::clamp(cos_theta_schlick, 0.0f, 1.0f);

	real_t term = 1.0f - cos_theta_schlick;
	real_t fresnel = r0 + (1.0f - r0) * Math::pow(term, 5.0f);

	return Math::clamp(fresnel, 0.0f, 1.0f);
}

real_t RayMathUtils::get_halton_sequence_value_cpp(int index, int base) {
	real_t result = 0.0f;
	real_t f = 1.0f;
	int i = index + 1; // Halton ist oft 1-basiert für die Formel, index hier 0-basiert

	while (i > 0) {
		f /= static_cast<real_t>(base);
		result += f * static_cast<real_t>(i % base);
		i /= base; // Integer-Division
	}
	return result;
}

real_t calculate_color_variance(const std::vector<Color>& samples) {
	if (samples.size() < 2) return 0.0f;
	size_t count = samples.size();
	double sum_r = 0, sum_g = 0, sum_b = 0;
	double sum_sq_r = 0, sum_sq_g = 0, sum_sq_b = 0;

	for (const auto& c : samples) {
		sum_r += c.r; sum_g += c.g; sum_b += c.b;
		sum_sq_r += c.r * c.r;
		sum_sq_g += c.g * c.g;
		sum_sq_b += c.b * c.b;
	}
	double inv_count = 1.0 / static_cast<double>(count);
	real_t var_r = static_cast<real_t>((sum_sq_r * inv_count) - Math::pow(sum_r * inv_count, 2.0));
	real_t var_g = static_cast<real_t>((sum_sq_g * inv_count) - Math::pow(sum_g * inv_count, 2.0));
	real_t var_b = static_cast<real_t>((sum_sq_b * inv_count) - Math::pow(sum_b * inv_count, 2.0));

	// Max Varianz der Kanäle oder Durchschnitt etc.
	return Math::max(var_r, Math::max(var_g, var_b));
}


void RayMathUtils::fire_single_sample_and_accumulate(
	int px, int py, real_t jitter_x, real_t jitter_y,
	const Vector2& image_size, real_t aspect_ratio, real_t fov_scale,
	const Vector3& camera_pos, const Basis& camera_basis,
	bool dof_enabled, real_t dof_focal_distance, real_t dof_aperture_radius,
	const Ref<RayTracerInstanceCPP>& tracer_instance_cpp,
	const Ref<RandomNumberGenerator>& rng, // Wichtig: RNG für Linsen-Sampling
	std::vector<Color>& sample_colors_vector, // Für adaptive_sample_pixel_cpp
	Color& accumulated_color_ref             // Für adaptive_sample_pixel_cpp
) {
	// 1. Berechne den Zielpunkt auf der Bildebene (Sensor plane) im lokalen Kameraraum
	//    (wie bisher für den Pinhole-Strahl)
	real_t u_norm = (2.0f * (static_cast<real_t>(px) + jitter_x) / image_size.x - 1.0f);
	real_t v_norm = (1.0f - 2.0f * (static_cast<real_t>(py) + jitter_y) / image_size.y);

	Vector3 target_on_sensor_cam_space( // Punkt auf der "Sensor"-Ebene bei z=-1 (lokal zur Kamera)
		u_norm * aspect_ratio * fov_scale,
		v_norm * fov_scale,
		-1.0f
	);
	// Dieser Vektor zeigt vom lokalen Kameraursprung (0,0,0) zum Pixel auf der Bildebene.

	Vector3 ray_origin_world;
	Vector3 ray_direction_world;

	if (dof_enabled && dof_aperture_radius > 1e-5f) {
		// --- Depth of Field ist aktiv ---

		// 2. Berechne den Punkt auf der Fokusebene (focal plane point)
		//    Dieser Punkt liegt auf dem Strahl, der vom Linsenmittelpunkt durch target_on_sensor_cam_space geht,
		//    in der Distanz dof_focal_distance.
		Vector3 pinhole_ray_dir_cam_space = target_on_sensor_cam_space.normalized();
		// Richtung vom Linsenmittelpunkt zum Sensorpunkt

		Vector3 focal_point_cam_space = pinhole_ray_dir_cam_space * dof_focal_distance;
		Vector3 focal_point_world = camera_pos + camera_basis.xform(focal_point_cam_space);

		// 3. Generiere einen zufälligen Punkt auf der virtuellen Linse (Scheibe)
		//    Die Linse liegt bei camera_world_pos und ist senkrecht zur Blickrichtung (lokale Z-Achse der Kamera).
		real_t r1 = rng->randf_range(-1.0f, 1.0f); // Für gleichmäßige Verteilung in Scheibe
		real_t r2 = rng->randf_range(-1.0f, 1.0f); // (Concentric disk sampling ist besser, aber das ist einfacher)
		real_t lens_sample_x, lens_sample_y;

		// Einfaches Rejection Sampling für eine Scheibe (oder Malley's Methode / Shirley-Chiu)
		// Hier Malley's Methode (etwas verzerrt, aber oft okay):
		real_t angle = rng->randf() * 2.0f * Math_PI;
		real_t disk_radius_sample = rng->randf(); // Für sqrt-Verteilung: Math::sqrt(rng->randf()) * dof_aperture_radius
		// Für gleichmäßige Verteilung in X,Y und dann clippen:
		// (rng->randf_range(-1,1), rng->randf_range(-1,1)) und verwerfen wenn außerhalb des Kreises.
// Einfachste Methode: zufälliger Punkt im Quadrat und verwerfen, wenn außerhalb des Kreises
		do {
			lens_sample_x = rng->randf_range(-1.0f, 1.0f) * dof_aperture_radius;
			lens_sample_y = rng->randf_range(-1.0f, 1.0f) * dof_aperture_radius;
		} while (lens_sample_x * lens_sample_x + lens_sample_y * lens_sample_y > dof_aperture_radius * dof_aperture_radius);

		Vector3 random_offset_on_lens_local = Vector3(lens_sample_x, lens_sample_y, 0.0f); // Offset auf der XY-Ebene der Linse

		// 4. Neuer Strahlursprung ist dieser Punkt auf der Linse im Weltraum
		ray_origin_world = camera_pos + camera_basis.xform(random_offset_on_lens_local);

		// 5. Neue Strahlrichtung zeigt vom neuen Ursprung zum Fokusebenenpunkt
		ray_direction_world = (focal_point_world - ray_origin_world).normalized();

	}
	else {
		// --- Kein Depth of Field (Pinhole-Kamera) ---
		ray_origin_world = camera_pos;
		// target_on_sensor_cam_space ist effektiv schon die Richtung im lokalen Kameraraum, wenn Sensor bei z=-1
		ray_direction_world = camera_basis.xform(target_on_sensor_cam_space).normalized();
	}

	// Sample mit dem (möglicherweise modifizierten) Strahl schießen
	Variant result_color_v = tracer_instance_cpp->trace_ray_internal(ray_origin_world, ray_direction_world, 0, 1.0f, nullptr);
	// ... (Rest der Akkumulationslogik wie gehabt) ...
	Color sample_c = Color(1, 0, 1);
	if (result_color_v.get_type() == Variant::COLOR) {
		sample_c = result_color_v;
	}
	sample_colors_vector.push_back(sample_c);
	accumulated_color_ref += sample_c;
}

// Angepasste adaptive_sample_pixel_cpp
Color RayMathUtils::adaptive_sample_pixel_cpp(
	int px, int py,
	int min_samples, int max_samples, real_t variance_threshold,
	real_t fov_scale, real_t aspect_ratio, const Vector2& image_size,
	const Vector3& camera_pos, const Basis& camera_basis,
	bool dof_enabled, real_t dof_focal_distance, real_t dof_aperture_radius,
	const Ref<RayTracerInstanceCPP>& tracer_instance_cpp,
	const Ref<RandomNumberGenerator>& p_rng
) {

	if (tracer_instance_cpp.is_null()) { /* ... Fehler ... */ }

	std::vector<Color> sample_colors_vec; // Umbenannt, um Konflikt zu vermeiden
	sample_colors_vec.reserve(max_samples);
	Color accumulated_color_val(0, 0, 0, 0); // Umbenannt
	int current_sample_count = 0;

	int halton_base_x = 2;
	int halton_base_y = 3;

	// Mindestens min_samples
	for (int i = 0; i < min_samples; ++i) {
		real_t jitter_x = get_halton_sequence_value_cpp(i, halton_base_x) - 0.5f;
		real_t jitter_y = get_halton_sequence_value_cpp(i, halton_base_y) - 0.5f;

		fire_single_sample_and_accumulate(
			px, py, jitter_x, jitter_y,
			image_size, aspect_ratio, fov_scale,
			camera_pos, camera_basis,
			dof_enabled, dof_focal_distance, dof_aperture_radius,
			tracer_instance_cpp,
			p_rng,
			sample_colors_vec, accumulated_color_val
		);
		current_sample_count++;
	}

	// Adaptive Phase
	while (current_sample_count < max_samples) {
		if (current_sample_count >= min_samples) {
			real_t variance = calculate_color_variance(sample_colors_vec);
			if (variance < variance_threshold) {
				break;
			}
		}

		real_t jitter_x = get_halton_sequence_value_cpp(current_sample_count, halton_base_x) - 0.5f;
		real_t jitter_y = get_halton_sequence_value_cpp(current_sample_count, halton_base_y) - 0.5f;

		fire_single_sample_and_accumulate(
			px, py, jitter_x, jitter_y,
			image_size, aspect_ratio, fov_scale,
			camera_pos, camera_basis,
			dof_enabled, dof_focal_distance, dof_aperture_radius,
			tracer_instance_cpp,
			p_rng,
			sample_colors_vec, accumulated_color_val
		);
		current_sample_count++;
	}

	if (current_sample_count == 0) return Color(0, 0, 0, 1);
	return accumulated_color_val / static_cast<real_t>(current_sample_count);
}
