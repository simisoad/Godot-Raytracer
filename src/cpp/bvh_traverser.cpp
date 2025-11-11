#include "bvh_traverser.h"

#include "ray_math_utils.h" // Wird für intersect_plane und intersect_aabb benötigt
#include <stack>             // Für den Traversal-Stack

const real_t RAY_EPSILON = 1e-4f;

namespace godot {

	void BVHTraverser::_bind_methods() {
		ClassDB::bind_static_method("BVHTraverser",
			D_METHOD("traverse", "root", "origin", "direction"),
			&BVHTraverser::traverse
		);

		// NEUE Methode binden - mit dem zusätzlichen Material-Parameter
		// Dies ist nur nötig, wenn du es von GDScript aufrufen willst.
		// Da es von C++ (RayTracerInstanceCPP) aufgerufen wird, ist das Binden hier optional.
		// Wir lassen es vorerst weg, da es eine interne C++ Optimierung ist.
		/*
		ClassDB::bind_static_method("BVHTraverser",
			D_METHOD("intersect_any_bvh", "root", "origin", "direction", "max_distance", "materials_data_vector_placeholder"), // Placeholder für den Vektor
			&BVHTraverser::intersect_any_bvh // Diese Signatur muss passen
		);
		*/
	}

	Dictionary BVHTraverser::traverse(const Ref<BVHNodeCPP>& root,
		const Vector3& origin,
		const Vector3& direction) {
		// ... (bestehende Implementierung von traverse) ...
		// Diese nutzt RayCPP intern, was okay ist, aber für intersect_any_bvh
		// können wir die Logik direkt hier implementieren, um Overhead zu sparen.
		Ref<RayCPP> ray = memnew(RayCPP(origin, direction)); // RayCPP wird hier für traverse gebraucht
		return ray->intersect_bvh(root); // intersect_bvh in RayCPP nutzt RayMathUtils
	}


	// NEUE Implementierung für "Any Hit"
    bool BVHTraverser::intersect_any_bvh(
        const Ref<BVHNodeCPP>& root,
        const Vector3& origin,
        const Vector3& direction, // Sollte normalisiert sein
        real_t max_distance,
        const std::vector<CppMaterialData>& materials // Neuer Parameter
    ) {
        if (root.is_null() || materials.empty()) { // Prüfe auch, ob Materialien vorhanden sind
            return false;
        }

        std::stack<Ref<BVHNodeCPP>> stack;
        stack.push(root);

        Vector3 dir_inv_safe(
            (direction.x == 0.0f) ? Math_INF : (1.0f / direction.x), // Sicherere Inverse
            (direction.y == 0.0f) ? Math_INF : (1.0f / direction.y),
            (direction.z == 0.0f) ? Math_INF : (1.0f / direction.z)
        );

        const real_t ray_tmin_shadow = RAY_EPSILON; // Verwende die C++ Konstante

        while (!stack.empty()) {
            Ref<BVHNodeCPP> node = stack.top();
            stack.pop();

            if (!RayMathUtils::intersect_aabb(
                origin,
                dir_inv_safe,
                ray_tmin_shadow,
                max_distance,
                node->get_aabb().position,
                node->get_aabb().position + node->get_aabb().size
            )) {
                continue;
            }

            if (node->is_leaf()) {
                TypedArray<Dictionary> tris = node->get_triangles(); // Ist schon TypedArray<Dictionary>
                for (int i = 0; i < tris.size(); ++i) {
                    Dictionary tri_dict = tris[i]; // Ist schon Dictionary

                    if (RayMathUtils::intersect_triangle_any_hit(
                        origin, direction,
                        tri_dict.get("v0", Vector3()),
                        tri_dict.get("v1", Vector3()),
                        tri_dict.get("v2", Vector3()),
                        ray_tmin_shadow,
                        max_distance
                    )) {
                        // Treffer gefunden, jetzt Transparenz prüfen
                        int material_idx = tri_dict.get("material_index", -1);
                        if (material_idx >= 0 && material_idx < materials.size()) {
                            const CppMaterialData& mat_data = materials[material_idx];
                            if (mat_data.transparency < 0.99f) { // Wenn nicht fast voll transparent
                                return true; // Undurchsichtiges Hindernis gefunden
                            }
                            // Sonst (transparent): Treffer ignorieren und weitersuchen
                        }
                        else {
                            // Ungültiger Materialindex oder keine Materialien übergeben,
                            // behandle als undurchsichtig für Sicherheit (oder gib Fehler aus)
                            // RTCPP_PRINTERR("BVHTraverser: Invalid material index in shadow ray: ", material_idx);
                            return true;
                        }
                    }
                }
            }
            else {
                TypedArray<BVHNodeCPP> children = node->get_children(); // Ist schon TypedArray<BVHNodeCPP>
                // Füge Kinder zum Stack hinzu (TODO: optional nach Distanz sortieren)
                for (int i = 0; i < children.size(); ++i) {
                    Ref<BVHNodeCPP> child_node = children[i];
                    if (child_node.is_valid()) {
                        stack.push(child_node);
                    }
                }
            }
        }
        return false; // Kein undurchsichtiges Hindernis gefunden
	}
} // namespace godot