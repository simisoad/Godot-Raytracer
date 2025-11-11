class_name Light

var position: Vector3
var size: float
var samples: int
var color: Color
var intensity: float
var attenuation_constant: float
var attenuation_linear: float
var attenuation_quadratic: float

func _init(
	position: Vector3,
	color: Color,
	size: float = 1000.0,
	samples: int = 4,
	intensity: float = 1.0,
	constant: float = 1.0,
	linear: float = 0.0, #Sonnenlicht als normalfall = 0.0
	quadratic: float = 0.0 #Sonnenlicht als normalfall = 0.0
) -> void:
	self.position = position
	self.size = size
	self.samples = samples
	self.color = color
	self.intensity = intensity
	self.attenuation_constant = constant
	self.attenuation_linear = linear
	self.attenuation_quadratic = quadratic
	
func calculate_attenuation(distance: float) -> float:
	return 1.0 / (
		attenuation_constant +
		attenuation_linear * distance +
		attenuation_quadratic * distance * distance
	)
