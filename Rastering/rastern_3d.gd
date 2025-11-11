extends Node2D

const ImagePostProcessorClass = preload("res://Rastering/ImagePostProcessor.gd")
const SceneDataManagerClass = preload("res://Rastering/SceneDataManager.gd")
const RenderSchedulerClass = preload("res://Rastering/RenderScheduler.gd")
const RenderLoggerClass = preload("res://Rastering/RenderLogger.gd")

enum ToneMappers { REINHARD, FILMIC_HABLE, NONE }

#@export:
@export_group("Render Quality & Resolution")
@export var min_recursion_size = 32
@export_range(1.0,1.0, 1.0) var render_percentage: float = 1.0 ## Nicht implementiert
@export var supersampling_samples_min: int = 4 # Geändert von 16 für schnellere Standardtests
@export var supersampling_samples_max: int = 64  # Geändert von 128
@export_range(0.0001,1.0,0.0001) var supersampling_variance_threshold = 0.01

@export_group("Ray Tracing Settings")
@export var max_ray_depth: int = 10
@export var enable_path_tracing: bool = true
@export var use_deterministic_rendering: bool = false
@export var use_simple_ambient_for_deterministic_rendering: bool = true
@export var ambient_light_color: Color = Color(0.05,0.05,0.05)

@export_group("Camera")
@export var fov: float = 50.0
@export var enable_depth_of_field: bool = false
@export var focal_distance: float = 10.0 # Distanz zur Schärfeebene
@export_range(0.0,INF,0.0001) var aperture_radius: float = 0.05 # Radius der virtuellen Linse (kleine Werte für subtile DoF)

@export_group("Output & Post-Processing")
@export var save_image_on_complete: bool = true
@export var active_tone_mapper: ImagePostProcessorClass.ToneMappers = ImagePostProcessorClass.ToneMappers.REINHARD
@export var exposure: float = 1.0
@export var filmic_white_point: float = 5.0
@export var enable_denoiser: bool = true
@export var enable_denoiser_for_preview: bool = false
@export_range(3, 9, 2) var denoiser_kernel_size: int = 3 ## Muss ungerade sein, Schritt 2

@export_group("Environment")
@export var environment_texture_file: Texture2D = null

#@export_group("Expert Settings")

#@export_group("Logging")

#Onready:
@onready var sprite: Sprite2D = %Sprite2D
@onready var _3d_origin: Node3D = %"3DOrigin"
@onready var camera_3d: Camera3D = %Camera3D
@onready var meshes: Node3D = %Meshes
@onready var spheres: Node3D = %Spheres
@onready var mat_gold: RaytracingMaterial = load('res://Material/Materials/Gold_Material.tres')
@onready var mat_concrete: RaytracingMaterial = load('res://Material/Materials/Concrete_Material.tres')
@onready var mat_glas: RaytracingMaterial = load('res://Material/Materials/Glas_Material.tres')
@onready var mat_fallback: RaytracingMaterial = RaytracingMaterial.new()


# Multi-Threading
var image_mutex: Mutex = Mutex.new()
var finalization_started: bool = false

var image_size: Vector2 = DisplayServer.window_get_size() * render_percentage
var aspect_ratio: float = image_size.x / image_size.y
var image_middle: Vector2 = image_size / (2 * render_percentage)

var cpp_raytracer_instance: RayTracerInstanceCPP
var cpp_raytracer_instances: Array = []

var hdr_image_buffer: Image # Wird jetzt FORMAT_RGBAF sein
var display_ldr_image: Image # Wird FORMAT_RGBA8 für die Anzeige sein
var texture_for_rendering: ImageTexture


# Load-Klassen:
var image_post_processor: ImagePostProcessorClass
var scene_data_manager: SceneDataManagerClass
var render_scheduler: RenderSchedulerClass
var render_logger: RenderLoggerClass

