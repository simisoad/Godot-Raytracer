class_name RayTracer

#var cpp_bvh_root: RefCounted # War Ref<BVHNodeCPP>, jetzt RefCounted für GDScript-Deklaration
#var spheres: Array[Sphere]
#var lights: Array[Light]
#var camera_position: Vector3
#var image_size: Vector2
#var fov: float
#var aspect_ratio: float # Wird im init berechnet
#var path_tracing_enabled: bool
#var all_gdscript_triangles: Array[MyTriangle] # Hinzufügen
#var all_materials_list: Array[RaytracingMaterial] # Hinzufügen
const EPSILON: float = 0.0001
const MIN_CONTRIBUTION = 0.01 # Schwellwert für Reflexion/Transmission
# Konstante für numerische Stabilität
const TINY_FLOAT = 1e-6
# Reduzierte Tiefe für Performance mit PBR/Transparenz
@export var max_depth: int = 10
@export var ambient_factor: float = 0.05
#ah kacko, @export bringt ja gar nichts, wenn das keine Scene ist??
var fallback_material = load("res://Material/Materials/Concrete_Material.tres") as RaytracingMaterial

var environment_map_image: Image = null
var environment_map_texture: Texture2D = null

# Passe die _init Signatur an, um 9 Argumente zu akzeptieren:
func _init(
	p_cpp_bvh_root: RefCounted, # p_ für Parameter
	p_spheres: Array[Sphere],
	p_lights: Array[Light],
	p_camera_position: Vector3,
	p_image_size: Vector2,
	p_fov: float,
	p_enable_path_tracing: bool,
	p_all_gdscript_triangles: Array[MyTriangle],
	p_all_materials_list: Array[RaytracingMaterial],
	p_env_map_texture: Texture2D = null
):
	self.cpp_bvh_root = p_cpp_bvh_root
	self.spheres = p_spheres
	self.lights = p_lights
	self.camera_position = p_camera_position
	self.image_size = p_image_size
	self.fov = p_fov
	self.path_tracing_enabled = p_enable_path_tracing
	self.all_gdscript_triangles = p_all_gdscript_triangles # Zuweisen
	self.all_materials_list = p_all_materials_list     # Zuweisen
	self.environment_map_texture = p_env_map_texture
	if self.environment_map_texture != null:
		self.environment_map_image = self.environment_map_texture.get_image()
		if self.environment_map_image == null or self.environment_map_image.is_empty():
			printerr("Konnte kein Image von der Environment Map Texture bekommen!")
			self.environment_map_image = null # Sicherstellen, dass es null ist, wenn fehlerhaft
	
	if self.image_size.y > 0: # Division durch Null vermeiden
		self.aspect_ratio = self.image_size.x / self.image_size.y
	else:
		self.aspect_ratio = 1.0 # Fallback

	# Lade Fallback-Material hier, falls es noch nicht geladen ist oder als var deklariert wurde
	if fallback_material == null:
		fallback_material = load("res://Material/Materials/Concrete_Material.tres") as RaytracingMaterial
	if fallback_material == null: # Prüfen, ob das Laden erfolgreich war
		printerr("FEHLER: Fallback-Material konnte NICHT von Pfad geladen werden! Erstelle Notfall-Fallback.")
		fallback_material = RaytracingMaterial.new()
		fallback_material.color = Color.MAGENTA # Auffällige Fehlerfarbe


	print("RayTracer _init: cpp_bvh_root ist ", "gültig" if self.cpp_bvh_root != null else "null")
	print("RayTracer _init: Anzahl Dreiecke: ", self.all_gdscript_triangles.size())
	print("RayTracer _init: Anzahl Materialien: ", self.all_materials_list.size())

