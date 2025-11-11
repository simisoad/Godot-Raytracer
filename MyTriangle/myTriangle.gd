class_name MyTriangle


var aabb: AABB
var normal: Vector3
var centroid: Vector3 # Für SAH
var vertex01: Vector3
var vertex02: Vector3
var vertex03: Vector3
var vertex01_normal: Vector3
var vertex02_normal: Vector3
var vertex03_normal: Vector3
var material: RaytracingMaterial

var uv01: Vector2
var uv02: Vector2
var uv03: Vector2

# --- NEU: Tangenten & Bitangent Sign ---
var tangent01: Vector3
var tangent02: Vector3
var tangent03: Vector3
var bitangent_sign01: float = 1.0 # W-Komponente der Tangente
var bitangent_sign02: float = 1.0
var bitangent_sign03: float = 1.0

var material_index_in_scene: int = -1 # Index in der globalen Materialliste der Szene
var original_index_in_scene: int = -1 # Globaler Index dieses Dreiecks in der Szene
var mesh_origin: String = "none"

func _init(material: RaytracingMaterial) -> void:
	self.material = material
	self.vertex01 = Vector3(0,0,0)
	self.vertex02 = Vector3(0,0,0)
	self.vertex03 = Vector3(0,0,0)
	
	self.uv01 = Vector2.ZERO
	self.uv02 = Vector2.ZERO
	self.uv03 = Vector2.ZERO

	self.tangent01 = Vector3.RIGHT # Fallback
	self.tangent02 = Vector3.RIGHT
	self.tangent03 = Vector3.RIGHT
	
	self.vertex01_normal = Vector3.UP # Fallback
	self.vertex02_normal = Vector3.UP
	self.vertex03_normal = Vector3.UP
		
func calculate_normal() -> void:
	self.normal = (self.vertex02-self.vertex01).cross(self.vertex03-self.vertex01).normalized()
	self.centroid = (self.vertex01 + self.vertex02 + self.vertex03) / 3.0
	
# In MyTriangle.gd
func get_aabb() -> AABB:
	var min_point = self.vertex01
	min_point = min_point.min(self.vertex02)
	min_point = min_point.min(self.vertex03)
	
	var max_point = vertex01
	max_point = max_point.max(self.vertex02)
	max_point = max_point.max(self.vertex03)
	
	return AABB(min_point, max_point - min_point)
# In MyTriangle.gd

func update_aabb():
	var min_p = vertex01.min(vertex02).min(vertex03)
	var max_p = vertex01.max(vertex02).max(vertex03)
	aabb = AABB(min_p, max_p - min_p)
	
static func from_vertices(v1: Vector3, v2: Vector3, v3: Vector3, material: RaytracingMaterial) -> MyTriangle:
	# Rufe die neue Funktion mit Zero-UVs auf
	return from_vertices_uv(v1, v2, v3, Vector2.ZERO, Vector2.ZERO, Vector2.ZERO, material)

# --- NEU: Statische Funktion zum Erstellen mit UVs ---
static func from_vertices_uv(
	v1: Vector3, v2: Vector3, v3: Vector3,
	uv1: Vector2, uv2: Vector2, uv3: Vector2,
	material: RaytracingMaterial
	) -> MyTriangle:
	
	var triangle: MyTriangle = MyTriangle.new(material)
	triangle.vertex01 = v1
	triangle.vertex02 = v2
	triangle.vertex03 = v3
	# UVs zuweisen
	triangle.uv01 = uv1
	triangle.uv02 = uv2
	triangle.uv03 = uv3
	
	triangle.calculate_normal() # Berechnet auch Centroid
	triangle.update_aabb()     # Berechnet AABB
	
	# Wichtig: Vertex-Normalen werden hier noch *nicht* gesetzt, 
	# das passiert später in _smooth_normals in rastern_3d.gd
	
	return triangle

# --- NEU: Funktion zur UV-Interpolation ---
# Benötigt baryzentrische Koordinaten u, v, w (w = 1-u-v)
func interpolate_uv_old(bary: Dictionary) -> Vector2:
	# Stelle sicher, dass die bary-Koordinaten gültig sind
	if not bary or not bary.has("u") or not bary.has("v") or not bary.has("w"):
		printerr("Ungültige baryzentrische Koordinaten für UV-Interpolation!")
		return Vector2.ZERO

	# Interpoliere die UVs
	return self.uv01 * bary.u + self.uv02 * bary.v + self.uv03 * bary.w
	
