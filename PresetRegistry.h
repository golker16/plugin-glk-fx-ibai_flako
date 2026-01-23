// PresetRegistry.h
// Define la lista de presets que usa el processor (plugin::PresetRegistry::items)

#pragma once

#include "PluginProcessor.h"   // plugin::PresetItem, plugin::PresetRegistry, plugin::Knobs

#include "preset-vaquero.h"
#include "preset-mago.h"

#include <array>
#include <new> // placement-new

namespace plugin
{
    namespace preset_registry_detail
    {
        template <typename PresetT>
        static void constructThunk (void* mem)
        {
            ::new (mem) typename PresetT::State();
        }

        template <typename PresetT>
        static void destructThunk (void* mem)
        {
            using StateT = typename PresetT::State;
            reinterpret_cast<StateT*> (mem)->~StateT();
        }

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

    inline const std::array<PresetItem, 2> PresetRegistry::items = {
        PresetItem {
            Preset_Vaquero::kDisplayName,
            &preset_registry_detail::constructThunk<Preset_Vaquero>,
            &preset_registry_detail::prepareThunk  <Preset_Vaquero>,
            &preset_registry_detail::resetThunk    <Preset_Vaquero>,
            &preset_registry_detail::destructThunk <Preset_Vaquero>,
            &preset_registry_detail::processThunk  <Preset_Vaquero>
        },
        PresetItem {
            Preset_Mago::kDisplayName,
            &preset_registry_detail::constructThunk<Preset_Mago>,
            &preset_registry_detail::prepareThunk  <Preset_Mago>,
            &preset_registry_detail::resetThunk    <Preset_Mago>,
            &preset_registry_detail::destructThunk <Preset_Mago>,
            &preset_registry_detail::processThunk  <Preset_Mago>
        }
    };
} // namespace plugin