# Neue Hilfsfunktion für zufällige Cosinus-gewichtete Richtung
func _random_cosine_direction(N: Vector3) -> Vector3:
	# Erzeuge zufällige Punkte auf einer Scheibe
	var r1: float = randf()
	var r2: float = randf()
	var phi: float = 2.0 * PI * r1
	var r_sqrt: float = sqrt(r2)
	var x: float = cos(phi) * r_sqrt
	var z: float = sin(phi) * r_sqrt
	var y: float = sqrt(max(0.0, 1.0 - r2)) # y ist cos(theta)

	# Erzeuge Tangentialraum-Basis (robust)
	var up_vec: Vector3 = Vector3.UP if abs(N.x) > 0.9 else Vector3.RIGHT
	var tangent: Vector3 = N.cross(up_vec).normalized()
	var bitangent: Vector3 = N.cross(tangent) # Ist bereits normalisiert

	# Transformiere die Richtung vom Tangentialraum (N ist Y-Achse) zum Weltraum
	return (tangent * x + N * y + bitangent * z).normalized()
# In raytracer.gd -> trace_ray

func trace_ray(p_ray_origin: Vector3, p_ray_direction: Vector3, depth: int) -> Color:
	push_warning("GDScript RayTracer.trace_ray() aufgerufen. Dies sollte nicht passieren, wenn C++ verwendet wird.")
	# Hier könnte eine vereinfachte GDScript-Implementierung stehen oder nur eine Fehlerfarbe
	return Color.ORANGE # Auffällige Farbe, um zu sehen, ob es aufgerufen wird

func _calculate_fresnel_dielectric(incident_dir: Vector3, normal: Vector3, ior_out_material: float) -> float:
	var ior_in: float = 1.0
	var ior_out: float = ior_out_material
	var corrected_normal: Vector3 = normal
	
	# Prüfen, ob wir von innen kommen
	var dot_product: float = incident_dir.dot(normal)
	if dot_product > 0: # Strahl von innen
		ior_in = ior_out_material
		ior_out = 1.0   # Geht in Luft
		corrected_normal = -normal
	
	# R0: Reflektivität bei senkrechtem Einfall für Dielektrika
	var r0: float = pow((ior_in - ior_out) / (ior_in + ior_out), 2)
	
	# Schlick Approximation
	# Verwende den Kosinus des Winkels zur korrigierten Normalen
	var cos_theta: float = -corrected_normal.dot(incident_dir.normalized())
	cos_theta = clamp(cos_theta, 0.0, 1.0) # Sicherstellen, dass positiv und <= 1

	return r0 + (1.0 - r0) * pow(1.0 - cos_theta, 5.0)

# --- Snell's Law für Refraktion --- neu mit C++!
func _calculate_refraction_direction(incident_dir_norm: Vector3, N_corrected: Vector3, n1: float, n2: float) -> Dictionary:
	var eta: float = n1 / n2
	var cos_theta_i: float = -N_corrected.dot(incident_dir_norm)
	# cos_theta_i sollte >= 0 sein, da N_corrected und incident_dir in etwa entgegengesetzt sind.
	# Clamp für Sicherheit:
	cos_theta_i = clamp(cos_theta_i, -1.0, 1.0) # Wobei negativ hier nicht auftreten sollte
	
	var sin2_theta_t: float = eta * eta * (1.0 - cos_theta_i * cos_theta_i)
	
	if sin2_theta_t > 1.0 + 1e-6: # Kleiner Epsilon-Puffer für Floating-Point-Fehler
		return {"tir": true, "direction": Vector3.ZERO}
		
	# Vermeide sqrt von negativen Zahlen durch FP-Fehler
	sin2_theta_t = max(0.0, sin2_theta_t)
	var cos_theta_t: float = sqrt(1.0 - sin2_theta_t)
	
	# Refraktions-Vektor-Formel
	var refracted_dir: Vector3 = eta * incident_dir_norm + (eta * cos_theta_i - cos_theta_t) * N_corrected
	
	return {"tir": false, "direction": refracted_dir.normalized()} # Richtung normalisieren!

