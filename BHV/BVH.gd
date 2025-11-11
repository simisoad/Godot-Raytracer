class_name BVH

const BINS := 128
const MAX_BVH_BUILD_DEPTH := 32 # Oder 64, experimentiere damit

var max_threads: int = min(OS.get_processor_count(), OS.get_processor_count()-1)  # Reduziere Threads für Stabilität
var root: BVHNode
var results_mutex := Mutex.new()
var best_cost: float = INF
var best_axis: int = 0
var best_split: int = 0 # best_split ist die ANZAHL der Dreiecke im linken Kind

var BHV_Triangles: int

func _init(triangles: Array):
	self.root = build_bvh(triangles)

func build_bvh(triangles: Array, depth: int = 0) -> BVHNode:
	var node: BVHNode = BVHNode.new()
	if triangles.is_empty():
		return null

	# --- NEU: Überprüfung der maximalen Rekursionstiefe ---
	if depth > MAX_BVH_BUILD_DEPTH:
		print("WARNUNG: MAX_BVH_BUILD_DEPTH (%d) erreicht bei %d Dreiecken. Erstelle Blattknoten." % [MAX_BVH_BUILD_DEPTH, triangles.size()])
		node.aabb = calculate_aabb(triangles) # AABB trotzdem berechnen
		node.triangles = triangles
		return node
	# --- Ende Tiefenprüfung ---

	node.aabb = calculate_aabb(triangles)

	if triangles.size() <= 8: # Basisfall: Blattknoten erstellen
		node.triangles = triangles
		return node

	# --- SAH-Split-Logik (best_axis und best_split werden hier gesetzt) ---
	# Wichtig: best_cost, best_axis, best_split sind Klassenvariablen und werden
	# von _find_best_split_... modifiziert. Das ist okay, solange der Mutex
	# in _calculate_best_split_for_axis korrekt verwendet wird (was er tut).
	if triangles.size() < 100: # Schwellenwert für Single-Thread ist gut
		_find_best_split_single_thread(triangles, depth)
	else:
		_find_best_split_multi_thread(triangles, depth)
	# Nach diesen Aufrufen sollten best_axis und best_split die optimalen Werte (oder ihre Defaults) haben.

	# --- NEU: Fallback-Logik für den Split ---
	var mid: int
	var use_sah_split: bool = true

	# Prüfe, ob SAH einen gültigen Split gefunden hat.
	# best_split ist die Anzahl der Dreiecke, die links landen sollen.
	if best_split <= 0 or best_split >= triangles.size():
		use_sah_split = false
		#print("WARNUNG (Tiefe %d): SAH fand keinen gültigen Split (best_split=%d für %d Dreiecke). Verwende Fallback-Split." % [depth, best_split, triangles.size()])
		
		# Fallback-Strategie: Teile entlang der längsten Achse der AABB des Knotens in der Mitte.
		var longest_axis_idx: int = node.aabb.get_longest_axis_index()
		# Sortiere Dreiecke entlang dieser Achse (nur für den Split, SAH-Sortierung ist schon passiert)
		triangles.sort_custom(func(a, b): return a.centroid[longest_axis_idx] < b.centroid[longest_axis_idx])
		
		mid = triangles.size() / 2
		
		# Zusätzliche Sicherung für den Fallback-Split, um Endlosschleifen zu vermeiden,
		# wenn alle Centroiden identisch sind oder size=1.
		if triangles.size() > 1: # Nur splitten, wenn mehr als ein Dreieck vorhanden ist
			if mid == 0:
				mid = 1 # Mindestens ein Dreieck links, wenn möglich
			elif mid == triangles.size():
				mid = triangles.size() - 1 # Mindestens ein Dreieck rechts, wenn möglich
		else: # Nur ein Dreieck übrig nach Sortierung oder ursprünglich -> sollte ein Blatt sein
			print("WARNUNG (Tiefe %d): Fallback-Split hat nur <=1 Dreieck, mache Blatt." % depth)
			node.triangles = triangles # Mache es zu einem Blatt
			return node
			
		# Wenn mid immer noch ungültig ist (z.B. triangles.size() war 0 oder 1 und wurde nicht oben abgefangen),
		# was hier nicht passieren sollte, wenn triangles.size() > 1.
		if mid <= 0 or mid >= triangles.size():
			print("FEHLER (Tiefe %d): Fallback-Split resultierte in ungültigem mid (%d). Mache Blatt mit %d Dreiecken." % [depth, mid, triangles.size()])
			node.triangles = triangles
			return node
	else:
		# SAH hat einen gültigen Split gefunden. Sortiere entlang best_axis.
		triangles.sort_custom(func(a, b): return a.centroid[best_axis] < b.centroid[best_axis])
		mid = best_split # best_split ist die Anzahl der Elemente, die links sein sollen.
						# clamp ist hier nicht mehr nötig, da wir oben schon prüfen.
						# mid = clamp(best_split, 1, triangles.size() - 1) # Diese Zeile war gut als zusätzliche Sicherheit.
						# Aber wenn best_split schon <=0 oder >= triangles.size(), greift der Fallback.
						# Wenn best_split z.B. 1 ist und triangles.size() 2 ist, ist clamp(1,1,1) = 1, was ok ist.
	# --- Ende Fallback-Logik ---

	# Rekursive Aufrufe für Kindknoten
	# Wichtig: Übergebe depth + 1
	node.left = build_bvh(triangles.slice(0, mid), depth + 1)
	node.right = build_bvh(triangles.slice(mid), depth + 1) # Slice von mid bis Ende

	return node

