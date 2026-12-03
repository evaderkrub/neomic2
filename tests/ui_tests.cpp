// End-to-end tests: the real application, driven through its widgets by the
// Dear ImGui test engine.
#include "app/state.h"
#include "platform/platform.h"
#include "ui/theme.h"
#include "ui/workspace.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_test_engine/imgui_te_context.h"
#include "imgui_test_engine/imgui_te_engine.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace tpl;

static std::string screenshot_request;
static bool screenshot_saved = false;
void capture_test_frame(SDL_Renderer* renderer) {
    if (screenshot_request.empty()) return;
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    screenshot_saved = surface && SDL_SaveBMP(surface, screenshot_request.c_str());
    SDL_DestroySurface(surface);
    screenshot_request.clear();
}

// Screenshots are opt-in: set APP_TEST_SCREENSHOTS to a folder to review the UI by eye.
static void capture(ImGuiTestContext* ctx, const char* name) {
    const char* folder = std::getenv("APP_TEST_SCREENSHOTS");
    if (!folder) return;
    std::filesystem::create_directories(folder);
    screenshot_request = (std::filesystem::path(folder) / (std::string(name) + ".bmp")).string();
    screenshot_saved = false;
    ctx->Yield(3);
    IM_CHECK(screenshot_saved);
}

static app::AppState& state(ImGuiTestContext* ctx) { return *static_cast<app::AppState*>(ctx->Test->UserData); }

static bool visible(const char* name) {
    const ImGuiWindow* window = ImGui::FindWindowByName(name);
    return window && window->WasActive && !window->Hidden;
}

static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

// Every test starts from the same defaults whatever the previous one left behind.
static void reset(ImGuiTestContext* ctx) {
    app::AppState& s = state(ctx);
    ctx->PopupCloseAll();
    s.settings = app::Settings{};
    s.error.clear();
    s.capture = {};
    auto& c = s.capture;
    c.audio = c.io = true;
    c.serial = "Test fixture";
    c.io_status = "Ready";
    c.gps_port = "Fixture";
    std::vector<int16_t> samples(app::sample_rate*3);
    for (size_t i=0;i<samples.size();++i) {
        double t=static_cast<double>(i)/app::sample_rate;
        double env=std::pow(std::abs(std::sin(5*t)*std::cos(2*t)),1.4);
        samples[i]=static_cast<int16_t>(env*(9000*std::sin(1380*t+20*std::sin(5*t))+3800*std::sin(4300*t)+1600*std::sin(8470*t)));
    }
    c.ingest(samples);
    s.quit_requested = false;
    s.reset_layout_requested = true;
    ctx->Yield(3);
}

