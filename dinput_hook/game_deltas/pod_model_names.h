#pragma once
//
// Pod model names in place of the "VEHICLE STATISTICS" header (racer select, the hangar's pod
// screens): each racer's own text, from assets/pod_model_names.txt in the game folder. The mod
// writes that file, listing all the racers, when it isn't there; a racer left empty keeps the
// game's header. The file is re-read when it changes, so edits show while the game runs.
//
// The header is the string swrRace_VehicleStatisticsSubMenu (0x004550d0) translates first,
// "/SCREENTEXT_475/~f4~sVehicle Statistics" at 0x004C4820. While that panel draws, the hooked
// swrText_Translate returns the shown racer's text for it. The shown racer is the one whose stats
// the panel draws: swrObjHang_ComputeUpgradedStats points swrScores[0].pilotId at its
// swrRacer_PodData entry before every screen shows the panel.
//
void pod_model_names_install_hooks();// before init_hooks