func _find_best_split_single_thread(triangles: Array, depth: int):
	best_cost = INF
	best_axis = 0
	best_split = 0
	
	for axis in 3:
		_calculate_best_split_for_axis(axis, triangles.duplicate(true), depth)

func _find_best_split_multi_thread(triangles: Array, depth: int):
	var threads: Array[Thread] = []
	best_cost = INF
	best_axis = 0
	best_split = 0
	
	for axis in 3:
		var thread: Thread = Thread.new()
		thread.start(
			_calculate_best_split_for_axis.bind(axis, triangles.duplicate(true), depth)
		)
		threads.append(thread)
	
	for thread in threads:
		thread.wait_to_finish()

func _calculate_best_split_for_axis(axis: int, triangles: Array, depth: int) -> void:
	if triangles.is_empty():
		return

	triangles.sort_custom(func(a, b): return a.centroid[axis] < b.centroid[axis])

	# Berechne die AABB des gesamten Knotens *dieser Achse* für die Normalisierung
	var node_aabb_axis: AABB = AABB()
	for tri in triangles:
		node_aabb_axis = node_aabb_axis.merge(tri.get_aabb())

	# Schutz gegen degenerierte Fälle (alle Dreiecke an der gleichen Position auf der Achse)
	if node_aabb_axis.size[axis] < 0.0001:
		# Wenn die Ausdehnung auf dieser Achse winzig ist,
		# macht Binning/Splitting hier wenig Sinn.
		# Wir könnten hier einfach einen Mittel-Split machen oder returnen.
		# Fürs Erste returnen wir, um den komplexen Fall zu vermeiden.
		# Eine Alternative wäre: mid = triangles.size() / 2 und diesen Split 
		# mit einer Standardkosten (z.B. node_aabb_axis.get_surface_area() * triangles.size())
		# zu bewerten und im Mutex zu speichern, falls er besser ist als bisherige Achsen.
		# Aber oft ist es besser, eine andere Achse zu wählen.
		return

	# --- Binning-Logik ---
	var bin_aabbs: Array[AABB] = []
	var bin_counts: Array[int] = []
	bin_aabbs.resize(BINS)
	bin_counts.resize(BINS)

	# *** NEU: Initialisiere mit Standard-AABB ***
	for i in BINS:
		bin_aabbs[i] = AABB() # Standard-AABB bei (0,0,0), Größe (0,0,0)
		bin_counts[i] = 0

	var min_val = triangles[0].centroid[axis]
	# Kleiner Offset, um sicherzustellen, dass das letzte Element im letzten Bin landet
	var range_val = node_aabb_axis.end[axis] - node_aabb_axis.position[axis]
	var scale_factor = BINS / range_val

