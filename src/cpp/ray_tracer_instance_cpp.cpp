// src/cpp/ray_tracer_instance_cpp.cpp

#include "ray_tracer_instance_cpp.h"
#include "bvh_node.h"
#include "bvh_traverser.h"
#include "ray_math_utils.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/script.hpp>
#include "DebugHelper.h"
#include <thread>
#include <vector>
#include <execution>
#include <algorithm>

real_t cpp_ray_epsilon = 1e-5f;
real_t cpp_ray_epsilon_reflection = 1e-5f;
real_t cpp_tiny_epsilon = 1e-9f;
real_t cpp_ray_epsilon_refraction = 1e-5f;
const real_t CPP_MAX_DEPTH_FALLBACK = 10;
const int CPP_OBJECT_TYPE_TRIANGLE = 0;
const int CPP_OBJECT_TYPE_SPHERE = 1;
const int MAX_HYBRID_DEPTH = 3;
float deterministic_reflection_probability = 0.3f;

const float minimum_reflection_probability = 0.5f;
float reflection_probability = 0.3f;

const godot::Color settings_ambient_light_color_deterministic = godot::Color(0.05f, 0.05f, 0.05f);

namespace godot {

	RayTracerInstanceCPP::RayTracerInstanceCPP() {
		settings_path_tracing_enabled = false;
		settings_deterministic_rendering = false;
		use_simple_ambient_for_deterministic_rendering = false;
		settings_max_depth = CPP_MAX_DEPTH_FALLBACK;
	}

	RayTracerInstanceCPP::~RayTracerInstanceCPP() {
	}

	void RayTracerInstanceCPP::_bind_methods() {
		ClassDB::bind_method(D_METHOD("settings",
			"cpp_ray_epsilon",
			"cpp_tiny_epsilon",
			"cpp_ray_epsilon_reflection",
			"deterministic_reflection_probability"),
			&RayTracerInstanceCPP::settings);

		ClassDB::bind_method(D_METHOD("configure",
			"all_triangle_data_dictionaries",
			"scene_materials",
			"env_map_image",
			"bvh_root",
			"spheres_data",
			"lights_data",
			"path_tracing_enabled",
			"max_depth",
			"deterministic_rendering",
			"use_simple_ambient_for_deterministic_rendering",
			"ambient_light_color",
			"shared_rng"),
			&RayTracerInstanceCPP::configure);
	}

	void RayTracerInstanceCPP::settings(
		const real_t p_cpp_ray_epsilon,
		const real_t p_cpp_tiny_epsilon,
		const real_t p_cpp_ray_epsilon_reflection,
		const float p_deterministic_reflection_probability
	) {
		cpp_ray_epsilon = p_cpp_ray_epsilon;
		cpp_tiny_epsilon = p_cpp_tiny_epsilon;
		cpp_ray_epsilon_reflection = p_cpp_ray_epsilon_reflection;
		deterministic_reflection_probability = p_deterministic_reflection_probability;
	}

