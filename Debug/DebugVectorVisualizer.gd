@tool # Damit es auch im Editor läuft
extends Node3D

@export var mesh_node_path: NodePath
@export var normal_length: float = 0.1
@export var tangent_length: float = 0.08 # Etwas kürzer, um sie zu unterscheiden
@export var bitangent_length: float = 0.07

@export var normal_color: Color = Color.GREEN
@export var tangent_color: Color = Color.RED
@export var bitangent_color: Color = Color.BLUE

@export var show_normals: bool = true
@export var show_tangents: bool = true
@export var show_bitangents: bool = true

var im_normals: ImmediateMesh = null
var mat_normals: StandardMaterial3D = null

var im_tangents: ImmediateMesh = null
var mat_tangents: StandardMaterial3D = null

var im_bitangents: ImmediateMesh = null
var mat_bitangents: StandardMaterial3D = null

func _ready(): # Besser _ready, um sicherzustellen, dass alles initialisiert ist
	_setup_immediate_mesh("normals", normal_color)
	_setup_immediate_mesh("tangents", tangent_color)
	_setup_immediate_mesh("bitangents", bitangent_color)

func _setup_immediate_mesh(type: String, color: Color):
	var im_ref: ImmediateMesh = ImmediateMesh.new()
	var mat_ref: StandardMaterial3D = StandardMaterial3D.new()
	mat_ref.albedo_color = color
	mat_ref.shading_mode = StandardMaterial3D.SHADING_MODE_UNSHADED
	# Optional: no_depth_test, damit Linien immer sichtbar sind (kann unübersichtlich werden)
	# mat_ref.no_depth_test = true

	var mi_node = MeshInstance3D.new()
	mi_node.mesh = im_ref
	mi_node.name = type.capitalize() + "DebugMesh"
	add_child(mi_node)
	mi_node.set_material_override(mat_ref) # Setze direkt auf MeshInstance

	match type:
		"normals":
			im_normals = im_ref
			mat_normals = mat_ref # Falls du Farbe später ändern willst
		"tangents":
			im_tangents = im_ref
			mat_tangents = mat_ref
		"bitangents":
			im_bitangents = im_ref
			mat_bitangents = mat_ref

func _process(_delta):
	if not Engine.is_editor_hint():
		# Nur im Editor oder wenn Debug-Geometry an ist.
		# Wenn nicht, könnten wir die Meshes ausblenden oder clear_surfaces machen.
		# Für den Moment lassen wir das Aufräumen mal weg, um es einfach zu halten.
		# Es ist ein Debug-Tool.
		return

	_draw_debug_vectors()


func _draw_debug_vectors():
	var mesh_instance: MeshInstance3D = get_node_or_null(mesh_node_path)
	if not is_instance_valid(mesh_instance) or not is_instance_valid(mesh_instance.mesh):
		if is_instance_valid(im_normals): im_normals.clear_surfaces()
		if is_instance_valid(im_tangents): im_tangents.clear_surfaces()
		if is_instance_valid(im_bitangents): im_bitangents.clear_surfaces()
		return

	var mesh: Mesh = mesh_instance.mesh
	var transform: Transform3D = mesh_instance.global_transform
	var basis: Basis = transform.basis # Für Richtungsvektoren

	if is_instance_valid(im_normals): im_normals.clear_surfaces()
	if is_instance_valid(im_tangents): im_tangents.clear_surfaces()
	if is_instance_valid(im_bitangents): im_bitangents.clear_surfaces()

	for surface_idx in range(mesh.get_surface_count()):
		if mesh.surface_get_primitive_type(surface_idx) != Mesh.PRIMITIVE_TRIANGLES:
			continue

		var arrays = mesh.surface_get_arrays(surface_idx)
		if not arrays or arrays.size() <= Mesh.ARRAY_VERTEX:
			continue

		var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var has_normals = arrays.size() > Mesh.ARRAY_NORMAL and arrays[Mesh.ARRAY_NORMAL] != null
		var has_tangents_data = arrays.size() > Mesh.ARRAY_TANGENT and arrays[Mesh.ARRAY_TANGENT] != null

		var normals_local: PackedVector3Array
		if has_normals: normals_local = arrays[Mesh.ARRAY_NORMAL]

		var tangents_raw_local: PackedFloat32Array
		if has_tangents_data: tangents_raw_local = arrays[Mesh.ARRAY_TANGENT]

		# Beginne Oberflächen für die ImmediateMeshes
		if show_normals and is_instance_valid(im_normals) and has_normals:
			im_normals.surface_begin(Mesh.PRIMITIVE_LINES)
		if show_tangents and is_instance_valid(im_tangents) and has_tangents_data:
			im_tangents.surface_begin(Mesh.PRIMITIVE_LINES)
		if show_bitangents and is_instance_valid(im_bitangents) and has_normals and has_tangents_data:
			im_bitangents.surface_begin(Mesh.PRIMITIVE_LINES)


		for i in range(vertices.size()):
			var v_local: Vector3 = vertices[i]
			var v_world: Vector3 = transform * v_local

			# Normale
			if show_normals and is_instance_valid(im_normals) and has_normals:
				if i < normals_local.size():
					var n_local: Vector3 = normals_local[i]
					var n_world: Vector3 = (basis * n_local).normalized()
					im_normals.surface_add_vertex(v_world)
					im_normals.surface_add_vertex(v_world + n_world * normal_length)

			# Tangente & Bitangente (nur wenn beide benötigt und Daten vorhanden)
			if (show_tangents or show_bitangents) and has_normals and has_tangents_data:
				if i < normals_local.size() and (i * 4 + 3) < tangents_raw_local.size():
					var n_local_for_tbn: Vector3 = normals_local[i]
					var t_local_vec4 = Vector4(tangents_raw_local[i*4+0], tangents_raw_local[i*4+1], tangents_raw_local[i*4+2], tangents_raw_local[i*4+3])
					var t_local = Vector3(t_local_vec4.x, t_local_vec4.y, t_local_vec4.z)
					var tangent_w_sign: float = t_local_vec4.w

					var n_world_for_tbn: Vector3 = (basis * n_local_for_tbn).normalized()
					var t_world: Vector3 = (basis * t_local).normalized() # Tangente

					if show_tangents and is_instance_valid(im_tangents):
						im_tangents.surface_add_vertex(v_world)
						im_tangents.surface_add_vertex(v_world + t_world * tangent_length)

					if show_bitangents and is_instance_valid(im_bitangents):
						# Gram-Schmidt Orthogonalisierung für Tangente bezüglich Normale (wie in TBN-Berechnung)
						var t_ortho_world = (t_world - n_world_for_tbn * t_world.dot(n_world_for_tbn)).normalized()
						var b_world: Vector3 = (n_world_for_tbn.cross(t_ortho_world) * tangent_w_sign).normalized() # Bitangente
						im_bitangents.surface_add_vertex(v_world)
						im_bitangents.surface_add_vertex(v_world + b_world * bitangent_length)

		# Beende Oberflächen
		if show_normals and is_instance_valid(im_normals) and has_normals: im_normals.surface_end()
		if show_tangents and is_instance_valid(im_tangents) and has_tangents_data: im_tangents.surface_end()
		if show_bitangents and is_instance_valid(im_bitangents) and has_normals and has_tangents_data: im_bitangents.surface_end()