# *** NEU: Füge Gültigkeitsprüfung und spezielle Erstzuweisung hinzu ***
	for tri in triangles:
		var bin_idx = clamp(
			floor((tri.centroid[axis] - node_aabb_axis.position[axis]) * scale_factor),
			0,
			BINS - 1
		)
		
		var tri_aabb = tri.get_aabb()
		# Überspringe Dreiecke mit ungültiger AABB (sehr unwahrscheinlich, aber sicher ist sicher)
		if tri_aabb.size.x < 0 or tri_aabb.size.y < 0 or tri_aabb.size.z < 0:
			printerr("Warnung: Überspringe Dreieck mit ungültiger AABB in Binning.")
			continue

		# Wenn dies das erste Dreieck für diesen Bin ist, weise die AABB direkt zu.
		if bin_counts[bin_idx] == 0:
			bin_aabbs[bin_idx] = tri_aabb
		else:
			# Nur mergen, wenn die bestehende bin_aabb gültig ist
			if bin_aabbs[bin_idx].has_volume(): # Sicherer Check als nur size >= 0
				bin_aabbs[bin_idx] = bin_aabbs[bin_idx].merge(tri_aabb)
			else:
				 # Wenn die bestehende AABB ungültig war, ersetze sie (sollte nicht passieren nach obiger Logik, aber doppelt sicher)
				bin_aabbs[bin_idx] = tri_aabb

		bin_counts[bin_idx] += 1

	# --- Kumulative Kosten berechnen ---
	# Wir brauchen kumulierte Zählungen UND kumulierte AABBs von links und rechts

	# --- Kumulative Kosten berechnen ---
	var left_counts: Array[int] = []
	var left_aabbs: Array[AABB] = []
	left_counts.resize(BINS)
	left_aabbs.resize(BINS)
	# left_counts.fill(0) # Nicht nötig, da Standardwert 0 ist

	var right_counts: Array[int] = []
	var right_aabbs: Array[AABB] = []
	right_counts.resize(BINS)
	right_aabbs.resize(BINS)
	# right_counts.fill(0) # Nicht nötig

	# Von Links nach Rechts
	var current_left_count = 0
	# *** NEU: Initialisierung mit Standard-AABB und Flag ***
	var current_left_aabb = AABB()
	var left_aabb_initialized = false
	for i in BINS:
		var count_in_bin = bin_counts[i] # Kopie für Lesbarkeit
		current_left_count += count_in_bin
		left_counts[i] = current_left_count

		# Nur AABB updaten, wenn der Bin nicht leer ist UND eine gültige AABB hat
		if count_in_bin > 0 and bin_aabbs[i].has_volume():
			if not left_aabb_initialized:
				# Erster gültiger Bin: AABB direkt zuweisen
				current_left_aabb = bin_aabbs[i]
				left_aabb_initialized = true
			else:
				# Weitere gültige Bins: Mergen
				current_left_aabb = current_left_aabb.merge(bin_aabbs[i])
		
		# Speichere die (potenziell aktualisierte) kumulative AABB
		left_aabbs[i] = current_left_aabb
			
	# Von Rechts nach Links
	var current_right_count = 0
	# *** NEU: Initialisierung mit Standard-AABB und Flag ***
	var current_right_aabb = AABB()
	var right_aabb_initialized = false
	for i in range(BINS - 1, -1, -1):
		var count_in_bin = bin_counts[i] # Kopie für Lesbarkeit
		current_right_count += count_in_bin
		right_counts[i] = current_right_count
		
		# Nur AABB updaten, wenn der Bin nicht leer ist UND eine gültige AABB hat
		if count_in_bin > 0 and bin_aabbs[i].has_volume():
			if not right_aabb_initialized:
				# Erster gültiger Bin (von rechts): AABB direkt zuweisen
				current_right_aabb = bin_aabbs[i]
				right_aabb_initialized = true
			else:
				# Weitere gültige Bins: Mergen
				current_right_aabb = current_right_aabb.merge(bin_aabbs[i])
		
		# Speichere die (potenziell aktualisierte) kumulative AABB
		right_aabbs[i] = current_right_aabb

	# --- Besten Split finden ---
	var local_best_cost = INF
	var local_best_split_pos = 0 # Position des Splits (Anzahl Elemente links)

	# Iteriere über mögliche Split-Punkte (zwischen den Bins)
	for i in range(1, BINS):
		var count_left = left_counts[i - 1]
		var count_right = right_counts[i]
		
		# Überspringe Splits, die keine Objekte auf einer Seite hätten
		if count_left == 0 or count_right == 0:
			continue

		var aabb_left = left_aabbs[i - 1]
		var aabb_right = right_aabbs[i]
		
		# Berechne die Kosten für diesen Split
		# Optional: Füge eine Traversierungskosten-Konstante hinzu (oft vernachlässigt oder 1)
		var cost = (calculate_aabb_area(aabb_left) * count_left +
			calculate_aabb_area(aabb_right) * count_right)

		if cost < local_best_cost:
			local_best_cost = cost
			local_best_split_pos = count_left # Die Anzahl der Elemente im linken Teil

	# --- Ergebnisse sichern (Mutex benötigt!) ---
	results_mutex.lock()
	# Wichtig: Prüfe erneut, da andere Threads gleichzeitig laufen könnten!
	if local_best_cost < best_cost:
		best_cost = local_best_cost
		best_axis = axis
		# `local_best_split_pos` ist die Anzahl der Dreiecke, die nach dem Sortieren
		# auf dieser Achse im linken Knoten landen sollen.
		best_split = local_best_split_pos
	results_mutex.unlock()

