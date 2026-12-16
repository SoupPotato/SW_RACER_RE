//
// Pod model names in place of the "VEHICLE STATISTICS" header -- see pod_model_names.h.
//
#include "pod_model_names.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <cmath>
#include <cstring>
#include <windows.h>

extern "C" {
#include <Swr/swrRace.h>
#include <Swr/swrText.h>
#include <globals.h>
extern FILE* hook_log;
void hook_function(const char* function_name, uint32_t original_address, uint8_t* hook_address);
}

#include "../hook_helper.h"
#include "../config.h"
#include "../debug_ui.h"

#include <imgui.h>

namespace {
    constexpr int kSlots = 23;// swrRacer_PodData
    // The two cheat racers, after the 23: the cheat codes write them over a slot's model and names
    // (0x0044b530 / 0x0044b5e0), so a slot whose name points at theirs is them.
    struct CheatRacer {
        int slot;
        const char* name_ptr;// what the cheat puts in swrRacer_PodData[slot].name
        const char* name;    // their line in the file
        const char* replaced;// the slot's own racer, for its line while the cheat is on
    };
    const CheatRacer kCheatRacers[] = {
        {8, (const char*) 0x004C3B14, "Jinn Reeso", "Mars Guo"},
        {22, (const char*) 0x004C3B24, "Cy Yunga", "\"Bullseye\" Navior"},
    };
    constexpr int kRacers = kSlots + 2;
    const char* kFile = "./assets/pod_model_names.txt";
    // "/SCREENTEXT_475/~f4~sVehicle Statistics": the header the panel translates first.
    char* const kHeader = (char*) 0x004C4820;
    // The header's font and spacing codes, kept for the racer's text.
    const char* kHeaderStyle = "~f4~s";
    // The manufacturer line under it, in the same font (drawn smaller, see shrink_panel).
    const char* kMakerStyle = "~f4~s";

    // The Mods > Pod Model Names toggle ([pod_model_names] enabled in SW_RACER_RE.ini). Off: the
    // game's own header and full-size panel, the file left unread.
    const char* kSec = "pod_model_names";
    bool g_enabled = true;

    bool g_in_panel = false;
    const char* g_header = nullptr;// the header's translated text, while the panel draws
    int g_racer = -1;// the racer the panel shows
    std::array<std::string, kRacers> g_text;// as drawn; empty: keep the game's header
    std::array<std::string, kRacers> g_maker;// as drawn; empty: no manufacturer line
    bool g_loaded = false;
    std::filesystem::file_time_type g_file_time{};
    std::chrono::steady_clock::time_point g_checked{};

    std::string translate(char* s) {
        if (s == nullptr)
            return {};
        const char* t = swrText_Translate(s);
        return t ? t : "";
    }

    // "Ark "Bumpy" Roose" -> "arkbumpyroose": how a line's name is matched to a racer.
    std::string letters(const std::string& s) {
        std::string out;
        for (const char c: s) {
            if (c >= 'A' && c <= 'Z')
                out += (char) (c - 'A' + 'a');
            else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                out += c;
        }
        return out;
    }

    // A racer's full name as the game shows it, without its formatting codes ("~x").
    std::string racer_name(int i) {
        if (i >= kSlots)
            return kCheatRacers[i - kSlots].name;
        for (const CheatRacer& c: kCheatRacers) {
            if (c.slot == i && swrRacer_PodData[i].name == c.name_ptr)
                return c.replaced;
        }
        std::string raw = translate(swrRacer_PodData[i].name) + " " + translate(swrRacer_PodData[i].lastname), out;
        for (size_t k = 0; k < raw.size(); k++) {
            if (raw[k] == '~' && k + 1 < raw.size()) {
                k++;
                continue;
            }
            out += raw[k];
        }
        while (!out.empty() && out.back() == ' ')
            out.pop_back();
        return out;
    }