#Testing:
# HOLEN DER AKTUELLEN KAMERADATEN
var current_cam_pos: Vector3
var current_cam_basis: Basis

var p_backface_culling_epsilon: float = 1e-12
var p_tiny_float_cpp: float = 1e-9
var p_ray_epsilon: float = 1e-9
var p_ray_epsilon_rt_inst: float = 1e-4
var p_ray_epsilon_reflection: float = 1e-10
var p_parallel_epsilon: float = 1e-8

var p_deterministic_reflection_probability: float = 0.3


func _ready() -> void:
	
	print("Aperture: ", self.aperture_radius)
	
	RayMathUtils.settings(p_backface_culling_epsilon,p_tiny_float_cpp,p_ray_epsilon, p_parallel_epsilon)
	
	current_cam_pos = camera_3d.global_position
	current_cam_basis = camera_3d.global_transform.basis
	
	# Initialisierung des ImagePostProcessors
	image_post_processor = ImagePostProcessorClass.new(
		active_tone_mapper,
		exposure,
		filmic_white_point
	)
	
	# Initialisierung des SceneDataManagers
	scene_data_manager = SceneDataManagerClass.new(
		camera_3d, _3d_origin, meshes, spheres,
		mat_gold, mat_concrete, mat_glas, mat_fallback
	)
	
	render_scheduler = RenderSchedulerClass.new(
		image_size,
		min_recursion_size,
		min(OS.get_processor_count(), (OS.get_processor_count())-2), # max_threads
		Callable(self, "_process_block_pixel") # Callable zur Methode in diesem Skript
	)
	
	render_logger = RenderLoggerClass.new()
	
	render_scheduler.block_ready_for_update.connect(_on_scheduler_block_ready)
	render_scheduler.rendering_complete.connect(_on_scheduler_rendering_complete) # Optional, wenn Scheduler das direkt signalisiert
	await get_tree().create_timer(0.1).timeout
	_setup_and_start_render()
		
func _setup_and_start_render() -> void:
	await scene_data_manager.prepare_scene_for_rendering()
	cpp_raytracer_instances.clear()
	for i in range(render_scheduler.max_threads):
		var inst = RayTracerInstanceCPP.new()
		inst.settings(p_ray_epsilon_rt_inst, p_tiny_float_cpp, p_ray_epsilon_reflection, p_deterministic_reflection_probability)
		var env_map_image_ref: Image = null
		if self.environment_texture_file != null:
			env_map_image_ref = self.environment_texture_file.get_image()
		inst.configure(
			[],
			scene_data_manager.all_materials_list,
			env_map_image_ref,
			scene_data_manager.cpp_bvh_root_ref,
			scene_data_manager.spheres_data_for_cpp,
			scene_data_manager.lights_data_for_cpp,
			self.enable_path_tracing,
			self.max_ray_depth,
			self.use_deterministic_rendering,
			self.use_simple_ambient_for_deterministic_rendering,
			self.ambient_light_color,
			RandomNumberGenerator.new()
		)
		cpp_raytracer_instances.append(inst)
	
	await get_tree().create_timer(0.1).timeout
	_rasterize_main_process()

func _rasterize_main_process(): # Früher _rasterize
	# HDR-Puffer für Roh-Renderdaten
	self.hdr_image_buffer = Image.create(image_size.x, image_size.y, false, Image.FORMAT_RGBAF)
	self.hdr_image_buffer.fill(Color(0,0,0,0)) # Mit Schwarz füllen

	# LDR-Bild für die Anzeige (wird nach Post-Processing befüllt)
	self.display_ldr_image = Image.create(image_size.x, image_size.y, false, Image.FORMAT_RGBA8)
	self.display_ldr_image.fill(Color(0,0,0,0)) # Mit Schwarz füllen (Alpha Channel = 0, damit man beim Rendern die Szene zuerst mit dem Godot-Renderer sieht.)
	
	self.texture_for_rendering = ImageTexture.create_from_image(self.display_ldr_image) # Texture basiert auf LDR
	sprite.texture = self.texture_for_rendering
	sprite.global_position = self.image_middle

	finalization_started = false # Zurücksetzen für neuen Render
	render_logger.start_timer() #Start für Zeitmessung.
	render_scheduler.start_rendering() # Starte den Scheduler
	print("Rastern gestartet durch RenderScheduler.")