func calculate_aabb(triangles: Array) -> AABB:
	if triangles.is_empty(): # Sollte nicht passieren, wenn build_bvh es prüft, aber sicher ist sicher
		printerr("FEHLER: calculate_aabb wurde mit leerem Dreiecksarray aufgerufen!")
		return AABB() # Leere AABB zurückgeben

	var aabb = triangles[0].get_aabb() # Der Fehler trat hier auf.
									  # Wenn triangles[0] hier crasht, war triangles leer.
	for i in range(1, triangles.size()): # Starte bei 1, da das erste schon genommen wurde
		aabb = aabb.merge(triangles[i].get_aabb())
	return aabb
	
func calculate_aabb_area(aabb: AABB) -> float:
	# Verwende has_volume() für eine robustere Prüfung
	if not aabb.has_volume():
		return 0.0
	var size = aabb.size
	return 2.0 * (size.x * size.y + size.x * size.z + size.y * size.z)
	
func calculate_bvh_depth(node: BVHNode) -> int:
	if node == null || node.is_leaf():
		return 1
	return 1 + max(
		calculate_bvh_depth(node.left),
		calculate_bvh_depth(node.right)
	)

func count_bvh_nodes(node: BVHNode) -> int:
	if node == null:
		return 0
	if node.is_leaf():
		return 1
	return 1 + count_bvh_nodes(node.left) + count_bvh_nodes(node.right)
# Datei: BVH.gd.txt

