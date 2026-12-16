#pragma once
//
// Pod model names in place of the "VEHICLE STATISTICS" header (racer select, the hangar's pod
// screens): each racer's own text, from assets/pod_model_names.txt in the game folder. The mod
// writes that file, listing all the racers, when it isn't there; a racer left empty keeps the
// game's header. The file is re-read when it changes, so edits show while the game runs.
//
// The header is the string swrRace_VehicleStatisticsSubMenu (0x004550d0) translates first,
// "/SCREENTEXT_475/~f4~sVehicle Statistics" at 0x004C4820. While that panel draws, the
// swrText_CreateTextEntry1 hook (swrModel_delta.cpp) asks pod_model_names_filter, which swaps the
// header's text for the shown racer's and gives the manufacturer line to draw under it. The shown racer is the one whose stats
// the panel draws: swrObjHang_ComputeUpgradedStats points swrScores[0].pilotId at its
// swrRacer_PodData entry before every screen shows the panel.
//
void pod_model_names_install_hooks();// before init_hooks
// The Mods > Pod Model Names panel: the on/off toggle ([pod_model_names] enabled in the INI).
void pod_model_names_register_panel();

// The text to draw for swrText_CreateTextEntry1's screenText; *maker: a manufacturer line to draw
// under it (in the header's font) at (x, y + kPodMakerDy), in kPodMakerRGB, with the header's
// alpha; or nullptr.
char* pod_model_names_filter(char* screenText, char** maker);

// A swrTextEntries1 slot whose text starts "~F" (the game's half-scale text) drawn at `scale` of the
// normal size instead, every time it is drawn while the slot holds that same text. Used by the race
// minimap's position numbers; cleared with text_entry1_scale_clear each HUD build.
void text_entry1_scale(int slot, float scale);
void text_entry1_scale_clear();
// The dark yellow of the stats panel's frame lines (the colour swrRace_VehicleStatisticsSubMenu
// sets on them).
constexpr int kPodMakerRGB[3] = {163, 190, 17};
// Below the header: its glyphs are about 5.5 high.
constexpr int kPodMakerDy = 7;