#Rastern fertig in: 1.45m mit <thread>
#Rastern fertig in: 1.34m ohne C++ Threading...
#


func _process_block_pixel(x_start: int, y_start: int, block_width: int, block_height: int, thread_id: int) -> Array:
	var raytracer_instance: RayTracerInstanceCPP = cpp_raytracer_instances[thread_id]
	var block_data: Array = []
	# Berechne Endkoordinaten basierend auf Breite/Höhe
	var y_end = min(y_start + block_height, image_size.y)
	var x_end = min(x_start + block_width, image_size.x)
	var shared_rng_for_halton = RandomNumberGenerator.new()
	var fov_scale_val = tan(deg_to_rad(self.fov) / 2.0)

	for y_val in range(y_start, y_end):
		var row: Array = []
		for x_val in range(x_start, x_end):
			# Parameter für adaptive_sample_pixel_cpp
			var min_s = supersampling_samples_min # Beispiel: Mindestens 4 Samples
			var max_s = supersampling_samples_max # Nutze deine bestehende Variable für max
			var variance_thresh = 0.01 # Beispiel: Schwellenwert für Varianz (experimentiere!)
			if raytracer_instance == null: # NEUE Prüfung
				printerr("FEHLER in _process_block_pixel: cpp_raytracer_instance ist null!")
				row.append(Color.DARK_RED) # Deutlichere Fehlerfarbe
				continue

			var pixel_color = RayMathUtils.adaptive_sample_pixel_cpp(
				x_val, y_val,
				min_s, max_s, variance_thresh,
				fov_scale_val,
				self.aspect_ratio, # Greife auf Properties der raytracer-Instanz zu
				self.image_size,
				Vector3.ZERO,
				Basis.IDENTITY,
				self.enable_depth_of_field,
				self.focal_distance,
				self.aperture_radius,
				raytracer_instance, # Die GDScript RayTracer Instanz selbst übergeben
				shared_rng_for_halton # Der RNG für Halton (und potenziell mehr in C++)
			)
			row.append(pixel_color)
		block_data.append(row)

	return block_data
# Einfache _process_block_pixel() für Debuggin.
#func _process_block_pixel(x_start: int, y_start: int, block_width: int, block_height: int) -> Array:
	#var block_data: Array = []
	#var y_end = min(y_start + block_height, image_size.y)
	#var x_end = min(x_start + block_width, image_size.x)
#
	#print("DEBUG: Processing block: ", x_start, y_start, block_width, block_height) # Log
	#for _y_val in range(y_start, y_end):
		#var row: Array = []
		#for _x_val in range(x_start, x_end):
			#row.append(Color.YELLOW) # Einfache Testfarbe
		#block_data.append(row)
	#print("DEBUG: Block data size: ", block_data.size()) # Log
	#return block_data

# Slot für das Signal vom Scheduler
func _on_scheduler_block_ready(x_start: int, y_start: int, block_width: int, block_height: int, block_data: Array) -> void:
	image_mutex.lock()

	_write_block_to_hdr_buffer(x_start, y_start, block_width, block_height, block_data)

	var all_done = render_scheduler.increment_completed_blocks_and_check_finish()
	
	if all_done and not self.finalization_started:
		self.finalization_started = true
		# Das eigentliche Post-Processing und Textur-Update passiert jetzt in _on_scheduler_rendering_complete
		# oder wird von dort angestoßen.
		pass # Hier noch kein Textur-Update
	elif not self.finalization_started and render_scheduler.completed_blocks % 20 == 0: # Alle 20 Blöcke
		# Optional: Zwischen-Update des Bildes für Vorschau (aufwendiger, da Denoising + Tonemapping nötig)
		# Für den Anfang lassen wir das weg und machen nur ein finales Update.
		await call_deferred("_deferred_preview_update") # Wenn du eine Vorschau willst
		pass
		
	image_mutex.unlock()
	