	void RayTracerInstanceCPP::configure(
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
		const Ref<RandomNumberGenerator>& p_shared_rng
	) {
		this->scene_materials_data = p_scene_materials;
		this->processed_materials_data.clear();
		this->processed_materials_data.resize(this->scene_materials_data.size());

		auto process_material = [&](const int i) {
			const Ref<Resource> mat_res = this->scene_materials_data[i];
			CppMaterialData mat_data;

			if (mat_res.is_valid()) {
				const Variant color_var = mat_res->get("color");
				if (color_var.get_type() == Variant::COLOR) mat_data.base_albedo_tint = color_var;

				Variant img_var = mat_res->call("get_albedo_image");
				if (img_var.get_type() == Variant::OBJECT) mat_data.albedo_image = img_var;

				const Variant rough_var = mat_res->get("roughness");
				if (rough_var.get_type() == Variant::FLOAT || rough_var.get_type() == Variant::INT) mat_data.roughness_value = rough_var;
				img_var = mat_res->call("get_roughness_image");
				if (img_var.get_type() == Variant::OBJECT) mat_data.roughness_image = img_var;

				const Variant metal_var = mat_res->get("metalness");
				if (metal_var.get_type() == Variant::FLOAT || metal_var.get_type() == Variant::INT) mat_data.metalness_value = metal_var;
				img_var = mat_res->call("get_metalness_image");
				if (img_var.get_type() == Variant::OBJECT) mat_data.metalness_image = img_var;

				const Variant emiss_str_var = mat_res->get("emission_strength");
				if (emiss_str_var.get_type() == Variant::FLOAT || emiss_str_var.get_type() == Variant::INT) mat_data.emission_strength = emiss_str_var;
				img_var = mat_res->call("get_emission_image");
				if (img_var.get_type() == Variant::OBJECT) mat_data.emission_image = img_var;

				const Variant trans_var = mat_res->get("transparency");
				if (trans_var.get_type() == Variant::FLOAT || trans_var.get_type() == Variant::INT) mat_data.transparency = trans_var;

				const Variant ior_var = mat_res->get("refractive_index");
				if (ior_var.get_type() == Variant::FLOAT || ior_var.get_type() == Variant::INT) mat_data.refractive_index = ior_var;

				const Variant abs_col_var = mat_res->get("absorption_color");
				if (abs_col_var.get_type() == Variant::COLOR) mat_data.absorption_color = abs_col_var;

				const Variant abs_dens_var = mat_res->get("absorption_density");
				if (abs_dens_var.get_type() == Variant::FLOAT || abs_dens_var.get_type() == Variant::INT) mat_data.absorption_density = abs_dens_var;

				img_var = mat_res->call("get_normal_image");
				if (img_var.get_type() == Variant::OBJECT) mat_data.normal_image = img_var;
			}
			this->processed_materials_data[i] = mat_data;
			};

		std::vector<std::thread> threads;
		const int num_threads = std::thread::hardware_concurrency();
		const int count = this->scene_materials_data.size();
		const int chunk = (count + num_threads - 1) / num_threads;

		for (int t = 0; t < num_threads; ++t) {
			const int start = t * chunk;
			const int end = std::min(start + chunk, count);
			threads.emplace_back([=]() {
				for (int i = start; i < end; ++i) {
					process_material(i);
				}
				});
		}
		for (auto& th : threads) th.join();

		this->scene_env_map_image = p_env_map_img;
		this->scene_bvh_root = p_bvh;
		this->scene_spheres_data = p_spheres;
		this->scene_lights_data = p_lights;

		this->settings_path_tracing_enabled = p_path_tracing_enabled;
		this->settings_max_depth = (p_max_depth > 0) ? p_max_depth : CPP_MAX_DEPTH_FALLBACK;
		this->settings_deterministic_rendering = p_deterministic_rendering;
		this->internal_rng = p_shared_rng;
		this->use_simple_ambient_for_deterministic_rendering = p_use_simple_ambient_for_deterministic_rendering;
		this->settings_ambient_light_color = p_ambient_light_color;

		if (internal_rng.is_null()) {
			internal_rng.instantiate();
			internal_rng->randomize();
		}
	}

	struct SurfaceInteractionResult {
		bool spawn_next_ray = false;
		Vector3 next_ray_origin;
		Vector3 next_ray_direction;
		Color throughput_color = Color(1, 1, 1);
	};

	// Hilfsmethoden für Performance-Optimierung
	namespace {

		// Schneller Zugriff auf Material-Texturen (vermeidet Funktionsaufrufe)
		_FORCE_INLINE_ Color try_sample_texture(const Ref<Image>& img, const Vector2& uv, const Color& fallback) {
			if (img.is_valid() && !img->is_empty()) {
				return RayMathUtils::sample_texture_cpp(img, uv);
			}
			return fallback;
		}

		// Schneller Zugriff auf Material-Scalar-Texturen
		_FORCE_INLINE_ real_t try_sample_texture_scalar(const Ref<Image>& img, const Vector2& uv, real_t fallback) {
			if (img.is_valid() && !img->is_empty()) {
				return RayMathUtils::sample_texture_cpp(img, uv).r;
			}
			return fallback;
		}

		// Schneller Zugriff auf Material-Index
		_FORCE_INLINE_ const CppMaterialData* get_material_ptr(const std::vector<CppMaterialData>& mats, int idx) {
			if (idx >= 0 && idx < static_cast<int>(mats.size())) return &mats[idx];
			return nullptr;
		}

	} // namespace

