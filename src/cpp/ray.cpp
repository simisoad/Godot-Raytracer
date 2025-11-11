// ray.cpp
#include "ray.h"
#include "ray_math_utils.h"
#include <stack>

using namespace godot;

Dictionary RayCPP::intersect_bvh(const Ref<BVHNodeCPP>& root) {
	Dictionary result;
	result["hit"] = false;
	result["lambda"] = INFINITY;

	if (root.is_null()) {
		//UtilityFunctions::print("RayCPP::intersect_bvh: Root is NULL!"); // DEBUG
		return result;
	}
	//UtilityFunctions::print("RayCPP::intersect_bvh: Starting traversal. Root AABB: ", root->get_aabb()); // DEBUG

	std::stack<Ref<BVHNodeCPP>> stack;
	stack.push(root);

	Vector3 dir_inv(
		1.0 / (direction.x != 0 ? direction.x : 1e-8),
		1.0 / (direction.y != 0 ? direction.y : 1e-8),
		1.0 / (direction.z != 0 ? direction.z : 1e-8)
	);

	while (!stack.empty()) {
		Ref<BVHNodeCPP> node = stack.top();
		stack.pop();
		//UtilityFunctions::print("RayCPP: Traversing node with AABB: ", node->get_aabb(), " Ray origin: ", origin, " Ray dir_inv: ", dir_inv);
		bool child_aabb_hit = RayMathUtils::intersect_aabb(
			origin, dir_inv, 0.0, INFINITY,
			node->get_aabb().position,
			node->get_aabb().position + node->get_aabb().size
		);

		if (!child_aabb_hit) {
			//UtilityFunctions::print("RayCPP: AABB MISS for node: ", node->get_aabb()); // DEBUG
			continue; // AABB nicht getroffen, weiter mit dem nächsten Knoten
		}
		//UtilityFunctions::print("RayCPP: AABB HIT for node: ", node->get_aabb()); // DEBUG
		if (node->is_leaf()) {
			//UtilityFunctions::print("RayCPP: Node is LEAF. Triangle count: ", node->get_triangles().size()); // DEBUG
			Array tris = node->get_triangles();
			if (tris.is_empty()) {
				//UtilityFunctions::print("RayCPP WARNING: Leaf node has NO triangles in C++ object!"); // DEBUG
			}
			for (int i = 0; i < tris.size(); i++) {
				Dictionary tri_dict = tris[i];
				//UtilityFunctions::print("RayCPP: Testing triangle in leaf: ", i); // DEBUG
				Dictionary tri_hit = RayMathUtils::intersect_plane(
					origin, direction,
					tri_dict["v0"],
					tri_dict["v1"],
					tri_dict["v2"],
					tri_dict["n0"],
					tri_dict["n1"],
					tri_dict["n2"],
					tri_dict["face_normal"]
				);

				if (tri_hit["hit"] && tri_hit["lambda"] < result["lambda"]) {
					result = tri_hit;
					result["object"] = tri_dict;
				}
			}
		}
		else {
			//UtilityFunctions::print("RayCPP: Node is INTERNAL. Pushing children."); // DEBUG
			Array children = node->get_children();
			if (children.size() >= 2) {
				stack.push(children[1]);
				stack.push(children[0]);
			}
		}
	}
	//UtilityFunctions::print("RayCPP::intersect_bvh: Traversal complete. Result hit: ", result["hit"]); // DEBUG
	return result;
}