    std::string trim(const std::string& s) {
        const size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos)
            return {};
        return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
    }

    void write_template() {
        FILE* f = fopen(kFile, "wb");
        if (f == nullptr)
            return;
        fputs("# Pod model names, shown in place of \"VEHICLE STATISTICS\" when picking a racer (SW_RACER_RE).\r\n"
              "# Write each racer's text after the '='. A racer left empty keeps \"VEHICLE STATISTICS\".\r\n"
              "# After a '|', the manufacturer, shown smaller underneath in dark yellow:\r\n"
              "#   Racer Name = model name | manufacturer\r\n"
              "# Changes show while the game runs.\r\n\r\n",
              f);
        for (int i = 0; i < kRacers; i++)
            fprintf(f, "%s = \r\n", racer_name(i).c_str());
        fclose(f);
        fprintf(hook_log, "[PodModelNames] wrote %s (fill in each racer's text)\n", kFile);
        fflush(hook_log);
    }

    void load() {
        g_text = {};
        g_maker = {};
        std::ifstream f(kFile, std::ios::binary);
        if (!f)
            return;
        std::array<std::string, kRacers> keys;
        for (int i = 0; i < kRacers; i++)
            keys[i] = letters(racer_name(i));
        std::string line;
        int n = 0;
        while (std::getline(f, line)) {
            line = trim(line);
            const size_t eq = line.find('=');
            if (line.empty() || line[0] == '#' || eq == std::string::npos)
                continue;
            // "model | manufacturer" (either may be empty)
            const std::string key = letters(line.substr(0, eq)), value = line.substr(eq + 1);
            const size_t bar = value.find('|');
            const std::string text = trim(value.substr(0, bar)),
                              maker = bar == std::string::npos ? std::string() : trim(value.substr(bar + 1));
            if (text.empty() && maker.empty())
                continue;
            bool matched = false;
            for (int i = 0; i < kRacers; i++) {
                if (key == keys[i] || key == std::to_string(i)) {
                    if (!text.empty())
                        g_text[i] = kHeaderStyle + text;
                    if (!maker.empty())
                        g_maker[i] = kMakerStyle + maker;
                    matched = true;
                    n++;
                }
            }
            if (!matched) {
                fprintf(hook_log, "[PodModelNames] %s: no racer named \"%s\"\n", kFile, trim(line.substr(0, eq)).c_str());
                fflush(hook_log);
            }
        }
        fprintf(hook_log, "[PodModelNames] %d racer(s) have a model name\n", n);
        fflush(hook_log);
    }

    // Loads the file the first time and again when it changes (checked once a second at most).
    void refresh() {
        const auto now = std::chrono::steady_clock::now();
        if (g_loaded && now - g_checked < std::chrono::seconds(1))
            return;
        g_checked = now;
        std::error_code ec;
        if (!std::filesystem::exists(kFile, ec)) {
            if (g_loaded)
                return;// deleted while running: keep what was read
            write_template();
        }
        const auto t = std::filesystem::last_write_time(kFile, ec);
        if (g_loaded && !ec && t == g_file_time)
            return;
        g_loaded = true;
        g_file_time = ec ? std::filesystem::file_time_type{} : t;
        load();
    }

    // The racer whose stats the panel shows (see pod_model_names.h), or -1.
    int shown_racer() {
        const char* p = (const char*) swrScores[0].pilotId;
        const char* base = (const char*) &swrRacer_PodData[0];
        if (p < base || p >= base + sizeof(swrRacerData) * kSlots || (p - base) % sizeof(swrRacerData) != 0)
            return -1;
        const int slot = (int) ((p - base) / sizeof(swrRacerData));
        for (int k = 0; k < 2; k++) {
            if (kCheatRacers[k].slot == slot && swrRacer_PodData[slot].name == kCheatRacers[k].name_ptr)
                return kSlots + k;
        }
        return slot;
    }

    // ---- The shrunk panel (a racer with a model name) ----
    //
    // swrRace_VehicleStatisticsSubMenu places its box (sprite 0x57 at x, y), the row lines
    // (0x58..0x5e, the first at y + 5), decorations (0x5f, 0x60), the selected-row highlight (0x61)
    // and one or two bar sprites per stat (0x82 + the counter at 0x50c928), and adds a text entry
    // per row label ("~f4~sTraction", ...). After it returns, all of that is scaled by kShrink about
    // the box's top-left corner, for a racer with a model name, and moved down by kDrop when it has a
    // manufacturer line too.
    // Sprites: positions and sizes. Labels: positions, and their "~f" becomes "~F" (half scale),
    // with the half-scale factor (the 0.5 at 0x004ac64c, which also scales the draw position) set to
    // kShrink while those labels render (swrText_RenderString_delta).
    constexpr float kShrink = 0.9f;
    // Then moved down this far, so the box's top edge clears the manufacturer line (kPodMakerDy below
    // the header, as tall as it).
    constexpr int kDrop = 9;
    // The manufacturer line's size, against the header's.
    constexpr float kMakerScale = 0.75f;
    constexpr short kPanelFirst = 0x57, kPanelLast = 0x61, kBarBase = 0x82;
    constexpr int kPanelSprites = kPanelLast - kPanelFirst + 1;
    constexpr short kUnset = -32768;
    int& g_bar_counter = *(int*) 0x0050c928;
    float* const kHalfScale = (float*) 0x004ac64c;
    constexpr uintptr_t kRenderString = 0x0042ec50;// swrText_RenderString(char*)

    struct Dim {
        float w = 0, h = 0;
        bool have = false;
    };
    std::array<Dim, kPanelSprites> g_base;   // the panel sprites' own sizes
    std::array<Dim, kPanelSprites> g_applied;// the sizes we set last panel
    std::array<float, 128> g_slot_scale{};   // text entries' half-scale factor (0: as is)
    int g_header_slot = -1;

    float scale_about(short v, int anchor, int drop = 0) {
        return anchor + (v - anchor) * kShrink + drop;
    }

    void set_half_scale(float f) {
        if (*kHalfScale == f)
            return;
        DWORD old;
        if (VirtualProtect(kHalfScale, sizeof(float), PAGE_READWRITE, &old)) {
            *kHalfScale = f;
            VirtualProtect(kHalfScale, sizeof(float), old, &old);
        }
    }

    // A row label as half scale: "~f4~sTraction" -> "~F4~sTraction" (swrText_RenderString reads
    // "~f"/"~F" only at the start of a string).
    void label_half_scale(char* text) {
        if (text[0] == '~' && text[1] == 'f') {
            text[1] = 'F';
            return;
        }
        const size_t n = strlen(text);
        if (n + 3 < 128) {
            memmove(text + 3, text, n + 1);
            memcpy(text, "~F4", 3);
        }
    }

    void shrink_panel(int text_before, int bars_before, const std::array<bool, kPanelSprites>& placed) {
        const int drop = g_maker[g_racer].empty() ? 0 : kDrop;
        if (!placed[0] || !placed[1])
            return;
        // Sprites, about the box's left edge and the first row line (as stored, centering included).
        const int ax = swrSprite_array[kPanelFirst].x, ay = swrSprite_array[kPanelFirst].y;
        auto scale_sprite = [&](short id) {
            swrSprite& s = swrSprite_array[id];
            s.x = (short) lroundf(scale_about(s.x, ax));
            s.y = (short) lroundf(scale_about(s.y, ay, drop));
            s.width *= kShrink;
            s.height *= kShrink;
        };
        for (int i = 0; i < kPanelSprites; i++) {
            if (!placed[i])
                continue;
            scale_sprite((short) (kPanelFirst + i));
            const swrSprite& s = swrSprite_array[kPanelFirst + i];
            g_applied[i] = {s.width, s.height, true};
        }
        for (int c = bars_before; c < g_bar_counter; c++) {
            if (kBarBase + c >= 0 && kBarBase + c < 251)
                scale_sprite((short) (kBarBase + c));
        }

        // Labels. The header was drawn at (x + 5, y - 4) in text space, its centering shift included,
        // so the anchor (x, y) is 5 left of it and 4 below.
        if (g_header_slot < 0 || g_header_slot >= swrTextEntries1Count)
            return;
        const int tx = swrTextEntries1Pos[g_header_slot][0] - 5, ty = swrTextEntries1Pos[g_header_slot][1] + 4;
        for (int k = text_before; k < swrTextEntries1Count && k < 128; k++) {
            char* text = swrTextEntries1Text[k];
            if (k == g_header_slot || (g_racer >= 0 && !g_maker[g_racer].empty() && strcmp(text, g_maker[g_racer].c_str()) == 0))
                continue;
            // Drawn at kShrink, which scales the position too: store it divided by kShrink.
            short* pos = swrTextEntries1Pos[k];
            pos[0] = (short) lroundf(scale_about(pos[0], tx) / kShrink);
            pos[1] = (short) lroundf(scale_about(pos[1], ty, drop) / kShrink);
            label_half_scale(text);
            g_slot_scale[k] = kShrink;
        }
    }

    void swrRace_VehicleStatisticsSubMenu_delta(void* param_1, float param_2, float param_3) {
        const bool on = g_enabled;
        if (on)
            refresh();
        g_racer = on ? shown_racer() : -1;
        // what the panel will hand to swrText_CreateTextEntry1 (nothing to swap while off)
        g_header = on ? swrText_Translate(kHeader) : nullptr;
        g_header_slot = -1;
        g_slot_scale.fill(0.0f);

        // Undo last panel's sizes (a size that changed since is the sprite's new own size), and mark
        // the positions so the ones this panel doesn't place are left alone.
        std::array<short, kPanelSprites> old_x, old_y;
        for (int i = 0; i < kPanelSprites; i++) {
            swrSprite& s = swrSprite_array[kPanelFirst + i];
            if (!(g_applied[i].have && s.width == g_applied[i].w && s.height == g_applied[i].h))
                g_base[i] = {s.width, s.height, true};
            s.width = g_base[i].w;
            s.height = g_base[i].h;
            g_applied[i].have = false;
            old_x[i] = s.x;
            old_y[i] = s.y;
            s.x = kUnset;
        }
        const int text_before = swrTextEntries1Count, bars_before = g_bar_counter;

        g_in_panel = true;
        hook_call_original(swrRace_VehicleStatisticsSubMenu, param_1, param_2, param_3);
        g_in_panel = false;
        g_header = nullptr;

        std::array<bool, kPanelSprites> placed;
        for (int i = 0; i < kPanelSprites; i++) {
            swrSprite& s = swrSprite_array[kPanelFirst + i];
            placed[i] = s.x != kUnset;
            if (!placed[i]) {
                s.x = old_x[i];
                s.y = old_y[i];
            }
        }
        if (g_racer >= 0 && !g_text[g_racer].empty())
            shrink_panel(text_before, bars_before, placed);

        // The manufacturer line, at kMakerScale (its top-left kept where it was placed).
        for (int k = text_before; g_racer >= 0 && !g_maker[g_racer].empty() && k < swrTextEntries1Count && k < 128; k++) {
            char* text = swrTextEntries1Text[k];
            if (k == g_header_slot || strcmp(text, g_maker[g_racer].c_str()) != 0)
                continue;
            short* pos = swrTextEntries1Pos[k];
            pos[0] = (short) lroundf(pos[0] / kMakerScale);
            pos[1] = (short) lroundf(pos[1] / kMakerScale);
            label_half_scale(text);
            g_slot_scale[k] = kMakerScale;
            break;
        }
    }

    // Entries drawn at a set size every time they are drawn (the fixed-timestep render can draw a
    // tick's entries more than once), while the slot still holds the same text.
    struct KeptScale {
        float scale = 0.0f;
        char text[16] = {};
    };
    std::array<KeptScale, 128> g_kept{};

    void swrText_RenderString_delta(char* text) {
        using RenderString = void (*)(char*);
        {
            const ptrdiff_t off = text - &swrTextEntries1Text[0][0];
            if (off >= 0 && off < 128 * 128 && off % 128 == 0) {
                const KeptScale& k = g_kept[off / 128];
                if (k.scale > 0.0f && strcmp(text, k.text) == 0) {
                    set_half_scale(k.scale);
                    hook_call_original((RenderString) kRenderString, text);
                    set_half_scale(0.5f);
                    return;
                }
            }
        }
        const ptrdiff_t off = text - &swrTextEntries1Text[0][0];
        if (off >= 0 && off < 128 * 128 && off % 128 == 0 && g_slot_scale[off / 128] > 0.0f) {
            const float scale = g_slot_scale[off / 128];
            g_slot_scale[off / 128] = 0.0f;
            set_half_scale(scale);
            hook_call_original((RenderString) kRenderString, text);
            set_half_scale(0.5f);
            return;
        }
        hook_call_original((RenderString) kRenderString, text);
    }

    void panel() {
        if (ImGui::Checkbox("Show pod model names", &g_enabled)) {
            config::set_bool(kSec, "enabled", g_enabled);
            config::save();
        }
        ImGui::SetItemTooltip("In place of \"VEHICLE STATISTICS\" when picking a racer: each racer's model\n"
                              "name and manufacturer from assets/pod_model_names.txt, over a smaller\n"
                              "stats box. Off: the game's own header and stats box.");
        ImGui::TextDisabled("Edit %s: changes show while the game runs.", kFile);
    }
    DebugPanel g_panel = {.category = "Mods", .name = "Pod Model Names", .draw = panel, .dev_only = false};
}// namespace

