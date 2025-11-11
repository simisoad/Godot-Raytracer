class_name MedianDenoiser
extends RefCounted

static func denoise_image(input_image: Image, kernel_size: int = 3) -> Image:
	if not input_image or input_image.is_empty():
		printerr("MedianDenoiser: Input image is invalid.")
		return input_image

	if kernel_size % 2 == 0:
		printerr("MedianDenoiser: Kernel size must be odd.")
		kernel_size += 1 # Mache es ungerade

	var width = input_image.get_width()
	var height = input_image.get_height()
	var output_image = Image.create(width, height, false, input_image.get_format())
	# Wichtig: input_image sollte nicht gelockt sein, wenn du get_pixel verwendest.
	# Wenn es von einem Thread kommt, stelle sicher, dass es sicher ist.

	var half_kernel = kernel_size / 2
	var r_values: Array[float] = []
	var g_values: Array[float] = []
	var b_values: Array[float] = []

	for y in range(height):
		for x in range(width):
			r_values.clear()
			g_values.clear()
			b_values.clear()

			for ky in range(-half_kernel, half_kernel + 1):
				for kx in range(-half_kernel, half_kernel + 1):
					var px = clamp(x + kx, 0, width - 1)
					var py = clamp(y + ky, 0, height - 1)
					
					var neighbor_color = input_image.get_pixel(px, py)
					r_values.append(neighbor_color.r)
					g_values.append(neighbor_color.g)
					b_values.append(neighbor_color.b)
			
			r_values.sort()
			g_values.sort()
			b_values.sort()
			
			var median_idx = r_values.size() / 2
			var median_color = Color(
				r_values[median_idx],
				g_values[median_idx],
				b_values[median_idx],
				input_image.get_pixel(x, y).a # Alpha beibehalten
			)
			output_image.set_pixel(x, y, median_color)

	return output_image