func interpolate_uv(bary: Dictionary) -> Vector2:
	# TEST 1: Gib immer die UVs des ersten Vertex zurück
	#return self.uv01
	
	# TEST 2: Gib immer eine feste UV-Koordinate zurück (sollte zu einer einfarbigen Texturfläche führen)
	#return Vector2(0.5, 0.5) 
	if not bary or not bary.has("u") or not bary.has("v") or not bary.has("w"):
		printerr("Interpolate_UV: Ungültige baryzentrische Koordinaten! bary: %s" % str(bary))
		return Vector2.ZERO
	
	var u_coord = bary.u
	var v_coord = bary.v
	var w_coord = bary.w

	# Debug-Ausgabe für ein paar Pixel (nicht für alle, das flutet die Konsole)
	#if randf() < 0.001: # Nur selten ausgeben
		#print("Interpolate_UV - UVs: V01=", self.uv01, " V02=", self.uv02, " V03=", self.uv03)
		#print("Interpolate_UV - Bary: u=", u_coord, " v=", v_coord, " w=", w_coord)

	var interpolated = self.uv01 * u_coord + self.uv02 * v_coord + self.uv03 * w_coord
	#if randf() < 0.001:
		#print("Interpolate_UV - Result: ", interpolated)
	return interpolated
	
# --- NEU: Statische Funktion zum Erstellen mit Tangenten ---
static func from_vertices_uv_tangents(
	v1: Vector3, v2: Vector3, v3: Vector3,
	uv1_p: Vector2, uv2_p: Vector2, uv3_p: Vector2,
	t1: Vector3, t2: Vector3, t3: Vector3, # Weltraum-Tangenten
	t1w: float, t2w: float, t3w: float, # Bitangent Signs
	material: RaytracingMaterial
	) -> MyTriangle:
	
	var triangle: MyTriangle = MyTriangle.new(material)
	triangle.vertex01 = v1; triangle.vertex02 = v2; triangle.vertex03 = v3
	triangle.uv01 = uv1_p; triangle.uv02 = uv2_p; triangle.uv03 = uv3_p
	
	#Temporäre Debug-Ausgabe
	#if randf() < 0.001: # Sehr selten ausgeben
		#print("MyTriangle created with UVs: ", triangle.uv01, triangle.uv02, triangle.uv03)
	
	# Tangenten zuweisen
	triangle.tangent01 = t1; triangle.tangent02 = t2; triangle.tangent03 = t3
	triangle.bitangent_sign01 = t1w; triangle.bitangent_sign02 = t2w; triangle.bitangent_sign03 = t3w

	triangle.calculate_normal() # Geometrische Normale berechnen
	triangle.update_aabb()

	# Vertex-Normalen werden später durch _smooth_normals gesetzt (oder temporär in CustomMesh)
	return triangle
	
# --- NEU: Funktion zur Tangenten/Bitangenten-Interpolation & TBN-Matrix ---
# Gibt ein Dictionary zurück: {"T": Vector3, "B": Vector3, "N": Vector3, "TBN": Basis}
func get_tbn(bary: Dictionary) -> Dictionary:
	if not bary or not bary.has("u"): # Einfache Prüfung
		printerr("Ungültige baryzentrische Koordinaten für TBN!")
		# Fallback auf Weltraum-Achsen oder Standard-TBN
		var fallback_N = self.normal # Geometrische Normale als Fallback
		var fallback_T = Vector3.RIGHT.slide(fallback_N).normalized()
		var fallback_B = fallback_N.cross(fallback_T)
		return {
			"T": fallback_T, "B": fallback_B, "N": fallback_N,
			"TBN": Basis(fallback_T, fallback_B, fallback_N).orthonormalized()
		}

	# 1. Interpoliere Vertex-Normale (die geglättete)
	var N: Vector3 = (vertex01_normal * bary.u +
		vertex02_normal * bary.v +
		vertex03_normal * bary.w).normalized()

	# 2. Interpoliere Tangente
	var T: Vector3 = (tangent01 * bary.u +
		tangent02 * bary.v +
		tangent03 * bary.w).normalized()

	# 3. Interpoliere Bitangenten-Zeichen (w-Komponente)
	var interpolated_w_sign: float = (bitangent_sign01 * bary.u +
		bitangent_sign02 * bary.v +
		bitangent_sign03 * bary.w)
	var bitangent_sign: float = sign(interpolated_w_sign)

	# 4. Berechne Bitangente (orthogonalisieren und Richtung anpassen)
	# Gram-Schmidt Orthogonalisierung: T = normalize(T - dot(T, N) * N)
	T = (T - T.dot(N) * N).normalized()
	# Berechne Bitangente B = (N x T) * w
	var B: Vector3 = N.cross(T) * bitangent_sign
	# Optional: B erneut normalisieren, falls nötig
	# B = B.normalized() 

	# 5. Erstelle TBN-Matrix (Spalten sind T, B, N)
	var tbn_matrix: Basis = Basis(T, B, N).orthonormalized() # Orthonormalisieren für Robustheit

	return {"T": T, "B": B, "N": N, "TBN": tbn_matrix}
