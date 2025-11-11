# SceneDataManager.gd
class_name SceneDataManager
extends Node # Oder Object

# --- Eingaben, die diese Klasse benötigt ---
var editor_camera: Camera3D
var scene_root_node: Node3D # Dein "%3DOrigin"
var meshes_node: Node3D     # Dein "%Meshes"
var spheres_node: Node3D    # Dein "%Spheres"

# Materialien, die direkt geladen werden (könnten auch hier als Member sein oder übergeben werden)
var mat_gold: RaytracingMaterial
var mat_concrete: RaytracingMaterial
var mat_glas: RaytracingMaterial
var mat_fallback: RaytracingMaterial

# --- Ausgaben dieser Klasse ---
var all_materials_list: Array[Resource] = []
var material_to_index_map: Dictionary = {} # Wird intern verwendet, muss aber ggf. initialisiert werden

var all_gdscript_triangles: Array[MyTriangle] = []
var lights_data_for_cpp: Array[Dictionary] = []
var spheres_data_for_cpp: Array[Dictionary] = []
var cpp_bvh_root_ref: RefCounted = null

# Zeitmessungsvariablen (optional hier, oder extern lassen)
var time_log_data: Dictionary = {
	"create_triangles_ms": 0.0,
	"bvh_build_ms": 0.0,
	"bvh_convert_ms": 0.0,
	"polygon_count": 0
}


func _init(p_editor_camera: Camera3D, p_scene_root: Node3D, p_meshes: Node3D, p_spheres: Node3D,
	p_mat_gold: RaytracingMaterial, p_mat_concrete: RaytracingMaterial, p_mat_glas: RaytracingMaterial, p_mat_fallback: RaytracingMaterial):
	editor_camera = p_editor_camera
	scene_root_node = p_scene_root
	meshes_node = p_meshes
	spheres_node = p_spheres
	mat_gold = p_mat_gold
	mat_concrete = p_mat_concrete
	mat_glas = p_mat_glas
	mat_fallback = p_mat_fallback

	# Fallback-Material initialisieren und registrieren
	mat_fallback.color = Color.DARK_GRAY
	mat_fallback.roughness = 0.8
	_register_material(mat_fallback)


func prepare_scene_for_rendering() -> void:
	# 1. Szene transformieren (basierend auf Editor-Kamera)
	_transform_scene_to_camera_view()

	# 2. Lichter sammeln
	_collect_lights()

	# 3. Materialien und Dreiecke von CustomMeshes sammeln
	_collect_mesh_triangles_and_materials()

	# 4. Kugeln sammeln
	_collect_spheres()

	# 5. Image-Referenzen in Materialien aktualisieren
	_update_material_image_references()

	# 6. GDScript BVH bauen und zu C++ konvertieren
	_build_and_convert_bvh()

	# Optional: Ursprüngliche Transformation des Szene-Roots wiederherstellen,
	# falls dies außerhalb dieser Klasse gewünscht ist.
	# Für den Raytracer ist es aber besser, wenn die Szene transformiert bleibt.


func _transform_scene_to_camera_view() -> void:
	var editor_cam_transform: Transform3D = editor_camera.global_transform
	var view_matrix: Transform3D = editor_cam_transform.affine_inverse()
	scene_root_node.global_transform = view_matrix
	print("Determinante der editor_camera.global_transform.basis: ", editor_camera.global_transform.basis.determinant())
	# Wichtig: Gib Godot Zeit, die global_transforms der Kinder zu aktualisieren.
	# Dies ist kritisch, wenn _collect_lights etc. sofort danach aufgerufen werden.
	# Eine Möglichkeit ist, dass der Aufrufer von prepare_scene_for_rendering()
	# ein `await get_tree().process_frame` macht, oder wir tun es hier.
	# Da dies aber eine Utility-Klasse ist, ist es besser, wenn der Aufrufer das Timing managed.


func _register_material(material_resource: RaytracingMaterial) -> int:
	# Deine bestehende _register_material Logik hier
	if material_resource == null:
		printerr("SceneDataManager: Versuch, ein null-Material zu registrieren!")
		if mat_fallback != null:
			if not material_to_index_map.has(mat_fallback):
				var fallback_idx = all_materials_list.size()
				all_materials_list.append(mat_fallback)
				material_to_index_map[mat_fallback] = fallback_idx
				print("SceneDataManager: Fallback-Material registriert mit Index: ", fallback_idx)
				return fallback_idx
			else:
				return material_to_index_map[mat_fallback]
		return -1

	if not material_to_index_map.has(material_resource):
		var new_idx = all_materials_list.size()
		all_materials_list.append(material_resource)
		material_to_index_map[material_resource] = new_idx
		var path_info = material_resource.resource_path if material_resource.resource_path else "In-Memory/Procedural"
		print("SceneDataManager: Neues Material registriert: ", path_info, " -> Index: ", new_idx)
		return new_idx
	else:
		return material_to_index_map[material_resource]


func _collect_lights() -> void:
	lights_data_for_cpp.clear()
	for child in scene_root_node.get_children(): # Annahme: Lichter sind direkte Kinder des transformierten Roots
		if child is OmniLight3D:
			var omni_light: OmniLight3D = child
			var light_dict_for_cpp: Dictionary = {
				"position": omni_light.global_position, # Ist jetzt transformiert
				"color": Color(omni_light.light_color),
				"intensity": omni_light.light_energy,
				"size": omni_light.light_size,
				"samples": omni_light.omni_range, 
				"attenuation_constant": omni_light.omni_attenuation,
				"attenuation_linear": omni_light.light_indirect_energy,
				"attenuation_quadratic": omni_light.light_volumetric_fog_energy
			}
			lights_data_for_cpp.append(light_dict_for_cpp)
	print("SceneDataManager: %d Lichter gesammelt." % lights_data_for_cpp.size())


