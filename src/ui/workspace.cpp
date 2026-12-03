#include "ui/workspace.h"
#include "app_info.h"
#include "ui/theme.h"
#include "ui/instruments.h"
#include "IconsMaterialDesign.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace tpl::ui {
namespace {

Fonts loaded_fonts;

ImVec4 col(ImU32 color) { return ImGui::ColorConvertU32ToFloat4(color); }

// Sizes are in multiples of the current font size so every hand-placed gap
// follows the interface scale without a separate multiplier.
float em(float value) { return value * ImGui::GetFontSize(); }

// "icon  Text###Text": the visible label carries the icon, the id is the
// plain text so tests and saved state can address it without the glyph.
std::string labelled(const char* icon, const char* text) {
    return std::string(icon) + "  " + text + "###" + text;
}

bool menu_item(const char* icon, const char* text, const char* shortcut = nullptr, bool selected = false, bool enabled = true) {
    return ImGui::MenuItem(labelled(icon, text).c_str(), shortcut, selected, enabled);
}

void heading(const char* text, float size = 1.0f) {
    ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * size);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().heading));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void muted(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textMuted));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

// Small uppercase-style section caption, the way modern settings panes group controls.
void section(const char* text) {
    ImGui::Dummy(ImVec2(0, em(0.3f)));
    ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * 0.85f);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textFaint));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, em(0.1f)));
}

bool accent_button(const char* label, ImVec2 size = ImVec2(0, 0)) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button, col(p.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col(p.accentHovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, col(p.accentActive));
    ImGui::PushStyleColor(ImGuiCol_Text, col(p.accentText));
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return pressed;
}

void center_next_window() {
    // Always, not Appearing: an auto-resizing modal has no size on its first
    // frame, so a one-off centre lands it down and to the right.
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
}

void shortcuts(app::AppState& s) {
    // Global routing: zoom works whichever panel has focus, but a text field
    // that wants the same chord still wins because it claims the key first.
    constexpr ImGuiInputFlags global = ImGuiInputFlags_RouteGlobal;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Equal, global) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadAdd, global)) app::apply(s, app::Command::ZoomIn);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Minus, global) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadSubtract, global)) app::apply(s, app::Command::ZoomOut);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_0, global) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Keypad0, global)) app::apply(s, app::Command::ZoomReset);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, global)) app::apply(s, app::Command::Quit);
    if (ImGui::Shortcut(ImGuiKey_F1, global)) app::apply(s, app::Command::ShowAbout);
    // Ctrl+wheel is the zoom gesture people expect from browsers and editors.
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl && io.MouseWheel != 0.0f && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
        app::apply(s, io.MouseWheel > 0 ? app::Command::ZoomIn : app::Command::ZoomOut);
}

