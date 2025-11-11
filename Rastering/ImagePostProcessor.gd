# ImagePostProcessor.gd
class_name ImagePostProcessor
extends RefCounted # Oder Object, wenn kein RefCounting gebraucht wird

enum ToneMappers { REINHARD, FILMIC_HABLE, NONE } # Kann auch global im Projekt sein

var active_tone_mapper: ToneMappers
var exposure: float = 1.0
var filmic_white_point: float = 5.0 # Oder als Parameter übergeben

func _init(p_active_mapper: ToneMappers = ToneMappers.REINHARD, p_exposure: float = 1.0, p_filmic_wp: float = 5.0):
	active_tone_mapper = p_active_mapper
	exposure = p_exposure
	filmic_white_point = p_filmic_wp

func _hable_channel(x: float) -> float:
	const A = 0.22; const B = 0.30; const C = 0.10; const D = 0.20; const E = 0.01; const F = 0.30;
	var num = (x * (A * x + C * B) + D * E);
	var den = (x * (A * x + B) + D * F);
	if den == 0.0: return 0.0;
	return (num / den) - (E / F);

func _apply_filmic_hable(color_in: Color) -> Color:
	var r = _hable_channel(color_in.r);
	var g = _hable_channel(color_in.g);
	var b = _hable_channel(color_in.b);
	var w = _hable_channel(filmic_white_point);
	if w == 0.0: w = 1.0;
	return Color(r / w, g / w, b / w, color_in.a);

func process_color(linear_color: Color) -> Color:
	var processed_color = linear_color * exposure;
	var tonemapped_color: Color;

	match active_tone_mapper:
		ToneMappers.REINHARD:
			tonemapped_color = processed_color / (processed_color + Color(1,1,1));
		ToneMappers.FILMIC_HABLE:
			tonemapped_color = _apply_filmic_hable(processed_color);
		ToneMappers.NONE:
			tonemapped_color = processed_color;
		_:
			tonemapped_color = processed_color / (processed_color + Color(1,1,1));
	
	var gamma = 2.2;
	var display_color = Color(
		pow(tonemapped_color.r, 1.0 / gamma),
		pow(tonemapped_color.g, 1.0 / gamma),
		pow(tonemapped_color.b, 1.0 / gamma),
		linear_color.a
	);
	return display_color.clamp();
