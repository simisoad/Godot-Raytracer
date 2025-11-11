# plugin.gd
@tool
extends EditorPlugin

var importer: EditorImportPlugin

func _enter_tree():
	# Statically laden und instanziieren
	importer = preload("res://addons/glTFImporter/custom_gltf_importer.gd").new()
	add_import_plugin(importer)
	print("[glTF Auto-Mesh Saver] Importer registered")

func _exit_tree():
	# Beim Deaktivieren wieder abmelden
	remove_import_plugin(importer)
	print("[glTF Auto-Mesh Saver] Importer unregistered")