func _deferred_preview_update():
	if not is_instance_valid(hdr_image_buffer) or hdr_image_buffer.is_empty():
		return

	# Erstelle ein temporäres LDR-Bild für die Vorschau
	var temp_ldr_preview_image = Image.create(image_size.x, image_size.y, false, Image.FORMAT_RGBA8)

	# Welches Bild soll für die Vorschau denoised werden? Das volle hdr_image_buffer.
	var image_for_preview_tonemap: Image = hdr_image_buffer
	if enable_denoiser and enable_denoiser_for_preview: # Optional: Auch Preview denoisen (kann langsam sein)
		# print("Denoising PREVIEW...")
		image_for_preview_tonemap = MedianDenoiser.denoise_image(hdr_image_buffer, denoiser_kernel_size)

	# Tonemappe das (ggf. denoised) HDR-Bild in das temporäre LDR-Bild
	for y in range(image_size.y):
		for x in range(image_size.x):
			var hdr_color = image_for_preview_tonemap.get_pixel(x, y)
			var ldr_color = image_post_processor.process_color(hdr_color)
			temp_ldr_preview_image.set_pixel(x, y, ldr_color)

	if is_instance_valid(self.texture_for_rendering):
		self.texture_for_rendering.update(temp_ldr_preview_image)
		# print("Preview texture updated (deferred)")
	else:
		printerr("Preview: Texture ungültig beim deferred_texture_update.")
#func _deferred_texture_update():
	#if is_instance_valid(self.texture_for_rendering) and is_instance_valid(self.hdr_image_buffer): # Sicherheitschecks
		#self.texture_for_rendering.update(self.hdr_image_buffer)
		## print("Texture updated (deferred)") # Optionales Debug-Log
	#else:
		#printerr("Texture oder Image ungültig beim deferred_texture_update.")
			
func _on_scheduler_rendering_complete():
	# Diese Funktion wird jetzt potenziell von einem Worker-Thread aufgerufen.
	# Wir dürfen hier keine direkten UI-Updates machen.
	# Setze nur Flags oder bereite Daten vor.
	# Die eigentliche Arbeit, die die UI betrifft, wird deferred.

	if not self.finalization_started:
		self.finalization_started = true

	print("All render blocks complete. Preparing for final image processing (deferred)...")
	call_deferred("_deferred_process_and_finalize") # Eine neue Wrapper-Funktion
	
func _deferred_process_and_finalize():
	# Diese Funktion wird jetzt vom Hauptthread ausgeführt.
	print("Deferred: Starting final image processing...")
	_process_final_image() # Denoiser und Tonemapping auf das gesamte Bild

	_finalize_render_steps() # Logging und Speichern
	print("RENDERING KOMPLETT (deferred processing finished)")
# Schreibt die verarbeiteten Pixeldaten eines Blocks in das Hauptbild
func _write_block_to_hdr_buffer(x_start: int, y_start: int, block_width: int, block_height: int, block_data: Array) -> void:
	for y_rel in range(block_height):
		var y_abs = y_start + y_rel
		if y_abs >= image_size.y: continue
		if y_rel >= block_data.size(): continue

		for x_rel in range(block_width):
			var x_abs = x_start + x_rel
			if x_abs >= image_size.x: continue
			if x_rel >= block_data[y_rel].size(): continue
			
			var linear_hdr_color: Color = block_data[y_rel][x_rel] # Das ist die HDR-Farbe aus C++
			# Schreibe direkt in den HDR-Puffer
			self.hdr_image_buffer.set_pixel(x_abs, y_abs, linear_hdr_color)
			