void main_menu(app::AppState& s) {
    if (!ImGui::BeginMainMenuBar()) return;
    // Brand mark: the accent-colored glyph and name read as an application
    // title bar rather than a debug overlay's menu strip.
    ImGui::PushFont(loaded_fonts.bold, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, col(palette().accent));
    ImGui::TextUnformatted(ICON_MD_GRAPHIC_EQ);
    ImGui::PopStyleColor();
    ImGui::SameLine(0, em(0.4f));
    ImGui::TextUnformatted(APP_DISPLAY_NAME);
    ImGui::PopFont();
    ImGui::SameLine(0, em(1.2f));

    if (ImGui::BeginMenu("File")) {
        if (menu_item(ICON_MD_EXIT_TO_APP, "Exit", "Ctrl+Q")) app::apply(s, app::Command::Quit);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        app::Settings& settings = s.settings;
        ImGui::MenuItem(kHomeWindow, nullptr, &settings.show_home);
        ImGui::MenuItem(kInspectorWindow, nullptr, &settings.show_inspector);
        ImGui::MenuItem(kLogWindow, nullptr, &settings.show_log);
        ImGui::Separator();
        if (ImGui::BeginMenu(labelled(ICON_MD_PALETTE, "Theme").c_str())) {
            for (int i = 0; i < theme_count(); ++i)
                if (ImGui::MenuItem(theme_at(i).name, nullptr, settings.theme == i)) app::set_theme(s, i, theme_count());
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(labelled(ICON_MD_FIT_SCREEN, "Interface scale").c_str())) {
            if (menu_item(ICON_MD_ZOOM_IN, "Zoom in", "Ctrl+=", false, settings.ui_scale < app::kMaxScale)) app::apply(s, app::Command::ZoomIn);
            if (menu_item(ICON_MD_ZOOM_OUT, "Zoom out", "Ctrl+-", false, settings.ui_scale > app::kMinScale)) app::apply(s, app::Command::ZoomOut);
            if (ImGui::MenuItem("Actual size###Actual size", "Ctrl+0")) app::apply(s, app::Command::ZoomReset);
            ImGui::Separator();
            for (const int percent : {75, 100, 125, 150, 175, 200}) {
                const std::string label = std::to_string(percent) + "%";
                if (ImGui::MenuItem(label.c_str(), nullptr, app::scale_percent(settings.ui_scale) == percent))
                    settings.ui_scale = app::clamp_scale(static_cast<float>(percent) / 100.0f);
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (menu_item(ICON_MD_RESTART_ALT, "Reset layout")) app::apply(s, app::Command::ResetLayout);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (menu_item(ICON_MD_INFO, "About", "F1")) app::apply(s, app::Command::ShowAbout);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void status_bar(app::AppState& s) {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
    const float height = ImGui::GetFrameHeight();
    ImGui::PushStyleColor(ImGuiCol_MenuBarBg, col(palette().surface));
    if (ImGui::BeginViewportSideBar("##StatusBar", ImGui::GetMainViewport(), ImGuiDir_Down, height, flags)) {
        if (ImGui::BeginMenuBar()) {
            ImGui::PushStyleColor(ImGuiCol_Text, col(palette().success));
            ImGui::TextUnformatted(ICON_MD_CIRCLE);
            ImGui::PopStyleColor();
            ImGui::SameLine(0, em(0.4f));
            ImGui::TextUnformatted(s.status.c_str());
            const std::string right = std::string(theme_at(s.settings.theme).name) + "   " +
                                      std::to_string(app::scale_percent(s.settings.ui_scale)) + "%   " +
                                      std::to_string(static_cast<int>(std::lround(ImGui::GetIO().Framerate))) + " fps";
            ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(right.c_str()).x - em(1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, col(palette().textMuted));
            ImGui::TextUnformatted(right.c_str());
            ImGui::PopStyleColor();
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

void build_default_layout(ImGuiID dockspace) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID main = dockspace;
    const ImGuiID right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.28f, nullptr, &main);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.24f, nullptr, &main);
    ImGui::DockBuilderDockWindow(kHomeWindow, main);
    ImGui::DockBuilderDockWindow(kInspectorWindow, right);
    ImGui::DockBuilderDockWindow(kLogWindow, bottom);
    // Each tab already has its own close button; the per-node close and
    // window-menu buttons only duplicate it and make the chrome look busy.
    // These are per-node flags (saved in layout.ini), so set them on every leaf.
    for (const ImGuiID id : {main, right, bottom})
        if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(id))
            node->LocalFlags |= ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton;
    ImGui::DockBuilderFinish(dockspace);
}

void data_row(const char* key, const char* value) {
    const float width = ImGui::GetContentRegionAvail().x;
    const float x = ImGui::GetCursorPosX();
    ImGui::TextColored(col(palette().textMuted),"%s",key);
    ImGui::SameLine(std::max(x+width-ImGui::CalcTextSize(value).x,ImGui::GetCursorPosX()+em(.5f)));
    ImGui::TextUnformatted(value);
}

void home_window(app::AppState& s) {
    if (!s.settings.show_home) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{em(1.35f),em(.85f)});
    const bool open = ImGui::Begin(kHomeWindow,&s.settings.show_home);
    ImGui::PopStyleVar();
    if (!open) { ImGui::End(); return; }
    auto& c = s.capture;
    const auto& p = palette();
    ImGui::TextColored(col(c.audio ? p.success : p.warning),c.audio ? ICON_MD_CIRCLE "  LIVE INPUT" : ICON_MD_CIRCLE "  OFFLINE");
    ImGui::SameLine(0,em(.8f));
    ImGui::TextDisabled("48 kHz   /   Mono");
    heading("Audio monitor",1.8f);
    const auto db = [](float level){ return 20.0f*std::log10(std::max(.00001f,level)); };
    ImGui::TextColored(col(p.textMuted),"Peak  %.1f dBFS     RMS  %.1f dBFS",db(c.peak),db(c.rms));
    signal_display(c);
    ImGui::Spacing();
    if (c.recording()) {
        ImGui::TextColored(col(c.rec_light_on() ? p.danger : p.textFaint),ICON_MD_FIBER_MANUAL_RECORD);
        ImGui::SameLine();
        ImGui::TextUnformatted("REC");
        ImGui::SameLine();
        char progress[64];
        std::snprintf(progress,sizeof(progress),"%.1f / %.0f s",static_cast<double>(c.clip.size())/app::sample_rate,static_cast<double>(c.target)/app::sample_rate);
        ImGui::ProgressBar(static_cast<float>(c.clip.size())/static_cast<float>(c.target),{-1,0},progress);
    } else if (c.pending_save) {
        if (ImGui::Button("Retry save")) c.retry_save=true;
        ImGui::SameLine();
        if (ImGui::Button("Discard unsaved clip")) ImGui::OpenPopup("Discard annotation?");
        if (ImGui::BeginPopupModal("Discard annotation?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Discard the audio still in memory?");
            if (ImGui::Button("Keep clip")) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if (ImGui::Button("Discard")) { c.clip.clear(); c.target=0; c.pending_save=false; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    } else {
        ImGui::BeginDisabled(!c.audio);
        if (accent_button(ICON_MD_MIC "  Record annotation###Record annotation")) c.record_request=true;
        ImGui::EndDisabled();
        ImGui::SameLine(0,em(.9f));
        ImGui::SetNextItemWidth(em(6.8f));
        ImGui::SliderInt("###Duration",&s.settings.seconds,1,120,"%d s",ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        ImGui::TextDisabled("Duration");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Time recorded after each trigger");
        if (ImGui::GetContentRegionAvail().x > em(27)) ImGui::SameLine(0,em(1));
        ImGui::SetNextItemWidth(em(8));
        if (ImGui::BeginCombo("Format",app::format_choice(s.settings.recording_format).label)) {
            for (const auto& choice : app::recording_formats)
                if (ImGui::Selectable(choice.label,choice.format == s.settings.recording_format))
                    s.settings.recording_format = choice.format;
            ImGui::EndCombo();
        }
    }
    muted(c.audio && c.io ? "Press the pendant button to capture a voice annotation." : c.audio_status.c_str());
    ImGui::End();
}

void inspector_window(app::AppState& s) {
    if (!s.settings.show_inspector) return;
    if (!ImGui::Begin(kInspectorWindow,&s.settings.show_inspector)) { ImGui::End(); return; }
    auto& c=s.capture;
    section("HARDWARE");
    heading("neoVI MIC 2",1.55f);
    ImGui::TextColored(col(palette().textMuted),"%s",c.serial.empty() ? "Waiting for pendant" : c.serial.c_str());
    ImGui::Spacing();
    data_row("USB link",c.serial.empty() ? "Disconnected" : "Connected");
    data_row("Trigger",c.io_status.c_str());
    data_row("Microphone",c.audio ? "Streaming" : "Offline");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Live monitoring keeps the USB audio stream open.");
    data_row("GPS light",c.led ? "On" : "Off");
    ImGui::BeginDisabled(!c.io);
    if (ImGui::Button(ICON_MD_WB_INCANDESCENT "  Test light###Test light")) c.lamp_request=true;
    ImGui::SameLine();
    if (ImGui::Button(ICON_MD_VOLUME_UP "  Beep###Beep")) c.beep_request=true;
    ImGui::EndDisabled();
    ImGui::Spacing(); ImGui::Separator();
    section("AUDIO OUTPUT");
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(em(4),width));
    const auto& output = s.settings.output_device;
    if (ImGui::BeginCombo("###Audio output",output.empty() ? "System default" : output.c_str())) {
        if (ImGui::Selectable("System default",output.empty())) s.settings.output_device.clear();
        for (const auto& device : s.playback.outputs) {
            if (ImGui::Selectable(device.name.c_str(),device.name == output)) s.settings.output_device = device.name;
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button(ICON_MD_VOLUME_UP "  Test###Test output")) s.playback.test_requested = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(em(6));
    ImGui::SliderInt("Volume###Playback volume",&s.settings.playback_volume,0,200,"%d%%",ImGuiSliderFlags_AlwaysClamp);
    if (!s.playback.playing.empty())
        ImGui::TextWrapped("Playing %s on %s",s.playback.playing.c_str(),s.playback.routed_to.c_str());
    ImGui::Spacing(); ImGui::Separator();
    section("NAVIGATION");
    heading(c.nav.fix ? "Position locked" : c.gps_port.empty() ? "GPS offline" : "Acquiring fix",1.35f);
    satellite_display(c.nav);
    data_row("Receiver",c.gps_port.empty() ? c.gps_status.c_str() : c.gps_port.c_str());
    data_row("UTC",c.nav.utc.empty() ? "--" : c.nav.utc.c_str());
    char value[64];
    if (c.nav.fix) std::snprintf(value,sizeof(value),"%.6f\xC2\xB0",c.nav.latitude);
    data_row("Latitude",c.nav.fix ? value : "--");
    if (c.nav.fix) std::snprintf(value,sizeof(value),"%.6f\xC2\xB0",c.nav.longitude);
    data_row("Longitude",c.nav.fix ? value : "--");
    if (c.nav.fix) std::snprintf(value,sizeof(value),"%.1f m",c.nav.altitude);
    data_row("Altitude",c.nav.fix ? value : "--");
    if (c.nav.fix && ImGui::TextLink("Open in Google Maps"))
        s.url_request = app::google_maps_url(c.nav.latitude,c.nav.longitude);
    ImGui::End();
}

void log_window(app::AppState& s) {
    if (!s.settings.show_log) return;
    if (!ImGui::Begin(kLogWindow,&s.settings.show_log)) { ImGui::End(); return; }
    auto& c=s.capture;
    heading("Annotations",1.25f);
    if (ImGui::GetContentRegionAvail().x>em(18)) ImGui::SameLine((ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x)-em(8.5f));
    if (ImGui::SmallButton(ICON_MD_FOLDER_OPEN "  Open folder###Open folder")) c.folder_request=true;
    if (c.saved_files.empty()) {
        ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
        muted("Saved recordings will appear here.");
    } else if (ImGui::BeginTable("takes",5,ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp)) {
        for (const char* title : {"Recording","Duration","Trigger","GPS","Listen"}) ImGui::TableSetupColumn(title);
        ImGui::TableHeadersRow();
        for (auto it=c.saved_files.rbegin();it!=c.saved_files.rend();++it) {
            ImGui::TableNextColumn(); ImGui::TextUnformatted(it->name.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%.1f s",it->seconds);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(it->source.c_str());
            ImGui::TableNextColumn(); ImGui::PushID(it->name.c_str());
            if (it->map_url.empty()) ImGui::TextDisabled("No fix");
            else if (ImGui::TextLink("Google Maps")) s.url_request=it->map_url;
            ImGui::TableNextColumn();
            if (s.playback.playing == it->name) {
                if (ImGui::SmallButton(ICON_MD_STOP "###Stop")) s.playback.stop_requested=true;
            } else if (ImGui::SmallButton(ICON_MD_PLAY_ARROW "###Play")) c.play_request=it->name;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

void dialogs(app::AppState& s) {
    const Palette& p = palette();
    if (s.about_requested) { ImGui::OpenPopup(kAboutPopup); s.about_requested = false; }
    center_next_window();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em(1.6f), em(1.4f)));
    // About is always modal: it blocks the rest of the interface until closed.
    if (ImGui::BeginPopupModal(kAboutPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar)) {
        ImGui::PushFont(loaded_fonts.bold, ImGui::GetStyle().FontSizeBase * 2.4f);
        ImGui::TextColored(col(p.accent), ICON_MD_GRAPHIC_EQ);
        ImGui::PopFont();
        heading(APP_DISPLAY_NAME, 1.6f);
        ImGui::PushStyleColor(ImGuiCol_Text, col(p.textMuted));
        ImGui::TextUnformatted("Version " APP_VERSION);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, em(0.6f)));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + em(26.0f));
        ImGui::TextWrapped("Capture timed voice annotations and GPS positions from an Intrepid neoVI MIC 2 pendant.");
        if (ImGui::TextLink("neoVI MIC 2 at Intrepid"))
            s.url_request = "https://intrepidcs.com/products/accessories/neovi-mic-2/";
        if (ImGui::TextLink("MIC 2 Studio on GitHub"))
            s.url_request = "https://github.com/evaderkrub/neomic2";
        ImGui::Dummy(ImVec2(0, em(0.4f)));
        muted("Open Sans, Fira Code and Material Icons are bundled under their own licenses. "
              "See the assets/licenses folder beside the executable.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, em(0.8f)));
        if (accent_button("Close", ImVec2(em(7.0f), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (!s.error.empty() && !ImGui::IsPopupOpen(kErrorPopup)) ImGui::OpenPopup(kErrorPopup);
    center_next_window();
    if (ImGui::BeginPopupModal(kErrorPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f);
        ImGui::TextColored(col(p.danger), ICON_MD_ERROR_OUTLINE);
        ImGui::PopFont();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + em(26.0f));
        ImGui::TextWrapped("%s", s.error.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, em(0.6f)));
        if (accent_button("OK", ImVec2(em(7.0f), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            app::add_log(s, app::LogEntry::Level::Error, s.error);
            s.error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

} // namespace

void set_fonts(Fonts value) { loaded_fonts = value; }
const Fonts& fonts() { return loaded_fonts; }

void draw_workspace(app::AppState& s) {
    shortcuts(s);
    main_menu(s);
    status_bar(s);
    const ImGuiID dockspace = ImGui::GetID("MainDockSpace");
    if (s.reset_layout_requested || !ImGui::DockBuilderGetNode(dockspace)) {
        build_default_layout(dockspace);
        s.reset_layout_requested = false;
    }
    ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());
    home_window(s);
    inspector_window(s);
    log_window(s);
    dialogs(s);
}

}
