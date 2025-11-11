class_name RenderLogger
extends RefCounted

var log_file_path: String = "../Zeitmessungen/times.log" # Konfigurierbar machen?

var start_render_time_msec: float
var end_render_time_msec: float

# Speichert andere relevante Daten für den Log-Eintrag
var render_stats: Dictionary = {}

func _init(p_log_file_path: String = "../Zeitmessungen/times.log"):
	log_file_path = p_log_file_path
	# Stelle sicher, dass die Datei existiert (wie in deiner log_time Funktion)
	if not FileAccess.file_exists(log_file_path):
		var init_file = FileAccess.open(log_file_path, FileAccess.WRITE)
		if init_file: init_file.close()
		else: printerr("RenderLogger: Fehler beim Erstellen der Log-Datei!")

func start_timer() -> void:
	start_render_time_msec = Time.get_ticks_msec()

func stop_timer() -> void:
	end_render_time_msec = Time.get_ticks_msec()

func set_stat(key: String, value: Variant) -> void:
	render_stats[key] = value

func get_formatted_duration_str() -> String:
	if start_render_time_msec == 0 or end_render_time_msec == 0:
		return "Zeitmessung nicht komplett."
	return "Rastern fertig in: %.2fm" % (((end_render_time_msec - start_render_time_msec) / 1000.0) / 60.0)

func save_image_and_log(image_to_save: Image, image_filename_prefix: String = "render_") -> void:
	var duration_str = get_formatted_duration_str()
	print(duration_str)

	var final_image_filename = ""
	if image_to_save != null and image_to_save.get_width() > 0: # Nur speichern, wenn Bild gültig
		var timestamp_dict = Time.get_datetime_dict_from_system(true)
		var timestamp_str = "%04d%02d%02d_%02d%02d%02d" % [
			timestamp_dict.year, timestamp_dict.month, timestamp_dict.day,
			timestamp_dict.hour, timestamp_dict.minute, timestamp_dict.second]
		final_image_filename = image_filename_prefix + timestamp_str + ".png"
		var save_path = "../Bilder/" + final_image_filename

		print("Speichere Bild unter: %s" % save_path)
		# self.image.flip_y() # Oder flip_x(), je nach Bedarf
		var err = image_to_save.save_png(save_path)
		if err == OK:
			print("Bild erfolgreich gespeichert: %s" % ProjectSettings.globalize_path(save_path))
		else:
			printerr("Fehler beim Speichern des Bildes unter %s! Fehlercode: %s" % [save_path, err])
		# self.image.flip_y() # Ggf. zurückflippen
	
	var log_entry = duration_str
	for key in render_stats:
		log_entry += " || %s: %s" % [key, str(render_stats[key])]
	log_entry += " || Bild: " + final_image_filename
	
	_write_to_log_file(log_entry)

func _write_to_log_file(log_string: String) -> void:
	var file = FileAccess.open(log_file_path, FileAccess.READ_WRITE)
	if file:
		file.seek_end()
		file.store_string(log_string + "\n")
		file.close()
	else:
		printerr("RenderLogger: Fehler beim Öffnen der Log-Datei zum Schreiben!")