	Color RayTracerInstanceCPP::trace_ray_internal(
		const Vector3& ray_origin,
		const Vector3& ray_direction_normalized,
		const int depth,
		const real_t current_medium_ior,
		const CppMaterialData* const current_medium_mat_ptr
	) {
		// Early out: invalid direction or recursion too deep
		if (ray_direction_normalized.length_squared() < cpp_tiny_epsilon * 0.5f || depth > settings_max_depth) {
			return Color(0, 0, 0);
		}

		const SceneIntersectionResult closest_hit = intersect_scene_objects(ray_origin, ray_direction_normalized);

		// Absorption for current segment
		Color absorption_tint_for_current_segment(1, 1, 1, 1);
		if (current_medium_mat_ptr && current_medium_mat_ptr->absorption_density > cpp_tiny_epsilon && closest_hit.hit) {
			absorption_tint_for_current_segment = RayMathUtils::calculate_absorption_factor_only(
				closest_hit.lambda,
				current_medium_mat_ptr->absorption_color,
				current_medium_mat_ptr->absorption_density
			);
		}

		// Early out: no hit, return environment
		if (!closest_hit.hit) {
			const bool env_map_valid = scene_env_map_image.is_valid();
			const bool env_map_empty = env_map_valid ? scene_env_map_image->is_empty() : true;
			const Color env_color = (env_map_valid && !env_map_empty)
				? sample_environment_map_internal(ray_direction_normalized)
				: Color(0.53f, 0.81f, 0.92f) * 0.5f;
			return env_color * absorption_tint_for_current_segment;
		}

		// Early out: invalid material index
		const CppMaterialData* mat_ptr = get_material_ptr(this->processed_materials_data, closest_hit.material_index);
		if (!mat_ptr) {
			return Color(0, 1, 1);
		}
		const CppMaterialData& mat = *mat_ptr;

		const Vector3& hit_point = closest_hit.point;
		const Vector3 N_geom = closest_hit.geometric_normal.normalized();
		const Vector3 V = (ray_origin - hit_point).normalized();
		Vector3 N_shading = N_geom;

		// UVs
		Vector2 uv(0, 0);
		const bool has_uvs = (closest_hit.object_type == CPP_OBJECT_TYPE_TRIANGLE && !closest_hit.hit_triangle_dict.is_empty());
		if (has_uvs) {
			uv = interpolate_triangle_uv_internal(closest_hit.hit_triangle_dict, closest_hit.barycentric_coords);
		}

		// Albedo, Roughness, Metalness, Emission, Normal: alles in einem Rutsch, möglichst wenig Funktionsaufrufe
		Color base_albedo = has_uvs ? try_sample_texture(mat.albedo_image, uv, mat.base_albedo_tint) * mat.base_albedo_tint : mat.base_albedo_tint;
		real_t roughness_val = has_uvs ? try_sample_texture_scalar(mat.roughness_image, uv, mat.roughness_value) : mat.roughness_value;
		real_t metalness_val = has_uvs ? try_sample_texture_scalar(mat.metalness_image, uv, mat.metalness_value) : mat.metalness_value;
		Color emission_color(0, 0, 0);
		if (mat.emission_strength > cpp_tiny_epsilon) {
			emission_color = has_uvs ? try_sample_texture(mat.emission_image, uv, mat.base_albedo_tint) * mat.emission_strength : mat.base_albedo_tint * mat.emission_strength;
		}

		// Normal Map
		if (has_uvs && mat.normal_image.is_valid() && !mat.normal_image->is_empty() &&
			closest_hit.object_type == CPP_OBJECT_TYPE_TRIANGLE && !closest_hit.hit_triangle_dict.is_empty()) {
			const Basis tbn_matrix = get_triangle_tbn_internal(closest_hit.hit_triangle_dict, closest_hit.barycentric_coords, N_geom);
			const Color normal_map_sample = try_sample_texture(mat.normal_image, uv, Color(0.5f, 0.5f, 1.0f));
			Vector3 normal_tangent_space(normal_map_sample.r * 2.0f - 1.0f, normal_map_sample.g * 2.0f - 1.0f, 0.0f);
			normal_tangent_space.z = Math::sqrt(Math::max(0.0f, 1.0f - normal_tangent_space.x * normal_tangent_space.x - normal_tangent_space.y * normal_tangent_space.y));
			N_shading = tbn_matrix.xform(normal_tangent_space).normalized();
			if (N_shading.dot(N_geom) < 0.0f) N_shading = N_geom;
		}

		const Color direct_light = calculate_direct_light_internal(closest_hit, V, base_albedo, roughness_val, metalness_val, N_shading);
		Color indirect_light_contribution(0, 0, 0);

		const real_t transparency = mat.transparency;
		real_t next_ior_for_recursion = 1.0f;
		const CppMaterialData* next_mat_ptr_for_recursion = nullptr;

		// Transparent & smooth
		if (transparency > cpp_tiny_epsilon && roughness_val < 0.1f) {
			const bool entering_current_material = ray_direction_normalized.dot(N_geom) < 0;
			if (depth < MAX_HYBRID_DEPTH) {
				const real_t R_fresnel = RayMathUtils::calculate_fresnel_dielectric_cpp(ray_direction_normalized, N_geom, mat.refractive_index, current_medium_ior);
				Color color_from_reflection(0, 0, 0), color_from_transmission(0, 0, 0);

				if (R_fresnel > cpp_tiny_epsilon) {
					const Vector3 reflect_dir = ray_direction_normalized.bounce(N_geom);
					if (reflect_dir.length_squared() > cpp_tiny_epsilon) {
						color_from_reflection = trace_ray_internal(
							hit_point + N_geom * cpp_ray_epsilon_reflection,
							reflect_dir.normalized(), depth + 1, current_medium_ior, current_medium_mat_ptr);
					}
				}
				const real_t T_fresnel = 1.0f - R_fresnel;
				if (T_fresnel > cpp_tiny_epsilon) {
					const Vector3 N_corr = entering_current_material ? N_geom : -N_geom;
					const real_t ior_target = entering_current_material ? mat.refractive_index : 1.0f;
					next_ior_for_recursion = ior_target;
					next_mat_ptr_for_recursion = entering_current_material ? &mat : nullptr;

					const Dictionary refraction_result = RayMathUtils::calculate_refraction_direction_cpp(
						ray_direction_normalized, N_corr, current_medium_ior, ior_target);
					Vector3 transmit_dir;
					bool can_transmit = false;
					if (refraction_result.get("tir", false)) {
						transmit_dir = ray_direction_normalized.bounce(N_geom);
						next_ior_for_recursion = current_medium_ior;
						next_mat_ptr_for_recursion = current_medium_mat_ptr;
						can_transmit = true;
					}
					else {
						const Variant dir_var = refraction_result.get("direction", Vector3());
						if (dir_var.get_type() == Variant::VECTOR3) {
							transmit_dir = static_cast<Vector3>(dir_var);
							can_transmit = (transmit_dir.length_squared() > cpp_tiny_epsilon * cpp_tiny_epsilon);
						}
					}
					if (can_transmit) {
						color_from_transmission = trace_ray_internal(
							hit_point - N_corr * cpp_ray_epsilon_refraction,
							transmit_dir.normalized(), depth + 1, next_ior_for_recursion, next_mat_ptr_for_recursion
						) * (Color(1, 1, 1) * transparency);
					}
				}
				indirect_light_contribution = color_from_reflection * R_fresnel + color_from_transmission * T_fresnel;
			}
			else {
				SurfaceInteractionResult surf_interact_res;
				const real_t fresnel_reflectance = RayMathUtils::calculate_fresnel_dielectric_cpp(
					ray_direction_normalized, N_geom, mat.refractive_index, current_medium_ior);
				bool take_reflection_path = false;
				if (settings_deterministic_rendering) {
					take_reflection_path = ((depth % 1000) / 1000.0f) < deterministic_reflection_probability;
				}
				else {
					reflection_probability = Math::max(fresnel_reflectance, minimum_reflection_probability);
					take_reflection_path = (internal_rng->randf() < reflection_probability);
				}
				if (take_reflection_path) {
					surf_interact_res.next_ray_direction = ray_direction_normalized.bounce(N_geom);
					surf_interact_res.next_ray_origin = hit_point + N_geom * cpp_ray_epsilon_reflection;
					if (fresnel_reflectance > cpp_tiny_epsilon) {
						surf_interact_res.throughput_color = (Color(1, 1, 1) * fresnel_reflectance) / reflection_probability;
						surf_interact_res.spawn_next_ray = true;
					}
					next_ior_for_recursion = current_medium_ior;
					next_mat_ptr_for_recursion = current_medium_mat_ptr;
				}
				else {
					const float fresnel_transmit = 1.0f - fresnel_reflectance;
					const real_t P_refract = 1.0f - reflection_probability;
					if (P_refract > cpp_tiny_epsilon) {
						const Vector3 N_corr = entering_current_material ? N_geom : -N_geom;
						const real_t ior_target = entering_current_material ? mat.refractive_index : 1.0f;
						const Dictionary refraction_result = RayMathUtils::calculate_refraction_direction_cpp(
							ray_direction_normalized, N_corr, current_medium_ior, ior_target);
						if (refraction_result.get("tir", false)) {
							surf_interact_res.next_ray_direction = ray_direction_normalized.bounce(N_geom);
							surf_interact_res.next_ray_origin = hit_point + N_geom * cpp_ray_epsilon_reflection;
							surf_interact_res.throughput_color = (Color(1, 1, 1) * transparency) / P_refract;
							surf_interact_res.spawn_next_ray = true;
							next_ior_for_recursion = current_medium_ior;
							next_mat_ptr_for_recursion = current_medium_mat_ptr;
						}
						else {
							const Variant dir_var = refraction_result.get("direction", Vector3());
							if (dir_var.get_type() == Variant::VECTOR3) {
								surf_interact_res.next_ray_direction = static_cast<Vector3>(dir_var);
								if (surf_interact_res.next_ray_direction.length_squared() > cpp_tiny_epsilon * cpp_tiny_epsilon) {
									surf_interact_res.next_ray_origin = hit_point - N_corr * cpp_ray_epsilon_refraction;
									surf_interact_res.throughput_color = (Color(1, 1, 1) * transparency) / P_refract;
									surf_interact_res.spawn_next_ray = true;
									next_ior_for_recursion = entering_current_material ? mat.refractive_index : 1.0f;
									next_mat_ptr_for_recursion = entering_current_material ? &mat : nullptr;
								}
							}
						}
					}
				}
				if (surf_interact_res.spawn_next_ray && surf_interact_res.next_ray_direction.length_squared() > cpp_tiny_epsilon) {
					indirect_light_contribution = trace_ray_internal(
						surf_interact_res.next_ray_origin, surf_interact_res.next_ray_direction.normalized(), depth + 1,
						next_ior_for_recursion, next_mat_ptr_for_recursion
					) * surf_interact_res.throughput_color.clamp();
				}
			}
		}
		else {
			// Opaque or rough
			SurfaceInteractionResult surf_interact_res_opaque;
			if (metalness_val > 0.98f && roughness_val < 0.1f) {
				surf_interact_res_opaque.next_ray_direction = ray_direction_normalized.bounce(N_geom);
				surf_interact_res_opaque.next_ray_origin = hit_point + N_geom * cpp_ray_epsilon_reflection;
				surf_interact_res_opaque.throughput_color = base_albedo;
				surf_interact_res_opaque.spawn_next_ray = true;
			}
			else {
				const Vector3 F0_diel_v(0.04f, 0.04f, 0.04f);
				const Vector3 F0_met_v(base_albedo.r, base_albedo.g, base_albedo.b);
				const Vector3 F0_final_v = F0_diel_v.lerp(F0_met_v, metalness_val);
				const Color F0_final_c(F0_final_v.x, F0_final_v.y, F0_final_v.z);
				real_t specular_probability = F0_final_c.get_luminance();
				if (roughness_val > 0.1f) {
					specular_probability *= (1.0f - Math::smoothstep(0.1f, 0.5f, roughness_val));
				}
				specular_probability = Math::clamp(specular_probability, 0.05f, 0.95f);
				const float random_value = internal_rng->randf();

				const bool take_specular_branch = settings_deterministic_rendering
					? (specular_probability > 0.5f)
					: (random_value < specular_probability);
				if (take_specular_branch && roughness_val < 0.2f) {
					surf_interact_res_opaque.next_ray_direction = ray_direction_normalized.bounce(N_geom);
					surf_interact_res_opaque.next_ray_origin = hit_point + N_geom * cpp_ray_epsilon_reflection;
					surf_interact_res_opaque.throughput_color = (!settings_deterministic_rendering && specular_probability > cpp_tiny_epsilon)
						? F0_final_c / specular_probability
						: F0_final_c;
					surf_interact_res_opaque.spawn_next_ray = true;
				}
				else {
					const real_t diffuse_probability = 1.0f - specular_probability;
					const Color diffuse_color_contribution = base_albedo * (1.0f - metalness_val);
					if (!settings_path_tracing_enabled || diffuse_probability < cpp_tiny_epsilon) {
						surf_interact_res_opaque.spawn_next_ray = false;
					}
					else {
						surf_interact_res_opaque.next_ray_direction = get_random_cosine_direction_internal(N_shading);
						surf_interact_res_opaque.next_ray_origin = hit_point + N_geom * cpp_ray_epsilon;
						surf_interact_res_opaque.throughput_color = !settings_deterministic_rendering
							? diffuse_color_contribution / diffuse_probability
							: diffuse_color_contribution;
						surf_interact_res_opaque.spawn_next_ray = true;
					}
				}
			}
			if (surf_interact_res_opaque.spawn_next_ray && surf_interact_res_opaque.next_ray_direction.length_squared() > cpp_tiny_epsilon) {
				indirect_light_contribution = trace_ray_internal(
					surf_interact_res_opaque.next_ray_origin,
					surf_interact_res_opaque.next_ray_direction.normalized(),
					depth + 1,
					1.0f, nullptr
				) * surf_interact_res_opaque.throughput_color.clamp();
			}
		}

		Color final_color_at_hit = emission_color + direct_light + (indirect_light_contribution * absorption_tint_for_current_segment);

		// Ambient/Clamp
		if (settings_deterministic_rendering && depth == 0) {
			Color ambient_contrib = settings_ambient_light_color;
			const bool env_map_valid = scene_env_map_image.is_valid();
			const bool env_map_empty = env_map_valid ? scene_env_map_image->is_empty() : true;
			if (env_map_valid && !use_simple_ambient_for_deterministic_rendering && !env_map_empty) {
				ambient_contrib = sample_environment_map_internal(N_geom) * settings_ambient_light_color.get_luminance();
			}
			final_color_at_hit += base_albedo * ambient_contrib;
			final_color_at_hit = final_color_at_hit.clamp(Color(0, 0, 0), Color(1, 1, 1));
		}
		else {
			final_color_at_hit = final_color_at_hit.clamp(Color(0, 0, 0), Color(100, 100, 100));
		}

		return final_color_at_hit;
	}