func _process_final_image() -> void:
	if not is_instance_valid(self.hdr_image_buffer) or self.hdr_image_buffer.is_empty():
		printerr("Error: HDR image buffer is invalid for final processing.")
		return

	var image_to_postprocess: Image = self.hdr_image_buffer

	# 1. Denoiser anwenden (auf HDR-Bild)
	if enable_denoiser:
		print("Denoising HDR image...")
		var denoising_start_time = Time.get_ticks_msec()
		# Stelle sicher, dass MedianDenoiser geladen ist, falls nicht als Singleton/Autoload
		# const MedianDenoiserClass = preload("res://path/to/MedianDenoiser.gd") # Falls nötig
		image_to_postprocess = MedianDenoiser.denoise_image(self.hdr_image_buffer, denoiser_kernel_size)
		var denoising_duration = Time.get_ticks_msec() - denoising_start_time
		print("Denoising complete in %.2f ms." % denoising_duration)
		render_logger.set_stat("DenoisingTimeMs", denoising_duration) # Logge die Zeit
		render_logger.set_stat("DenoiserKernel", denoiser_kernel_size)


	# 2. Tonemapping und Gamma-Korrektur (auf das potenziell entrauschte HDR-Bild)
	#    Schreibe das Ergebnis in self.display_ldr_image
	print("Applying post-processing (Tonemapping, Gamma)...")
	for y in range(image_size.y):
		for x in range(image_size.x):
			var hdr_color = image_to_postprocess.get_pixel(x, y)
			var ldr_color = image_post_processor.process_color(hdr_color) # Tonemap + Gamma
			self.display_ldr_image.set_pixel(x, y, ldr_color)
	print("Post-processing complete.")

	# 3. Finale Textur aktualisieren
	if is_instance_valid(self.texture_for_rendering) and is_instance_valid(self.display_ldr_image):
		self.texture_for_rendering.update(self.display_ldr_image)
		print("Final texture updated.")
	else:
		printerr("Texture oder LDR Image ungültig beim finalen Update.")

# Kümmert sich um die Finalisierungsschritte (Logging, Speichern)
func _finalize_render_steps() -> void:
	render_logger.stop_timer()
	render_logger.set_stat("Mode", "Recursive Split")
	render_logger.set_stat("MinBlock", self.min_recursion_size)
	render_logger.set_stat("SuperSampMin", self.supersampling_samples_min)
	render_logger.set_stat("Max", self.supersampling_samples_max)
	render_logger.set_stat("Supersampling Variance Threshold",self.supersampling_variance_threshold)
	render_logger.set_stat("Max Ray Depth", self.max_ray_depth)
	render_logger.set_stat("FOV", self.fov)
	render_logger.set_stat("ImageSize", self.image_size)
	render_logger.set_stat("Path-Tracing", self.enable_path_tracing)
	render_logger.set_stat("Deterministic", self.use_deterministic_rendering)
	render_logger.set_stat("Simple Ambient for Deterministic", self.use_simple_ambient_for_deterministic_rendering)
	render_logger.set_stat("Ambient Light Color", self.ambient_light_color)
	render_logger.set_stat("Denoiser: ", self.enable_denoiser)
	
	#if save_image_on_complete and self.hdr_image_buffer != null:
		#render_logger.save_image_and_log(self.hdr_image_buffer)
	if save_image_on_complete and is_instance_valid(self.display_ldr_image) and not self.display_ldr_image.is_empty():
		render_logger.save_image_and_log(self.display_ldr_image) # Speichere das finale LDR-Bild
	else:
		 # Nur Log ohne Bild, oder eine separate Log-Funktion im Logger
		var duration_str = render_logger.get_formatted_duration_str()
		var log_entry = duration_str # ... (restliche Stats hinzufügen) ...
		render_logger._write_to_log_file(log_entry) # Zugriff auf private Methode ist nicht ideal, besser öffentliche Methode
