# bvh_node.gd
class_name BVHNode

var left: BVHNode    # Linker Kindknoten
var right: BVHNode   # Rechter Kindknoten
var aabb: AABB       # Umgebendes Kollisionsvolumen
var triangles: Array # Enthaltene Dreiecke (nur bei Blattknoten)

func _init() -> void:
	aabb = AABB()
	triangles = []

func is_leaf() ->bool:
	return left == null && right == null
