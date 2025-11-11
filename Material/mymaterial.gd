# raytracing_material.gd
extends Resource
class_name RaytracingMaterial

@export_group("Base")
@export var color: Color = Color.WHITE # Base Color / Albedo Tint
@export var albedo_texture: Image = null: # Albedo-Textur
	set(value):
		albedo_texture = value
		_update_image_references()

@export_group("Surface")
@export var normal_texture: Image = null:
	set(value):
		normal_texture = value
		_update_image_references()
@export_range(0.0, 1.0, 0.001) var roughness: float = 0.5 # Rauheit (0=glatt, 1=rau)
@export var roughness_texture: Image = null:
	set(value):
		roughness_texture = value
		_update_image_references()
@export_range(0.0, 1.0, 0.001) var metalness: float = 0.0 # Metallisch (0=Nichtmetall, 1=Metall)
@export var metalness_texture: Image = null:
	set(value):
		metalness_texture = value
		_update_image_references()
@export_group("Emission")
@export_range(0.0, 100.0, 0.001) var emission_strength: float = 0.0 # Stärke der Emission
@export var emission_texture: Image = null:
	set(value):
		emission_texture = value
		_update_image_references()
# --- Transparency / Refraction / Absorption ---
@export_group("Transparency & Refraction")
@export_range(0.0, 1.0, 0.001) var transparency: float = 0.0
@export_range(1.0, 3.0, 0.001) var refractive_index: float = 1.5 # Standard Glas ca. 1.5

@export_group("Absorption (for Transparency)")
@export var absorption_color: Color = Color.WHITE
@export_range(0.0, 20.0, 0.001) var absorption_density: float = 0.0


# Interne Variablen zum Speichern der Image-Referenzen
var _albedo_image: Image = null
var _normal_image: Image = null
var _roughness_image: Image = null
var _metalness_image: Image = null
var _emission_image: Image = null

func _init():
	# Auch im _init aufrufen, falls Texturen direkt beim Erstellen gesetzt werden (z.B. durch Duplizieren)
	call_deferred("_update_image_references") # Deferred, um sicherzustellen, dass Export-Vars initialisiert sind

func _update_image_references():
	if Engine.is_editor_hint():
	#if not is_inside_tree(): # Nur ausführen, wenn nicht Teil eines Trees (z.B. im Editor)
		 # Wenn die Ressource gerade geladen wird oder im Editor bearbeitet wird,
		 # kann get_image() manchmal noch nicht zuverlässig sein.
		 # Besser ist es, dies beim "Start" des Raytracers einmal für alle Materialien zu tun.
		 # Für den Moment lassen wir es so, aber behalten es im Hinterkopf.
		 # Alternativ: Diese Logik in rastern_3d.gd beim Sammeln der Materialien durchführen.
		pass # Vorerst deaktivieren wir die automatische Aktualisierung hier, um Probleme im Editor zu vermeiden.

	_albedo_image = albedo_texture
	_normal_image = normal_texture
	_roughness_image = roughness_texture
	_metalness_image = metalness_texture
	_emission_image = emission_texture

func _get_image_from_texture(texture: Texture2D) -> Image:
	if texture != null:
		var img = texture.get_image()
		if img != null and not img.is_empty():
			
			img.decompress()
			
			# Wichtig: Wenn das Bild komprimiert ist (z.B. VRAM-komprimiert), musst du es dekomprimieren,
			# um Pixeldaten zuverlässig mit get_pixel zu lesen, oder du verwendest Formate,
			# die direkt lesbar sind. Für CPU-Raytracing sind unkomprimierte Formate oft besser.
			# Godot dekomprimiert oft implizit für get_image(), aber sei dir dessen bewusst.
			# if img.is_compressed(): # Diese Methode existiert so nicht direkt, man prüft das Format
			#    var err = img.decompress()
			#    if err != OK:
			#        printerr("Failed to decompress image for texture: ", texture.resource_path)
			#        return null
			return img
	return null

# Getter-Methoden für die Image-Referenzen
func get_albedo_image() -> Image: return _albedo_image
func get_normal_image() -> Image: return _normal_image
func get_roughness_image() -> Image: return _roughness_image
func get_metalness_image() -> Image: return _metalness_image
func get_emission_image() -> Image: return _emission_image
