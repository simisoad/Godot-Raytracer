extends EditorImportPlugin

func _get_importer_name() -> String:
	return "gltf_to_res"

func _get_visible_name() -> String:
	return "glTF → .res Mesh"

func _get_recognized_extensions() -> PackedStringArray:
	return ["glb", "gltf"]

func _get_priority() -> float:
	return 1.0   # höher als 0

func _get_resource_type() -> String:
	return "Mesh"

func _get_save_extension() -> String:
	return "res"

func _get_preset_count() -> int:
	return 1

func _get_preset_name(idx: int) -> String:
	return "Default"

func _import(source_file: String, save_path: String, options: Dictionary, platform_variants: Array, gen_files: Array) -> Error:
	# 1) Szene laden & instanziieren
	var scene_res = ResourceLoader.load(source_file) as PackedScene
	if not scene_res:
		print("not scene_res")
		return ERR_CANT_OPEN
	var inst = scene_res.instantiate()

	# 2) rekursiv erstes MeshInstance3D finden
	var mesh_instance: MeshInstance3D = _find_first_mesh_instance(inst)
	print(mesh_instance)
	if mesh_instance and mesh_instance.mesh:
		var base: String = source_file.get_file().get_basename()
		print("base: ", base)
		var dir: String  = source_file.get_base_dir()
		print("dir: ", dir)
		var out: String  = (dir + "/" + base + ".res")
		print("out: ", out)
		print("→ Exporting mesh to: ", out)
		if ResourceSaver.save(mesh_instance.mesh, out) == OK:
			gen_files.append(out)
		else:
			print("Could not save mesh to ", out)
	else:
		print("No MeshInstance3D found in ", source_file)
	return OK

func _find_first_mesh_instance(root: Node) -> MeshInstance3D:
	if root is MeshInstance3D:
		return root
	for child in root.get_children():
		var found = _find_first_mesh_instance(child)
		print(found)
		if found:
			return found
	return null