	RayTracerInstanceCPP::SceneIntersectionResult RayTracerInstanceCPP::intersect_scene_objects(const Vector3& ray_origin, const Vector3& ray_direction_normalized) {
		SceneIntersectionResult overall_closest_hit;

		if (scene_bvh_root.is_valid()) {
			const Dictionary bvh_hit_dict = BVHTraverser::traverse(scene_bvh_root, ray_origin, ray_direction_normalized);

			if (bvh_hit_dict.get("hit", false)) {
				const Variant lambda_var = bvh_hit_dict.get("lambda", Math_INF);
				real_t lambda = Math_INF;
				if (lambda_var.get_type() == Variant::FLOAT || lambda_var.get_type() == Variant::INT) {
					lambda = lambda_var;
				}
				if (lambda < overall_closest_hit.lambda && lambda > cpp_ray_epsilon) {
					overall_closest_hit.hit = true;
					overall_closest_hit.lambda = lambda;
					overall_closest_hit.point = bvh_hit_dict.get("point", Vector3());
					overall_closest_hit.geometric_normal = bvh_hit_dict.get("normal", Vector3(0, 1, 0));
					overall_closest_hit.barycentric_coords = bvh_hit_dict.get("barycentric", Dictionary());
					overall_closest_hit.hit_triangle_dict = bvh_hit_dict.get("object", Dictionary());
					overall_closest_hit.object_type = CPP_OBJECT_TYPE_TRIANGLE;
					overall_closest_hit.material_index = overall_closest_hit.hit_triangle_dict.get("material_index", -1);
				}
			}
		}

		for (int i = 0; i < scene_spheres_data.size(); ++i) {
			const Dictionary& sphere_dict = scene_spheres_data[i];
			if (sphere_dict.is_empty()) continue;

			const Vector3 center = sphere_dict.get("center", Vector3());
			const real_t radius = sphere_dict.get("radius", 0.0f);
			if (radius <= 0.0f) continue;

			const Dictionary sphere_hit_dict = RayMathUtils::intersect_sphere(ray_origin, ray_direction_normalized, center, radius);

			if (sphere_hit_dict.get("hit", false)) {
				const real_t lambda = sphere_hit_dict.get("lambda", Math_INF);
				if (lambda < overall_closest_hit.lambda && lambda > cpp_ray_epsilon) {
					overall_closest_hit.hit = true;
					overall_closest_hit.lambda = lambda;
					overall_closest_hit.point = sphere_hit_dict.get("point", Vector3());
					overall_closest_hit.geometric_normal = sphere_hit_dict.get("normal", Vector3(0, 1, 0));
					overall_closest_hit.barycentric_coords = Dictionary();
					overall_closest_hit.hit_triangle_dict = Dictionary();
					overall_closest_hit.object_type = CPP_OBJECT_TYPE_SPHERE;
					overall_closest_hit.object_index = i;
					overall_closest_hit.material_index = sphere_dict.get("material_index", -1);
				}
			}
		}
		return overall_closest_hit;
	}

