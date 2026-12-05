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

extern "C" {
#include <Swr/swrRace.h>
#include <Swr/swrText.h>
#include <globals.h>
extern FILE* hook_log;
}

#include "../hook_helper.h"

namespace {
    constexpr int kRacers = 23;
    const char* kFile = "./assets/pod_model_names.txt";
    // "/SCREENTEXT_475/~f4~sVehicle Statistics": the header the panel translates first.
    char* const kHeader = (char*) 0x004C4820;
    // The header's font and spacing codes, kept for the racer's text.
    const char* kHeaderStyle = "~f4~s";
    // The manufacturer line under it: the game's default (smaller) font, in the dark yellow of the
    // panel's frame lines (the colour swrRace_VehicleStatisticsSubMenu sets on them), this far down.
    const char* kMakerStyle = "~s";
    constexpr int kMakerRGB[3] = {163, 190, 17};
    constexpr int kMakerDy = 11;

    bool g_in_panel = false;
    const char* g_header_drawn = nullptr;// what Translate returned for the header this panel
    std::array<std::string, kRacers> g_text;// as drawn; empty: keep the game's header
    std::array<std::string, kRacers> g_maker;// as drawn; empty: no manufacturer line
    bool g_loaded = false;
    std::filesystem::file_time_type g_file_time{};
    std::chrono::steady_clock::time_point g_checked{};

    std::string translate(char* s) {
        if (s == nullptr)
            return {};
        const char* t = hook_call_original(swrText_Translate, s);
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
        if (p < base || p >= base + sizeof(swrRacerData) * kRacers || (p - base) % sizeof(swrRacerData) != 0)
            return -1;
        return (int) ((p - base) / sizeof(swrRacerData));
    }

    void swrRace_VehicleStatisticsSubMenu_delta(void* param_1, float param_2, float param_3) {
        g_in_panel = true;
        g_header_drawn = nullptr;
        hook_call_original(swrRace_VehicleStatisticsSubMenu, param_1, param_2, param_3);
        g_in_panel = false;
        g_header_drawn = nullptr;
    }

    char* swrText_Translate_delta(char* text) {
        if (g_in_panel && text == kHeader) {
            refresh();
            const int i = shown_racer();
            char* out = i >= 0 && !g_text[i].empty() ? g_text[i].data() : hook_call_original(swrText_Translate, text);
            g_header_drawn = out;
            return out;
        }
        return hook_call_original(swrText_Translate, text);
    }

    // The header's text entry: the manufacturer line goes right under it, at the same x and fade.
    void swrText_CreateTextEntry1_delta(int x, int y, int r, int g, int b, int a, char* screenText) {
        hook_call_original(swrText_CreateTextEntry1, x, y, r, g, b, a, screenText);
        if (!g_in_panel || screenText == nullptr || screenText != g_header_drawn)
            return;
        g_header_drawn = nullptr;// once per panel
        const int i = shown_racer();
        if (i >= 0 && !g_maker[i].empty())
            hook_call_original(swrText_CreateTextEntry1, x, y + kMakerDy, kMakerRGB[0], kMakerRGB[1], kMakerRGB[2], a,
                               g_maker[i].data());
    }
}// namespace

void pod_model_names_install_hooks() {
    hook_replace(swrRace_VehicleStatisticsSubMenu, swrRace_VehicleStatisticsSubMenu_delta);
    hook_replace(swrText_Translate, swrText_Translate_delta);
    hook_replace(swrText_CreateTextEntry1, swrText_CreateTextEntry1_delta);
}
