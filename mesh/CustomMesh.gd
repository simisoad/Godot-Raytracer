extends MeshInstance3D
class_name CustomMesh
const MAX_SHININESS: float = 64.0
var triangles: Array[MyTriangle]
var is_material_set: bool = false
@export var is_active: bool = true
@export var single_material: RaytracingMaterial = null
@export var surface_ray_materials: Array[RaytracingMaterial] = []

var is_single_material: bool = false

#func _ready():
	## Erstelle MyTriangle-Objekte aus dem Mesh
	#triangles = _create_triangles_from_mesh()

# Erstellt MyTriangle-Objekte aus dem Mesh
func create_triangles_from_mesh() -> Array[MyTriangle]:
	if mesh == null:
		printerr("CustomMesh hat kein Mesh!")
		return []
	
	if surface_ray_materials.is_empty():
		is_single_material = true
	else:
		is_single_material = false # eigentlich unnötig...

	if single_material == null and is_single_material:
		printerr("Versuch, Dreiecke ohne gültiges RaytracingMaterial zu erstellen!")
		 # Erstelle ein Fallback-Material, um Absturz zu vermeiden
		single_material = RaytracingMaterial.new()
		single_material.color = Color.MAGENTA # Sichtbares Zeichen für Fehler)
		single_material.call_deferred("_update_image_references")
	
	var transform_matrix: Transform3D = global_transform
	var normal_matrix: Basis = transform_matrix.basis.orthonormalized().inverse().transposed() # Für Normalen/Tangenten
	if transform_matrix.basis.determinant() < 0:
		print("Warnung: Negatives Transform, mögliche Spiegelung!")
	# Wichtig: Stelle sicher, dass triangles initialisiert ist
	if triangles == null:
		triangles = [] # Initialisiere hier, falls nicht im _ready oder anderswo geschehen
	else:
		triangles.clear() # Leere das Array, falls die Funktion erneut aufgerufen wird
	
	# --- NEU: Iteriere über Surfaces des Meshes ---
	for surface_idx in range(mesh.get_surface_count()):

		if mesh.surface_get_primitive_type(surface_idx) != Mesh.PRIMITIVE_TRIANGLES:
			continue
		
		var current_surface_material: RaytracingMaterial
		
		if surface_idx < surface_ray_materials.size() and is_instance_valid(surface_ray_materials[surface_idx]):
			current_surface_material = surface_ray_materials[surface_idx]
		elif is_instance_valid(single_material):
			current_surface_material = single_material

		var arrays: Array = mesh.surface_get_arrays(surface_idx)
		
		# Prüfen, ob die notwendigen Arrays vorhanden sind
		if not arrays or arrays.size() <= Mesh.ARRAY_VERTEX:
			printerr("Surface %d hat keine Vertex-Daten!" % surface_idx)
			continue
			
		var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var normals: PackedVector3Array # Wird für TBN-Matrix gebraucht
		if arrays.size() > Mesh.ARRAY_NORMAL and arrays[Mesh.ARRAY_NORMAL] != null:
			normals = arrays[Mesh.ARRAY_NORMAL]
		else:
			printerr("FEHLER: Surface %d hat keine Normalen! Nicht verarbeitbar." % surface_idx)
			# Ohne Normalen können wir nicht sinnvoll rendern.
			continue # Überspringe dieses Surface
			
		# UVs holen (Prüfen!)
		var uvs: PackedVector2Array
		if arrays.size() > Mesh.ARRAY_TEX_UV and arrays[Mesh.ARRAY_TEX_UV] != null:
			uvs = arrays[Mesh.ARRAY_TEX_UV]
		else:
			printerr("FEHLER: Surface %d hat keine UVs! Normal Mapping nicht möglich." % surface_idx)
			# Ohne UVs kein Normal Mapping. Du könntest ohne weiter machen, aber TBN wird fehlschlagen.
			continue # Überspringe dieses Surface
			
		# Tangenten holen (Prüfen!)
		var tangents: PackedFloat32Array
		var has_tangents: bool = false # Flag, um zu wissen, ob wir TBN bauen können
		if arrays.size() > Mesh.ARRAY_TANGENT and arrays[Mesh.ARRAY_TANGENT] != null:
			tangents = arrays[Mesh.ARRAY_TANGENT]
			if tangents.size() >= vertices.size() * 4: # Prüfe, ob genug Daten da sind (4 floats pro vertex)
				has_tangents = true
			else:
				printerr("WARNUNG: Surface %d Tangenten-Array hat falsche Größe (%d erwartet, %d gefunden)." % [surface_idx, vertices.size()*4, tangents.size()])
				 # Behandle als fehlend

		if not has_tangents:
			printerr("WARNUNG: Surface %d hat keine Tangenten! Normal Mapping wird deaktiviert (verwende Standard-Normale)." % surface_idx)
			 # Erzeuge Dummy-Tangenten, damit der Code nicht crasht,
			 # aber die TBN-Matrix wird dann nicht korrekt sein oder muss Fallback nutzen.
			tangents = PackedFloat32Array()
			tangents.resize(vertices.size() * 4)
			 # Fülle mit einem Standardwert, z.B. X-Achse
			for v_idx in range(vertices.size()):
				tangents[v_idx * 4 + 0] = 1.0 # x
				tangents[v_idx * 4 + 1] = 0.0 # y
				tangents[v_idx * 4 + 2] = 0.0 # z
				tangents[v_idx * 4 + 3] = 1.0 # w (bitangent sign)
		
		var indices: PackedInt32Array = arrays.get(Mesh.ARRAY_INDEX) # Sicherer Zugriff
		if indices == null or indices.is_empty(): # Non-indexed Mesh
			indices.resize(vertices.size())
			for i in range(vertices.size()): indices[i] = i
		if indices.size() % 3 != 0: continue
			
		for i in range(0, indices.size(), 3):
			var idx_v0: int = indices[i]
			var idx_v1: int = indices[i+1]
			var idx_v2: int = indices[i+2]
			
			if idx_v0 >= vertices.size() or idx_v1 >= vertices.size() or idx_v2 >= vertices.size(): continue

			var v0_world: Vector3 = transform_matrix * vertices[idx_v0]
			var v1_world_orig: Vector3 = transform_matrix * vertices[idx_v1]
			var v2_world_orig: Vector3 = transform_matrix * vertices[idx_v2]
			
			var uv0_raw: Vector2 = uvs[idx_v0]
			var uv1_raw_orig: Vector2 = uvs[idx_v1]
			var uv2_raw_orig: Vector2 = uvs[idx_v2]
			
			#Temporäre Debug-Ausgabe (nur für wenige Dreiecke, um die Konsole nicht zu fluten)
			#if surface_idx == 0 and i < 9:  #z.B. die ersten 3 Dreiecke des ersten Surfaces
				#print("CustomMesh - Raw UVs from Mesh: ", uv0_raw, uv1_raw_orig, uv2_raw_orig)
			# --- NEU: Tangenten für dieses Dreieck holen ---
			# Jeder Tangent besteht aus 4 Floats (x, y, z, w). 'w' ist für die Bitangenten-Richtung.
			if (idx_v0 * 4 + 3) >= tangents.size() or \
				(idx_v1 * 4 + 3) >= tangents.size() or \
				(idx_v2 * 4 + 3) >= tangents.size():
				printerr("Ungültiger Tangenten-Index!")
				continue # Überspringe dieses Dreieck
				
			# Tangenten holen (aus dem (ggf. Dummy-) Array)
			var t0_vec4 = Vector4(tangents[idx_v0*4+0], tangents[idx_v0*4+1], tangents[idx_v0*4+2], tangents[idx_v0*4+3])
			var t1_vec4 = Vector4(tangents[idx_v1*4+0], tangents[idx_v1*4+1], tangents[idx_v1*4+2], tangents[idx_v1*4+3])
			var t2_vec4 = Vector4(tangents[idx_v2*4+0], tangents[idx_v2*4+1], tangents[idx_v2*4+2], tangents[idx_v2*4+3])
			
			# Transformieren (normal_matrix ist Basis, keine Translation)
			var t0_world: Vector3 = (normal_matrix * Vector3(t0_vec4.x, t0_vec4.y, t0_vec4.z)).normalized()
			var t1_world_orig: Vector3 = (normal_matrix * Vector3(t1_vec4.x, t1_vec4.y, t1_vec4.z)).normalized()
			var t2_world_orig: Vector3 = (normal_matrix * Vector3(t2_vec4.x, t2_vec4.y, t2_vec4.z)).normalized()
			
			# Bitangenten-Zeichen ('w'-Komponente) speichern
			var t0_w: float = t0_vec4.w
			var t1_w_orig: float = t1_vec4.w
			var t2_w_orig: float = t2_vec4.w
			
			# Hole die Original-Normalen (transformiert)
			var n0_world: Vector3 = (normal_matrix * normals[idx_v0]).normalized()
			var n1_world_orig: Vector3 = (normal_matrix * normals[idx_v1]).normalized()
			var n2_world_orig: Vector3 = (normal_matrix * normals[idx_v2]).normalized()
			# Dreieck erstellen
			var triangle: MyTriangle = MyTriangle.from_vertices_uv_tangents(
				v0_world, v1_world_orig, v2_world_orig,
				uv0_raw, uv1_raw_orig, uv2_raw_orig,
				t0_world, t1_world_orig, t2_world_orig,
				t0_w, t1_w_orig, t2_w_orig,
				current_surface_material
			)
			# Dreieck erstellen
			#var triangle: MyTriangle = MyTriangle.from_vertices_uv_tangents(
				#v0_world, v2_world_orig, v1_world_orig,
				#uv0_raw, uv2_raw_orig, uv1_raw_orig,
				#t0_world, t2_world_orig, t1_world_orig,
				#t0_w, t2_w_orig, t1_w_orig,
				#current_surface_material
			#)
			
			triangle.mesh_origin = get_name()
			
			var p0: Vector3 = triangle.vertex01
			var p1: Vector3 = triangle.vertex02
			var p2: Vector3 = triangle.vertex03
			
			var edge_0_ccw = p1 - p0
			var edge_1_ccw = p2 - p0
			var normal_ccw = edge_1_ccw.cross(edge_0_ccw)
						# Normale für TBN.
			triangle.vertex01_normal = n0_world
			triangle.vertex02_normal = n1_world_orig
			triangle.vertex03_normal = n2_world_orig
			
			if triangle.vertex01_normal.dot(normal_ccw) < 0:
				print("Transform determinant: ", transform_matrix.basis.determinant())
				print("Face normal: ", normal_ccw.normalized(), " Vertex normal: ", triangle.vertex01_normal)
				print("Dot product: ", triangle.vertex01_normal.dot(normal_ccw.normalized()))
				print("Name: %s WARNUNG: Vertex-Normale und CCW-Wicklung scheinen inkonsistent für ein Dreieck!" % triangle.mesh_origin)

			self.triangles.append(triangle)

	print("triangles.size: ", triangles.size())
	return triangles