	Ref<Resource> RayTracerInstanceCPP::get_material_from_index(const int material_idx) const {
		if (material_idx >= 0 && material_idx < this->scene_materials_data.size()) {
			const Variant var_res_from_array = this->scene_materials_data[material_idx];
			if (var_res_from_array.get_type() == Variant::OBJECT) {
				const Ref<Resource> res = var_res_from_array;
				if (res.is_valid()) {
					return res;
				}
			}
		}
		return nullptr;
	}


	// Hilfsmethode: Prüft, ob ein Punkt im Schatten eines Lichts liegt
	bool RayTracerInstanceCPP::is_in_shadow(
		const Vector3& shadow_ray_origin,
		const Vector3& L,
		const real_t distance_to_light
	) const {
		// BVH-Test
		if (scene_bvh_root.is_valid()) {
			if (BVHTraverser::intersect_any_bvh(
				this->scene_bvh_root,
				shadow_ray_origin, L,
				distance_to_light,
				this->processed_materials_data
			)) {
				return true;
			}
		}
		// Sphären-Test
		for (int k_idx = 0, n = scene_spheres_data.size(); k_idx < n; ++k_idx) {
			const Dictionary& s_dict = scene_spheres_data[k_idx];
			const real_t sr = s_dict.get("radius", 0.0f);
			if (sr <= 0.0f) continue;
			const Vector3 sc = s_dict.get("center", Vector3());
			const Dictionary sph_shadow_hit = RayMathUtils::intersect_sphere(shadow_ray_origin, L, sc, sr);
			if (sph_shadow_hit.get("hit", false)) {
				const real_t lambda = static_cast<real_t>(sph_shadow_hit.get("lambda", Math_INF));
				if (lambda < distance_to_light && lambda > cpp_ray_epsilon) {
					const int sphere_mat_idx = s_dict.get("material_index", -1);
					const Ref<Resource> sphere_mat_res = get_material_from_index(sphere_mat_idx);
					real_t sphere_transparency = 0.0f;
					if (sphere_mat_res.is_valid()) {
						const Variant sphere_trans_var = sphere_mat_res->get("transparency");
						if (sphere_trans_var.get_type() == Variant::FLOAT || sphere_trans_var.get_type() == Variant::INT) {
							sphere_transparency = sphere_trans_var;
						}
					}
					if (sphere_transparency < 0.99f) {
						return true;
					}
				}
			}
		}
		return false;
	}

