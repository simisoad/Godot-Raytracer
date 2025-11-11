# RenderScheduler.gd
class_name RenderScheduler
extends RefCounted # Oder Object

signal block_ready_for_update(x_start: int, y_start: int, block_width: int, block_height: int, block_data: Array)
signal rendering_complete

var image_size: Vector2
var min_recursion_size: int
var max_threads: int

var work_queue: Array = []
var queue_mutex: Mutex = Mutex.new()
var completed_blocks: int = 0
var total_render_blocks: int = 0
var threads: Array[Thread] = []
var should_exit_threads: bool = false # Um Threads sauber zu beenden
var all_blocks_initially_queued: bool = false

# Referenz auf die Funktion, die ein einzelnes Pixelpaket rendert
var process_block_pixel_callable: Callable # Wird von rastern_3d übergeben

var _all_pixel_blocks_processed_by_main_thread: bool = false

func _init(p_image_size: Vector2, p_min_recursion_size: int, p_max_threads: int, p_process_block_callable: Callable):
	image_size = p_image_size
	min_recursion_size = p_min_recursion_size
	max_threads = p_max_threads
	process_block_pixel_callable = p_process_block_callable

func start_rendering():
	work_queue.clear()
	completed_blocks = 0
	should_exit_threads = false
	all_blocks_initially_queued = false

	total_render_blocks = _calculate_expected_final_blocks(image_size.x, image_size.y)
	print("RenderScheduler: Erwartete finale Blöcke: ", total_render_blocks)

	var initial_task = {"x": 0, "y": 0, "width": image_size.x, "height": image_size.y}
	work_queue.append(initial_task)
	all_blocks_initially_queued = true # Markieren, dass der Startblock in der Queue ist

	threads.resize(max_threads)
	for i in max_threads:
		if threads[i] != null and threads[i].is_started():
			# Alte Threads sollten vor einem Neustart beendet werden,
			# aber für einen einfachen Renderer, der nur einmal läuft, ist das ok.
			pass
		threads[i] = Thread.new()
		var callable: Callable = Callable(self, "_thread_worker_loop").bind(i)
		threads[i].start(callable) # Umbenannt zu _thread_worker_loop

func stop_rendering(): # Um Threads sauber zu beenden, falls nötig
	should_exit_threads = true
	# Warte optional auf Threads, wenn sie in einer Schleife sind und `should_exit` prüfen
	# for thread in threads:
	#    if thread != null and thread.is_started():
	#        thread.wait_to_finish() # Kann blockieren, wenn Threads nicht schnell genug beenden

func _calculate_expected_final_blocks(rect_width: int, rect_height: int) -> int:
	# Deine bestehende Logik hier...
	if rect_width <= 0 or rect_height <= 0: return 0
	if max(rect_width, rect_height) <= min_recursion_size: return 1
	var hw: int = rect_width / 2; var hh: int = rect_height / 2; var count: int = 0
	if hw > 0 and hh > 0: count += _calculate_expected_final_blocks(hw, hh)
	if (rect_width - hw) > 0 and hh > 0: count += _calculate_expected_final_blocks(rect_width - hw, hh)
	if hw > 0 and (rect_height - hh) > 0: count += _calculate_expected_final_blocks(hw, rect_height - hh)
	if (rect_width - hw) > 0 and (rect_height - hh) > 0: count += _calculate_expected_final_blocks(rect_width - hw, rect_height - hh)
	return count

func _thread_worker_loop(thread_id: int):
	while not should_exit_threads: # Schleife, bis Beendigung signalisiert wird
		var task: Dictionary = {}
		var task_available: bool = false
		
		queue_mutex.lock()
		if not work_queue.is_empty():
			task_available = true
			task = work_queue.pop_front()
		var current_completed_count = completed_blocks # Für den Check nach dem Unlock
		queue_mutex.unlock()

		if task_available:
			var x: int = task["x"]; var y: int = task["y"]; var w: int = task["width"]; var h: int = task["height"]
			if w <= 0 or h <= 0: continue

			if max(w, h) <= min_recursion_size:
				var render_w = min(w, image_size.x - x); var render_h = min(h, image_size.y - y)
				if render_w > 0 and render_h > 0:
					# Rufe die übergebene Funktion auf, um den Block zu rendern
					var block_data: Array = process_block_pixel_callable.call(x, y, render_w, render_h, thread_id)
					block_ready_for_update.emit(x, y, render_w, render_h, block_data)
			else:
				var hw: int = w / 2; var hh: int = h / 2
				var tasks_to_add: Array[Dictionary] = []
				if hw > 0 and hh > 0: tasks_to_add.append({"x": x, "y": y, "width": hw, "height": hh})
				if (w - hw) > 0 and hh > 0: tasks_to_add.append({"x": x + hw, "y": y, "width": w - hw, "height": hh})
				if hw > 0 and (h - hh) > 0: tasks_to_add.append({"x": x, "y": y + hh, "width": hw, "height": h - hh})
				if (w - hw) > 0 and (h - hh) > 0: tasks_to_add.append({"x": x + hw, "y": y + hh, "width": w - hw, "height": h - hh})
				
				if not tasks_to_add.is_empty():
					queue_mutex.lock()
					for sub_task in tasks_to_add: work_queue.append(sub_task)
					queue_mutex.unlock()
		else: # Keine Aufgabe in der Queue
			queue_mutex.lock()
			var still_processing_in_main = not _all_pixel_blocks_processed_by_main_thread
			var queue_really_empty = work_queue.is_empty()
			queue_mutex.unlock()

			if queue_really_empty and not still_processing_in_main: # Oder `_all_pixel_blocks_processed_by_main_thread`
				if not should_exit_threads: # Nur einmal emittieren
					rendering_complete.emit()
					should_exit_threads = true # Threads können sich jetzt beenden
			OS.delay_msec(10)

# Diese Methode wird vom Hauptthread aufgerufen, wenn ein Block in das Bild geschrieben wurde
#func increment_completed_blocks_and_check_finish() -> bool:
	#var is_finished = false
	#queue_mutex.lock() # Obwohl completed_blocks nur vom Hauptthread geändert wird, schadet der Mutex hier nicht für den Lesezugriff.
	#completed_blocks += 1
	#if completed_blocks >= total_render_blocks:
		#is_finished = true
		## Hier könnte man auch direkt das Signal `rendering_complete` emittieren,
		## aber es ist besser, wenn rastern_3d.gd das steuert.
	#queue_mutex.unlock()
	#return is_finished
	
func increment_completed_blocks_and_check_finish() -> bool:
	var is_finished = false
	queue_mutex.lock()
	completed_blocks += 1
	if completed_blocks >= total_render_blocks:
		is_finished = true
		_all_pixel_blocks_processed_by_main_thread = true # Signalisiere dem Scheduler
		# Hier nicht direkt das Signal emittieren, das macht der Scheduler, wenn seine Queue auch leer ist.
	queue_mutex.unlock()
	return is_finished
	