# --- Beer-Lambert Absorption ---
func _apply_absorption(color: Color, distance: float, material: RaytracingMaterial) -> Color:
	if material.absorption_density > 0.001 and distance > EPSILON:
		# Verwende ln statt log für den natürlichen Logarithmus
		var sigma_r: float = -log(max(material.absorption_color.r, 0.001)) * material.absorption_density
		var sigma_g: float = -log(max(material.absorption_color.g, 0.001)) * material.absorption_density
		var sigma_b: float = -log(max(material.absorption_color.b, 0.001)) * material.absorption_density
		
		var attenuation_r: float = exp(-sigma_r * distance)
		var attenuation_g: float = exp(-sigma_g * distance)
		var attenuation_b: float = exp(-sigma_b * distance)
		
		return Color(color.r * attenuation_r, color.g * attenuation_g, color.b * attenuation_b)
	return color
	






# --- Hilfsfunktion: Textur samplen ---
func sample_image_cpp(image_obj: Image, uv: Vector2) -> Color:
	if image_obj == null: # Oder image_obj.is_empty()
		# printerr("sample_image_cpp: Image object is null or empty.")
		return Color(1,0,1,1) # Magenta
	return RayMathUtils.sample_texture_cpp(image_obj, uv)

# --- Hilfsfunktion: Lichtposition samplen ---
func _sample_light_position(light: Light, sample_index: int) -> Vector3:
	var grid_size: int = ceil(sqrt(light.samples))
	var u: float = (sample_index % grid_size) / float(grid_size)
	var v: float = (sample_index / grid_size) / float(grid_size)
	var rng: RandomNumberGenerator = RandomNumberGenerator.new()
	# Seed mit Zeit + Index für mehr Zufall, falls schnell hintereinander aufgerufen
	rng.seed = Time.get_ticks_usec() + sample_index
	var jitter: Vector3 = Vector3(rng.randf_range(-0.5, 0.5), 0.0, rng.randf_range(-0.5, 0.5)) * 0.5
	return light.position + Vector3((u - 0.5 + jitter.x) * light.size, 0.0, (v - 0.5 + jitter.z) * light.size)
		



# Funktion zur Berechnung des i-ten Werts einer Halton-Sequenz mit gegebener Basis
func get_halton_sequence_value(index: int, base: int) -> float:
	var result: float = 0.0
	var f: float = 1.0
	var i: int = index + 1 # Halton ist oft 1-basiert für die Formel

	while i > 0:
		f = f / float(base)
		result += f * (i % base)
		i = floor(float(i) / base)
	return result
	
func direction_to_equirectangular_uv(dir: Vector3) -> Vector2:
	# dir sollte normalisiert sein
	# Konvertiere von kartesischen zu sphärischen Koordinaten (phi, theta)
	# phi = atan2(z, x) -> Longitude, oft u zugeordnet
	# theta = acos(y)   -> Latitude, oft v zugeordnet

	# atan2(y, x) gibt Winkel in [-PI, PI] zurück. Wir brauchen [0, 2PI] für u.
	# Godot's Y ist oben. Standard-Sphärische Koordinaten haben oft Z oben.
	# Annahme: dir.y ist die "Hoch"-Achse.
	# Longitude (Azimut, phi), um die Y-Achse. atan2(dir.z, dir.x)
	var phi: float = atan2(dir.z, dir.x) # Ergebnis in [-PI, PI]

	# Latitude (Polarwinkel, theta), von der positiven Y-Achse. acos(dir.y)
	# dir.y ist im Bereich [-1, 1]. acos gibt [0, PI] zurück.
	var theta: float = acos(clamp(dir.y, -1.0, 1.0)) # Clamp für numerische Stabilität

	# Konvertiere phi und theta in UVs [0,1]
	var u: float = (phi + PI) / (2.0 * PI) # Mappt [-PI, PI] zu [0, 1]
	var v: float = theta / PI              # Mappt [0, PI] zu [0, 1]
	
	# Standardkonvention ist oft u = phi / (2*PI) und v = theta / PI.
	# Manchmal muss man u = 1.0 - u machen, je nachdem wie die Textur ausgerichtet ist.
	# oder v = 1.0 - v
	return Vector2(u, v)