	// Hilfsmethode: Berechnet die Lichtprobenposition für ein Flächenlicht
	inline Vector3 RayTracerInstanceCPP::get_light_sample_position(
		const Vector3& light_base_pos,
		real_t light_size,
		int light_samples,
		int s_idx
	) const {
		if (light_size <= cpp_tiny_epsilon || light_samples <= 1) return light_base_pos;
		const int grid_size = static_cast<int>(Math::ceil(Math::sqrt(static_cast<float>(light_samples))));
		const int u = s_idx % grid_size;
		const int v = s_idx / grid_size;
		const real_t jitter_x = this->internal_rng->randf() - 0.5f;
		const real_t jitter_z = this->internal_rng->randf() - 0.5f;
		const real_t frac_u = (u + 0.5f + jitter_x * 0.5f) / static_cast<float>(grid_size);
		const real_t frac_v = (v + 0.5f + jitter_z * 0.5f) / static_cast<float>(grid_size);
		Vector3 pos = light_base_pos;
		pos.x += (frac_u - 0.5f) * light_size;
		pos.z += (frac_v - 0.5f) * light_size;
		return pos;
	}

	// Optimierte calculate_direct_light_internal
	Color RayTracerInstanceCPP::calculate_direct_light_internal(
		const SceneIntersectionResult& hit_result,
		const Vector3& V_direction_to_ray_origin,
		const Color& base_albedo,
		const real_t roughness, const real_t metalness,
		const Vector3& N_shading
	) {
		Color total_direct_light = Color(0, 0, 0);
		const Vector3& hit_point = hit_result.point;
		const Vector3& N_geom_for_offset = hit_result.geometric_normal;

		const int num_lights = scene_lights_data.size();
		for (int i = 0; i < num_lights; ++i) {
			const Dictionary& light_dict = scene_lights_data[i];
			if (light_dict.is_empty()) continue;

			const Vector3 light_base_pos = light_dict.get("position", Vector3(0, 10, 0));
			const Color light_color = light_dict.get("color", Color(1, 1, 1));
			const real_t light_intensity = light_dict.get("intensity", 1.0f);
			const real_t light_size = light_dict.get("size", 0.0f);
			const int light_samples = light_dict.get("samples", 1);
			const real_t att_const = light_dict.get("attenuation_constant", 1.0f);
			const real_t att_linear = light_dict.get("attenuation_linear", 0.0f);
			const real_t att_quadratic = light_dict.get("attenuation_quadratic", 0.0f);

			Color accumulated_light_for_this_source = Color(0, 0, 0);
			int visible_samples = 0;

			// Precompute area for area lights
			const real_t area = (light_size > cpp_tiny_epsilon) ? (light_size * light_size) : 1.0f;
			const bool is_area_light = (light_size > cpp_tiny_epsilon && light_samples > 1);

			// Loop unrolling for small sample counts (optional, but helps for 1/4 samples)
			for (int s_idx = 0; s_idx < light_samples; ++s_idx) {
				Vector3 light_sample_pos = is_area_light
					? get_light_sample_position(light_base_pos, light_size, light_samples, s_idx)
					: light_base_pos;

				Vector3 L = (light_sample_pos - hit_point);
				const real_t distance_to_light = L.length();
				if (distance_to_light < cpp_tiny_epsilon) continue;
				L /= distance_to_light;

				const Vector3 shadow_ray_origin = hit_point + N_geom_for_offset * cpp_ray_epsilon;
				if (is_in_shadow(shadow_ray_origin, L, distance_to_light)) continue;

				visible_samples++;
				real_t attenuation = 1.0f / (att_const + att_linear * distance_to_light + att_quadratic * distance_to_light * distance_to_light);
				attenuation = Math::max(0.0f, attenuation);

				const real_t NdotL = Math::max(N_shading.dot(L), 0.0f);
				Color light_radiance = light_color * light_intensity * attenuation;
				if (is_area_light) {
					light_radiance /= area;
				}

				const Color pbr_color = RayMathUtils::calculate_pbr_lighting(
					N_shading, V_direction_to_ray_origin, L,
					base_albedo, roughness, metalness, light_radiance
				);

				accumulated_light_for_this_source += pbr_color * NdotL;
			}

			if (visible_samples > 0) {
				total_direct_light += accumulated_light_for_this_source / static_cast<real_t>(light_samples);
			}
		}

		return total_direct_light.clamp();
	}