# Konvertiert einen GDScript BVHNode Baum in einen C++ BVHNodeCPP Baum
func convert_gdscript_bvh_to_cpp_bvh(gdscript_node: BVHNode) -> BVHNodeCPP:
	if gdscript_node == null:
		#print("BVH Convert: gdscript_node is null, returning null.") # DEBUG
		return null

	var cpp_node: BVHNodeCPP = BVHNodeCPP.new()
	cpp_node.set_aabb(gdscript_node.aabb) # AABB kopieren

	if gdscript_node.is_leaf():
		#print("BVH Convert: Processing LEAF node. GDScript triangle count: ", gdscript_node.triangles.size()) # DEBUG
		var triangle_dicts: Array[Dictionary] = []
		#if gdscript_node.triangles.is_empty():
			#print("BVH Convert WARNING: GDScript leaf node has NO triangles!") # DEBUG
		for tri_obj in gdscript_node.triangles: # Das sind MyTriangle-Objekte
			if not tri_obj is MyTriangle:
				printerr("WARNUNG: BVH-Blatt enthält kein MyTriangle-Objekt!")
				continue

			# Der Material-Index und Original-Index sind jetzt direkt im MyTriangle-Objekt
			var mat_idx_for_cpp = tri_obj.material_index_in_scene
			var original_idx_for_cpp = tri_obj.original_index_in_scene

			if mat_idx_for_cpp == -1:
				printerr("WARNUNG: Dreieck hat keinen gültigen material_index_in_scene!")
			if original_idx_for_cpp == -1:
				printerr("WARNUNG: Dreieck hat keinen gültigen original_index_in_scene!")

			
			var tri_dict_for_cpp: Dictionary = {
				"v0": tri_obj.vertex01, "v1": tri_obj.vertex02, "v2": tri_obj.vertex03,
				"n0": tri_obj.vertex01_normal, "n1": tri_obj.vertex02_normal, "n2": tri_obj.vertex03_normal,
				"face_normal": tri_obj.normal,
				"uv0": tri_obj.uv01, "uv1": tri_obj.uv02, "uv2": tri_obj.uv03,
				"t0": tri_obj.tangent01, "t1": tri_obj.tangent02, "t2": tri_obj.tangent03,
				"t_sign0": tri_obj.bitangent_sign01, "t_sign1": tri_obj.bitangent_sign02, "t_sign2": tri_obj.bitangent_sign03,
				"material_index": mat_idx_for_cpp, # Verwende den Index aus dem MyTriangle-Objekt
				"original_index": original_idx_for_cpp # Verwende den Index aus dem MyTriangle-Objekt
			}
			if randf() < 0.001:
				print("BVH Convert - UVs for tri_dict: ", tri_obj.uv01, tri_obj.uv02, tri_obj.uv03)
			#print("BVH Convert: Added tri_dict: ", tri_dict_for_cpp) # DEBUG (kann viel Output geben)
			triangle_dicts.append(tri_dict_for_cpp)
		

		var triangles_typed_array: Array[Dictionary]
		for d in triangle_dicts:
			triangles_typed_array.append(d)
		#if triangles_typed_array.is_empty() and not gdscript_node.triangles.is_empty():
			#print("BVH Convert ERROR: triangles_typed_array is empty but gdscript_node.triangles was not!") # DEBUG
		#elif triangles_typed_array.is_empty():
			#print("BVH Convert INFO: triangles_typed_array is empty (matches gdscript leaf).") #DEBUG
			
		cpp_node.set_triangles(triangles_typed_array)
		var check_tris = cpp_node.get_triangles()
		#print("BVH Convert: C++ node LEAF triangles count after set: ", check_tris.size())
		#if not check_tris.is_empty():
			#print("BVH Convert: First C++ triangle in leaf: ", check_tris[0])

	else: # Interner Knoten
		#print("BVH Convert: Processing INTERNAL node.") # DEBUG
		var cpp_left: BVHNodeCPP = convert_gdscript_bvh_to_cpp_bvh(gdscript_node.left)
		var cpp_right: BVHNodeCPP = convert_gdscript_bvh_to_cpp_bvh(gdscript_node.right)

		var children_typed_array: Array[BVHNodeCPP]
		if cpp_left != null: children_typed_array.append(cpp_left)
		if cpp_right != null: children_typed_array.append(cpp_right)
		cpp_node.set_children(children_typed_array)

	return cpp_node
