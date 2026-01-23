// PresetRegistry.h
// Define la lista de presets que usa el processor (plugin::PresetRegistry::items)
//
// Este header **NO** debe declarar otro `struct PresetRegistry` distinto:
// el tipo ya vive en PluginProcessor.h dentro de `namespace plugin`.

#pragma once

#include "PluginProcessor.h"   // plugin::PresetItem, plugin::PresetRegistry, plugin::Knobs

// Presets disponibles
#include "preset-Neve1073.h"
#include "preset-API312512.h"

#include <array>
#include <new> // placement-new

namespace plugin
{
    namespace preset_registry_detail
    {
        // Wrappers para ciclo de vida del State (placement-new / destructor)
        template <typename PresetT>
        static void constructThunk (void* mem)
        {
            ::new (mem) typename PresetT::State();
        }

        template <typename PresetT>
        static void destructThunk (void* mem)
        {
            // OJO: no usar st->~State(); (no compila por lookup del nombre).
            using StateT = typename PresetT::State;
            reinterpret_cast<StateT*> (mem)->~StateT();
        }

        // Wrappers para API uniforme
        template <typename PresetT>
        static void prepareThunk (void* mem, float sr)
        {
            auto& st = *reinterpret_cast<typename PresetT::State*> (mem);
            PresetT::prepare (st, sr);
        }

        template <typename PresetT>
        static void resetThunk (void* mem)
        {
            auto& st = *reinterpret_cast<typename PresetT::State*> (mem);
            PresetT::reset (st);
        }

        template <typename PresetT>
        static float processThunk (void* mem, float x, const Knobs& k)
        {
            auto& st = *reinterpret_cast<typename PresetT::State*> (mem);
            return PresetT::process (st, x, k);
        }
    } // namespace preset_registry_detail

    // -------------------------------------------------------------------------
    // DEFINICIÓN de plugin::PresetRegistry::items
    // `inline` para evitar "multiple definition" si este header se incluye
    // en más de un .cpp.
    // -------------------------------------------------------------------------
    inline const std::array<PresetItem, 2> PresetRegistry::items = {
        PresetItem {
            Preset_Neve1073::kDisplayName,
            &preset_registry_detail::constructThunk<Preset_Neve1073>,
            &preset_registry_detail::prepareThunk  <Preset_Neve1073>,
            &preset_registry_detail::resetThunk    <Preset_Neve1073>,
            &preset_registry_detail::destructThunk <Preset_Neve1073>,
            &preset_registry_detail::processThunk  <Preset_Neve1073>
        },
        PresetItem {
            Preset_API312512::kDisplayName,
            &preset_registry_detail::constructThunk<Preset_API312512>,
            &preset_registry_detail::prepareThunk  <Preset_API312512>,
            &preset_registry_detail::resetThunk    <Preset_API312512>,
            &preset_registry_detail::destructThunk <Preset_API312512>,
            &preset_registry_detail::processThunk  <Preset_API312512>
        }
    };
} // namespace plugin


