#ifndef MATERIAL_DATA_H
#define MATERIAL_DATA_H

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/classes/image.hpp> // Für Ref<Image>
#include <godot_cpp/classes/ref.hpp>   // Für Ref<>

namespace godot {

    struct CppMaterialData {
        Color base_albedo_tint;
        Ref<Image> albedo_image;

        real_t roughness_value;
        Ref<Image> roughness_image;

        real_t metalness_value;
        Ref<Image> metalness_image;

        Color emission_color_from_texture_or_tint;
        real_t emission_strength;
        Ref<Image> emission_image;

        real_t transparency;
        real_t refractive_index;
        Color absorption_color;
        real_t absorption_density;

        Ref<Image> normal_image;

        CppMaterialData() :
            base_albedo_tint(1.0f, 1.0f, 1.0f, 1.0f),
            roughness_value(0.5f),
            metalness_value(0.0f),
            emission_color_from_texture_or_tint(0.0f, 0.0f, 0.0f, 1.0f),
            emission_strength(0.0f),
            transparency(0.0f),
            refractive_index(1.5f),
            absorption_color(1.0f, 1.0f, 1.0f, 1.0f),
            absorption_density(0.0f) {
        }
    };

} // namespace godot

#endif // MATERIAL_DATA_H