	Vector2 RayTracerInstanceCPP::interpolate_triangle_uv_internal(const Dictionary& triangle_dict, const Dictionary& barycentric_coords) const {
		if (triangle_dict.is_empty() || barycentric_coords.is_empty()) return Vector2(0, 0);

		const Vector2 uv0 = triangle_dict.get("uv0", Vector2(0, 0));
		const Vector2 uv1 = triangle_dict.get("uv1", Vector2(0, 0));
		const Vector2 uv2 = triangle_dict.get("uv2", Vector2(0, 0));

		const real_t u_bary = barycentric_coords.get("u", 0.0);
		const real_t v_bary = barycentric_coords.get("v", 0.0);
		const real_t w_bary = barycentric_coords.get("w", 0.0);

		return uv0 * u_bary + uv1 * v_bary + uv2 * w_bary;
	}

	Basis RayTracerInstanceCPP::get_triangle_tbn_internal(const Dictionary& triangle_dict, const Dictionary& barycentric_coords, const Vector3& geometric_vertex_normal_interpolated) const {
		if (triangle_dict.is_empty() || barycentric_coords.is_empty()) {
			const Vector3 N_fallback = geometric_vertex_normal_interpolated.is_normalized() ? geometric_vertex_normal_interpolated : Vector3(0, 1, 0);
			const Vector3 T_fallback = (Math::abs(N_fallback.x) > 0.9f ? Vector3(0, 1, 0) : Vector3(1, 0, 0)).cross(N_fallback).normalized();
			const Vector3 B_fallback = N_fallback.cross(T_fallback);
			return Basis(T_fallback, B_fallback, N_fallback).orthonormalized();
		}

		const real_t u_b = barycentric_coords.get("u", 0.0);
		const real_t v_b = barycentric_coords.get("v", 0.0);
		const real_t w_b = barycentric_coords.get("w", 0.0);

		const Vector3 N = geometric_vertex_normal_interpolated;

		const Vector3 t0 = triangle_dict.get("t0", Vector3(1, 0, 0));
		const Vector3 t1 = triangle_dict.get("t1", Vector3(1, 0, 0));
		const Vector3 t2 = triangle_dict.get("t2", Vector3(1, 0, 0));
		Vector3 T = (t0 * u_b + t1 * v_b + t2 * w_b).normalized();

		const real_t sign0 = triangle_dict.get("t_sign0", 1.0f);
		const real_t sign1 = triangle_dict.get("t_sign1", 1.0f);
		const real_t sign2 = triangle_dict.get("t_sign2", 1.0f);
		const real_t interpolated_w_sign = sign0 * u_b + sign1 * v_b + sign2 * w_b;
		const real_t bitangent_sign = (interpolated_w_sign >= 0.0f) ? 1.0f : -1.0f;

		T = (T - N.dot(T) * N).normalized();
		const Vector3 B = N.cross(T) * bitangent_sign;

		return Basis(T, B, N).orthonormalized();
	}