func _collect_mesh_triangles_and_materials() -> void:
	all_gdscript_triangles.clear() # Materialien werden in _register_material hinzugefügt, Map bleibt bestehen

	var start_time = Time.get_ticks_msec()
	print("SceneDataManager: Sammle Dreiecke und Materialien von CustomMeshes...")
	for mesh_node in meshes_node.get_children(): # meshes_node ist Kind von scene_root_node
		if mesh_node is CustomMesh:
			var custom_mesh: CustomMesh = mesh_node
			if custom_mesh.is_active:
				#var current_material = custom_mesh.single_material if custom_mesh.single_material else mat_fallback
				#var mat_idx = _register_material(current_material)
				if is_instance_valid(custom_mesh.single_material) and custom_mesh.is_single_material:
					_register_material(custom_mesh.single_material)
				custom_mesh.create_triangles_from_mesh() # Nutzt jetzt die transformierte global_transform
				
				for tri in custom_mesh.triangles:
					var mat_idx = _register_material(tri.material if is_instance_valid(tri.material) else mat_fallback)
					tri.material_index_in_scene = mat_idx
					tri.original_index_in_scene = all_gdscript_triangles.size()
					all_gdscript_triangles.append(tri)
	
	time_log_data.create_triangles_ms = Time.get_ticks_msec() - start_time
	time_log_data.polygon_count = all_gdscript_triangles.size()
	print("SceneDataManager: %d Dreiecke von Meshes gesammelt in %.2fms." % [time_log_data.polygon_count, time_log_data.create_triangles_ms])


func _collect_spheres() -> void:
	spheres_data_for_cpp.clear()
	print("SceneDataManager: Verarbeite Kugel-Materialien und -Positionen...")
	for sphere_node_child in spheres_node.get_children(): # spheres_node ist Kind von scene_root_node
		if sphere_node_child is RayTracerSphere: # Deine benutzerdefinierte Kugelklasse
			var rt_sphere: RayTracerSphere = sphere_node_child
			if rt_sphere.is_active:
				var mat_idx = _register_material(rt_sphere.material if rt_sphere.material else mat_fallback)
				spheres_data_for_cpp.append({
					"center": rt_sphere.global_position, # Ist jetzt transformiert
					"radius": rt_sphere.mesh.radius, # Annahme: RayTracerSphere hat ein Mesh
					"material_index": mat_idx
				})
	print("SceneDataManager: %d Kugeln gesammelt." % spheres_data_for_cpp.size())


func _update_material_image_references() -> void:
	print("SceneDataManager: Aktualisiere Image-Referenzen für %d Materialien..." % all_materials_list.size())
	for mat_resource in all_materials_list:
		if mat_resource is RaytracingMaterial:
			mat_resource._update_image_references()
	print("SceneDataManager: Image-Referenzen aktualisiert.")


func _build_and_convert_bvh() -> void:
	var gdscript_bvh_root: BVHNode = null
	var bvh_builder = null
	
	if not all_gdscript_triangles.is_empty():
		print("SceneDataManager: Starte GDScript BVH-Bau...")
		var start_time = Time.get_ticks_msec()
		bvh_builder = BVH.new(all_gdscript_triangles.duplicate(true)) # Wichtig: duplicate für SAH
		bvh_builder
		gdscript_bvh_root = bvh_builder.root
		time_log_data.bvh_build_ms = Time.get_ticks_msec() - start_time
		print("SceneDataManager: GDScript BVH fertig in %.2fms." % time_log_data.bvh_build_ms)

		if gdscript_bvh_root != null and bvh_builder.has_method("convert_gdscript_bvh_to_cpp_bvh"):
			print("SceneDataManager: Konvertiere GDScript BVH zu C++ BVH...")
			start_time = Time.get_ticks_msec()
			cpp_bvh_root_ref = bvh_builder.convert_gdscript_bvh_to_cpp_bvh(gdscript_bvh_root)
			if cpp_bvh_root_ref == null:
				printerr("SceneDataManager: cpp_bvh_root_ref is NULL after conversion!")
			elif not cpp_bvh_root_ref is BVHNodeCPP:
				printerr("SceneDataManager: cpp_bvh_root_ref is NOT a BVHNodeCPP instance! Type: ", typeof(cpp_bvh_root_ref))
			else:
				print("SceneDataManager: cpp_bvh_root_ref seems valid. Is leaf? ", cpp_bvh_root_ref.is_leaf(), " Children: ", cpp_bvh_root_ref.get_children().size(), " Tris: ", cpp_bvh_root_ref.get_triangles().size())
				if not cpp_bvh_root_ref.get_triangles().is_empty(): # Wenn Root ein Blatt ist
					print("  Root leaf triangles data example: ", cpp_bvh_root_ref.get_triangles()[0])			
			time_log_data.bvh_convert_ms = Time.get_ticks_msec() - start_time
			print("SceneDataManager: C++ BVH Konvertierung fertig in %.2fms." % time_log_data.bvh_convert_ms)
			if cpp_bvh_root_ref == null:
				printerr("SceneDataManager FEHLER: C++ BVH-Wurzel ist null nach Konvertierung!")
		else:
			printerr("SceneDataManager FEHLER: BVH-Objekt hat keine Methode 'convert_gdscript_bvh_to_cpp_bvh' oder GDScript BVH ist null.")
	else:
		print("SceneDataManager: Keine Dreiecke für BVH-Bau vorhanden.")