void register_app_tests(ImGuiTestEngine* engine, app::AppState& shared) {
    const auto add = [&](const char* name, void (*fn)(ImGuiTestContext*)) {
        ImGuiTest* test = IM_REGISTER_TEST(engine, "app", name);
        test->UserData = &shared;
        test->TestFunc = fn;
    };

#ifdef __APPLE__
    add("retina_scale_uses_cocoa_points", [](ImGuiTestContext* ctx) {
        reset(ctx);
        IM_CHECK(near(state(ctx).dpi_scale, 1.0f));
        int count = 0;
        SDL_Window** windows = SDL_GetWindows(&count);
        IM_CHECK(count > 0);
        if (count > 0) {
            SDL_Event event{};
            event.type = SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED;
            event.window.windowID = SDL_GetWindowID(windows[0]);
            SDL_PushEvent(&event);
        }
        SDL_free(windows);
        ctx->Yield(3);
        IM_CHECK(near(state(ctx).dpi_scale, 1.0f));
    });
#endif

    add("workspace_opens_with_all_panels", [](ImGuiTestContext* ctx) {
        reset(ctx);
        IM_CHECK(visible(ui::kHomeWindow));
        IM_CHECK(visible(ui::kInspectorWindow));
        IM_CHECK(visible(ui::kLogWindow));
        const ui::Fonts& f = ui::fonts();
        IM_CHECK(f.regular && f.bold && f.italic && f.mono);
        // The three panels share one dockspace rather than floating.
        IM_CHECK(ImGui::FindWindowByName(ui::kHomeWindow)->DockNode != nullptr);
        IM_CHECK(ImGui::FindWindowByName(ui::kLogWindow)->DockNode != nullptr);
        capture(ctx, "01-workspace");
    });

    add("record_and_reopen_timed_annotation", [](ImGuiTestContext* ctx) {
        reset(ctx);
        auto& s = state(ctx);
        ctx->SetRef(ui::kHomeWindow);
        ctx->ItemInputValue("###Duration",1);
        IM_CHECK_EQ(s.settings.seconds,1);
        ctx->ItemClick("###Record annotation");
        for (int frame=0;frame<80 && s.capture.saved_files.empty();++frame) ctx->Yield();
        IM_CHECK_EQ(s.capture.saved_files.size(),1u);
        const auto& clip=s.capture.saved_files.back();
        IM_CHECK(clip.source=="Studio" && clip.seconds==1.0f);
        const auto path=std::filesystem::path(SDL_GetBasePath())/"recordings"/clip.name;
        SDL_AudioSpec spec{}; Uint8* data=nullptr; Uint32 length=0;
        IM_CHECK(SDL_LoadWAV(path.string().c_str(),&spec,&data,&length));
        SDL_free(data);
        IM_CHECK_EQ(length,96000u);
        IM_CHECK_EQ(spec.freq,48000);
        IM_CHECK_EQ(spec.channels,1);
        app::Capture reopened;
        platform::load_annotations(reopened,path.parent_path());
        IM_CHECK(std::ranges::any_of(reopened.saved_files,[&](const auto& item){
            return item.name == clip.name && item.seconds == 1 && item.source == "Studio" && item.map_url.empty();
        }));
        const auto& outputs = s.playback.outputs;
        IM_CHECK(!outputs.empty());
        const char* requested = std::getenv("MIC2_TEST_OUTPUT");
        const std::string output = requested ? requested : outputs.front().name;
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ComboClick(("###Audio output/" + output).c_str());
        IM_CHECK(s.settings.output_device == output);
        ctx->ItemInputValue("###Playback volume",90);
        IM_CHECK_EQ(s.settings.playback_volume,90);
        ctx->ItemClick("###Test output");
        ctx->Yield(2);
        IM_CHECK(s.playback.playing == "Test tone" && s.playback.routed_to == output);
        for (int frame=0;frame<200 && !s.playback.playing.empty();++frame) { SDL_Delay(5); ctx->Yield(); }
        IM_CHECK(s.playback.playing.empty() && s.status == "Playback finished");
        ctx->SetRef(ui::kLogWindow);
        ctx->ItemClick("**/###Play");
        ctx->Yield(2);
        IM_CHECK(s.playback.playing == clip.name && s.playback.routed_to == output);
        ctx->ItemClick("**/###Stop");
        ctx->Yield(2);
        IM_CHECK(s.playback.playing.empty());
        std::filesystem::remove(path);
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("###Test light");
        IM_CHECK(s.capture.lamp_request);
        ctx->ItemClick("###Beep");
        IM_CHECK(s.capture.beep_request);
    });

    add("compressed_formats_record_reopen_and_play", [](ImGuiTestContext* ctx) {
        reset(ctx);
        auto& s = state(ctx);
        s.settings.seconds = 1;
        IM_CHECK(s.capture.nav.receive("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47"));
        for (const auto format : {app::RecordingFormat::Mp3,app::RecordingFormat::Ogg}) {
            const auto& choice = app::format_choice(format);
            const auto before = s.capture.saved_files.size();
            ctx->SetRef(ui::kHomeWindow);
            ctx->ComboClick((std::string("Format/") + choice.label).c_str());
            IM_CHECK(s.settings.recording_format == format);
            ctx->ItemClick("###Record annotation");
            for (int frame=0; frame<80 && s.capture.saved_files.size()==before; ++frame) ctx->Yield();
            IM_CHECK_EQ(s.capture.saved_files.size(),before+1);
            const auto clip = s.capture.saved_files.back();
            IM_CHECK(clip.name.ends_with(choice.extension));
            const auto directory = std::filesystem::path(SDL_GetBasePath())/"recordings";
            app::Capture reloaded;
            platform::load_annotations(reloaded,directory);
            IM_CHECK(std::ranges::any_of(reloaded.saved_files,[&](const auto& take) {
                return take.name == clip.name && take.source == "Studio" && std::abs(take.seconds-1.0f)<0.05f &&
                    take.map_url == "https://www.google.com/maps/search/?api=1&query=48.1173000%2C11.5166667";
            }));
            ctx->SetRef(ui::kLogWindow);
            ctx->ItemClick("**/###Play");
            ctx->Yield(3);
            IM_CHECK(s.playback.playing == clip.name);
            ctx->ItemClick("**/###Stop");
            std::filesystem::remove(directory/clip.name);
            s.capture.saved_files.clear();
        }
    });

    add("pendant_edge_records_one_geotagged_take", [](ImGuiTestContext* ctx) {
        reset(ctx);
        auto& s=state(ctx);
        auto& c=s.capture;
        s.settings.seconds=1;
        IM_CHECK(c.nav.receive("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47"));
        c.button(true,s.settings.seconds);
        for (int frame=0;frame<60;++frame) {
            c.button(true,s.settings.seconds);
            ctx->Yield();
        }
        IM_CHECK_EQ(c.saved_files.size(),1u);
        IM_CHECK(!c.recording() && c.saved_files.back().source=="Pendant");
        const std::string expected = "https://www.google.com/maps/search/?api=1&query=48.1173000%2C11.5166667";
        ctx->SetRef(ui::kInspectorWindow);
        ctx->ItemClick("Open in Google Maps");
        IM_CHECK(s.url_request == expected);
        s.url_request.clear();
        ctx->SetRef(ui::kLogWindow);
        ctx->ItemClick("**/Google Maps");
        IM_CHECK(s.url_request == expected);
        const auto path=std::filesystem::path(SDL_GetBasePath())/"recordings"/c.saved_files.back().name;
        std::ifstream file(path,std::ios::binary);
        std::string wav((std::istreambuf_iterator<char>(file)),{});
        IM_CHECK(wav.find("GPS 48.1173000, 11.5166667")!=wav.npos);
        file.close();
        std::filesystem::remove(path);
    });

    add("offline_recording_control_is_disabled", [](ImGuiTestContext* ctx) {
        reset(ctx);
        auto& c=state(ctx).capture;
        c.audio=c.io=false;
        c.audio_status="Waiting for microphone";
        ctx->Yield(2);
        ctx->SetRef(ui::kHomeWindow);
        ctx->ItemClick("###Record annotation");
        IM_CHECK(!c.record_request && !c.recording() && c.saved_files.empty());
    });

    add("about_box_is_modal", [](ImGuiTestContext* ctx) {
        reset(ctx);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("Help/###About");
        ctx->Yield(2);
        ImGuiWindow* about = ImGui::FindWindowByName(ui::kAboutPopup);
        IM_CHECK(about != nullptr && about->Active);
        IM_CHECK((about->Flags & ImGuiWindowFlags_Modal) != 0);
        IM_CHECK(ImGui::GetTopMostPopupModal() == about);
        capture(ctx, "02-about");
        // While it is open the rest of the interface must not take clicks.
        // Moving over Home and clicking proves it: the modal keeps hover and the click does nothing.
        const auto clips = state(ctx).capture.saved_files.size();
        ImGuiWindow* home = ImGui::FindWindowByName(ui::kHomeWindow);
        ctx->MouseMoveToPos(ImVec2(home->Pos.x + 30, home->Pos.y + home->Size.y - 30));
        ctx->Yield(2);
        IM_CHECK(ImGui::GetCurrentContext()->HoveredWindow != home);
        ctx->MouseClick(0);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == about);
        IM_CHECK_EQ(state(ctx).capture.saved_files.size(), clips);
        ctx->SetRef(ui::kAboutPopup);
        ctx->ItemClick("neoVI MIC 2 at Intrepid");
        IM_CHECK(state(ctx).url_request == "https://intrepidcs.com/products/accessories/neovi-mic-2/");
        ctx->ItemClick("MIC 2 Studio on GitHub");
        IM_CHECK(state(ctx).url_request == "https://github.com/evaderkrub/neomic2");
        ctx->ItemClick("Close");
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
        // F1 opens it too, and Escape closes it.
        ctx->KeyPress(ImGuiKey_F1);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == ImGui::FindWindowByName(ui::kAboutPopup));
        ctx->KeyPress(ImGuiKey_Escape);
        ctx->Yield(2);
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
    });

    add("interface_scales_from_menu_and_keys", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        const float base_font = ImGui::GetFontSize();
        const float base_padding = ImGui::GetStyle().FramePadding.x;
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Interface scale/150%");
        ctx->Yield(3);
        IM_CHECK(near(s.settings.ui_scale, 1.5f));
        // The live style follows the setting: fonts and metrics both grow.
        IM_CHECK(near(ImGui::GetStyle().FontScaleMain, 1.5f));
        IM_CHECK(ImGui::GetFontSize() > base_font * 1.4f);
        IM_CHECK(ImGui::GetStyle().FramePadding.x > base_padding * 1.4f);
        capture(ctx, "03-scaled");
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Minus);
        IM_CHECK(near(s.settings.ui_scale, 1.4f));
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Equal);
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Equal);
        IM_CHECK(near(s.settings.ui_scale, 1.6f));
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_0);
        IM_CHECK(near(s.settings.ui_scale, 1.0f));
    });

    add("theme_changes_from_menu", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        const ImVec4 dark_bg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Theme/Light");
        ctx->Yield(3);
        const int light = ui::theme_index_by_name("Light");
        IM_CHECK_EQ(s.settings.theme, light);
        IM_CHECK_EQ(ui::current_theme(), light);
        IM_CHECK(ImGui::GetStyle().Colors[ImGuiCol_WindowBg].x > dark_bg.x + 0.5f);
        capture(ctx, "04-light");
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/###Theme/Nord");
        ctx->Yield(3);
        IM_CHECK_EQ(ui::current_theme(), ui::theme_index_by_name("Nord"));
        // Re-applying the same theme every frame would be wasted work.
        const unsigned applies = ui::apply_count_for_tests();
        ctx->Yield(5);
        IM_CHECK_EQ(ui::apply_count_for_tests(), applies);
    });

    add("panels_toggle_and_layout_resets", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/Session annotations");
        ctx->Yield(2);
        IM_CHECK(!s.settings.show_log);
        IM_CHECK(!visible(ui::kLogWindow));
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("View/Signal monitor");
        ctx->Yield(2);
        IM_CHECK(!visible(ui::kHomeWindow));
        ctx->MenuClick("View/###Reset layout");
        ctx->Yield(3);
        IM_CHECK(visible(ui::kHomeWindow) && visible(ui::kLogWindow));
    });

    add("errors_show_in_a_modal_until_dismissed", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        s.error = "Settings line 3: theme must be a non-negative whole number.";
        ctx->Yield(2);
        ImGuiWindow* problem = ImGui::FindWindowByName(ui::kErrorPopup);
        IM_CHECK(problem && problem->Active && (problem->Flags & ImGuiWindowFlags_Modal));
        ctx->SetRef(ui::kErrorPopup);
        ctx->ItemClick("OK");
        ctx->Yield(2);
        IM_CHECK(s.error.empty());
        IM_CHECK(ImGui::GetTopMostPopupModal() == nullptr);
        IM_CHECK(s.log.back().level == app::LogEntry::Level::Error);
    });

    add("quit_is_requested_from_file_menu", [](ImGuiTestContext* ctx) {
        reset(ctx);
        app::AppState& s = state(ctx);
        IM_CHECK(!s.quit_requested);
        ctx->SetRef("##MainMenuBar");
        ctx->MenuClick("File/###Exit");
        IM_CHECK(s.quit_requested);
        s.quit_requested = false;
        ctx->KeyPress(ImGuiMod_Ctrl | ImGuiKey_Q);
        IM_CHECK(s.quit_requested);
    });
}