void pod_model_names_register_panel() {
    g_enabled = config::get_int(kSec, "enabled", 1) != 0;
    debug_ui_register(&g_panel);
}

void text_entry1_scale(int slot, float scale) {
    if (slot < 0 || slot >= 128 || strlen(swrTextEntries1Text[slot]) >= sizeof(g_kept[0].text))
        return;
    g_kept[slot].scale = scale;
    strcpy(g_kept[slot].text, swrTextEntries1Text[slot]);
}

void text_entry1_scale_clear() {
    for (auto& k: g_kept)
        k.scale = 0.0f;
}

char* pod_model_names_filter(char* screenText, char** maker) {
    *maker = nullptr;
    if (!g_in_panel || screenText == nullptr || screenText != g_header)
        return screenText;
    g_header = nullptr;// once per panel
    g_header_slot = swrTextEntries1Count;// the entry the header is about to become
    if (g_racer < 0)
        return screenText;
    if (!g_maker[g_racer].empty())
        *maker = g_maker[g_racer].data();
    return g_text[g_racer].empty() ? screenText : g_text[g_racer].data();
}

void pod_model_names_install_hooks() {
    // swrText_CreateTextEntry1 is already hooked (swrModel_delta.cpp), which calls
    // pod_model_names_filter: a second hook on it re-entered itself until the stack overflowed.
    hook_replace(swrRace_VehicleStatisticsSubMenu, swrRace_VehicleStatisticsSubMenu_delta);
    hook_function("swrText_RenderString", (uint32_t) kRenderString, (uint8_t*) swrText_RenderString_delta);
}
