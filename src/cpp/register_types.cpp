#include "register_types.h"
#include "ray.h"
#include "bvh_traverser.h"
#include "bvh_node.h"
#include "ray_math_utils.h"
#include "scene_data_holder.h"


// Wichtige Includes für die Initialisierung und Registrierung
#include <gdextension_interface.h>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>
#include "ray_tracer_instance_cpp.h" // Hinzufügen



using namespace godot;

void initialize_raytracer_utils_module(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;

    ClassDB::register_class<RayCPP>();
    ClassDB::register_class<BVHNodeCPP>();
    ClassDB::register_class<BVHTraverser>();
    ClassDB::register_class<RayMathUtils>();
    ClassDB::register_class<SceneDataHolder>();
	ClassDB::register_class<RayTracerInstanceCPP>();
}

void uninitialize_raytracer_utils_module(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
}

// Standard GDExtension Einstiegspunkt
extern "C" {
    GDExtensionBool GDE_EXPORT raytracer_utils_library_init(
        GDExtensionInterfaceGetProcAddress p_get_proc_address,
        GDExtensionClassLibraryPtr p_library,
        GDExtensionInitialization *r_initialization
    ) {
        // Erstelle das Initialisierungsobjekt
        godot::GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

        // Registriere unsere Initialisierungs- und Deinitialisierungsfunktionen
        init_obj.register_initializer(initialize_raytracer_utils_module);
        init_obj.register_terminator(uninitialize_raytracer_utils_module);
        // Setze das minimale Level, auf dem die Initialisierung stattfinden soll
        init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

        // Führe die Initialisierung durch und gib Erfolg/Misserfolg zurück
        return init_obj.init();
    }
} 