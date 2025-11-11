#pragma once
#include "scene_data.h"
#include "ray.h"
#include "bvh_node.h"
#include <vector> // Für std::vector
#include "material_data.h" // <<< NEU: Inkludiere den Header mit CppMaterialData

namespace godot {

    class BVHTraverser : public RefCounted {
        GDCLASS(BVHTraverser, RefCounted)

    public:
        static Dictionary traverse(const Ref<BVHNodeCPP>& root,
                                 const Vector3& origin,
                                 const Vector3& direction);
		// NEUE "Any Hit" Funktion für Schattenstrahlen etc.
        static bool intersect_any_bvh(
            const Ref<BVHNodeCPP>& root,
            const Vector3& origin,
            const Vector3& direction,
            real_t max_distance,
			const std::vector<CppMaterialData>& materials //Übergabe des Materialdaten-Vektors
       	);
    protected:
        static void _bind_methods();
    };

}