	Vector3 RayTracerInstanceCPP::get_random_cosine_direction_internal(const Vector3& surface_normal) const {
		if (internal_rng.is_null()) {
			return surface_normal;
		}
		const real_t r1 = internal_rng->randf();
		const real_t r2 = internal_rng->randf();

		const real_t phi = 2.0f * Math_PI * r1;
		const real_t r_sqrt = Math::sqrt(r2);
		const real_t x_local = Math::cos(phi) * r_sqrt;
		const real_t z_local = Math::sin(phi) * r_sqrt;
		const real_t y_local = Math::sqrt(Math::max(0.0f, 1.0f - r2));

		Vector3 up_vec = (std::abs(surface_normal.x) > 0.9f) ? Vector3(0, 1, 0) : Vector3(1, 0, 0);
		Vector3 tangent_x = surface_normal.cross(up_vec).normalized();
		if (tangent_x.length_squared() < cpp_tiny_epsilon * cpp_tiny_epsilon) {
			up_vec = (std::abs(surface_normal.y) > 0.9f) ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
			tangent_x = surface_normal.cross(up_vec).normalized();
			if (tangent_x.length_squared() < cpp_tiny_epsilon * cpp_tiny_epsilon) {
				if (Math::abs(surface_normal.x) < Math::abs(surface_normal.y)) {
					tangent_x = Vector3(1, 0, 0).cross(surface_normal).normalized();
					if (tangent_x.length_squared() < cpp_tiny_epsilon * cpp_tiny_epsilon) tangent_x = Vector3(0, 1, 0).cross(surface_normal).normalized();
				}
				else {
					tangent_x = Vector3(0, 1, 0).cross(surface_normal).normalized();
					if (tangent_x.length_squared() < cpp_tiny_epsilon * cpp_tiny_epsilon) tangent_x = Vector3(1, 0, 0).cross(surface_normal).normalized();
				}
				if (tangent_x.length_squared() < cpp_tiny_epsilon * cpp_tiny_epsilon) return surface_normal;
			}
		}
		const Vector3 tangent_z = surface_normal.cross(tangent_x);

		return (tangent_x * x_local + surface_normal * y_local + tangent_z * z_local).normalized();
	}

	Color RayTracerInstanceCPP::sample_environment_map_internal(const Vector3& direction_to_env_normalized) const {
		if (scene_env_map_image.is_valid() && !scene_env_map_image->is_empty()) {
			const Vector2 uv = direction_to_equirectangular_uv_internal(direction_to_env_normalized);
			return RayMathUtils::sample_texture_cpp(scene_env_map_image, uv);
		}
		return Color(0.1f, 0.1f, 0.15f);
	}

	Vector2 RayTracerInstanceCPP::direction_to_equirectangular_uv_internal(const Vector3& dir_normalized) const {
		const real_t phi = Math::atan2(dir_normalized.z, dir_normalized.x);
		const real_t theta = Math::acos(Math::clamp(dir_normalized.y, -1.0f, 1.0f));
		const real_t u = (phi + Math_PI) / (2.0f * Math_PI);
		const real_t v = theta / Math_PI;
		return Vector2(u, v);
	}

} // namespace Godot

