/**
 * @file        ui/overlay/debug_overlay.cpp
 *
 * @brief       Debug overlay implementation. See debug_overlay.h for details.
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#include <rex/ui/overlay/debug_overlay.h>
#include <rex/platform.h>
#if defined(REX_PLATFORM_SWITCH) && defined(__SWITCH__)
#include <switch.h>
#endif
#include <rex/version.h>
#include <imgui.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <string>
#include <mutex>
#include <cctype>
#include <rex/cvar.h>
#include <cinttypes>
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
#include <rex/perf/counter.h>
#endif

namespace rex::ui {

namespace {
// Live debug overlays (queried by the Switch input driver).
std::atomic<int> g_debug_overlays{0};
std::atomic<float> g_latest_fps{0.0f};
std::atomic<float> g_latest_frametime_ms{0.0f};
std::atomic<uint64_t> g_latest_frames{0};

class PersistentFpsDialog final : public ImGuiDialog {
 public:
  explicit PersistentFpsDialog(ImGuiDrawer* imgui_drawer,
                             DebugOverlayDialog::FrameStatsProvider stats_provider)
      : ImGuiDialog(imgui_drawer), stats_provider_(std::move(stats_provider)) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    float fps = 0.0f;
    float ms = 0.0f;
    bool got_stats = false;
    if (stats_provider_) {
      auto stats = stats_provider_();
      if (stats.frame_count > 0) {
        fps = static_cast<float>(stats.fps);
        ms = static_cast<float>(stats.frame_time_ms);
        g_latest_fps.store(fps, std::memory_order_relaxed);
        g_latest_frametime_ms.store(ms, std::memory_order_relaxed);
        g_latest_frames.store(stats.frame_count, std::memory_order_relaxed);
        got_stats = true;
      }
    }
    if (!got_stats) {
      if (io.DeltaTime > 0.0f) {
        const float inst_fps = 1.0f / io.DeltaTime;
        const float prev = g_latest_fps.load(std::memory_order_relaxed);
        fps = (prev <= 0.0f) ? inst_fps : (prev * 0.9f + inst_fps * 0.1f);
        ms = (fps > 0.0f) ? (1000.0f / fps) : 0.0f;
        g_latest_fps.store(fps, std::memory_order_relaxed);
        g_latest_frametime_ms.store(ms, std::memory_order_relaxed);
        g_latest_frames.fetch_add(1, std::memory_order_relaxed);
      } else {
        fps = g_latest_fps.load(std::memory_order_relaxed);
        ms = g_latest_frametime_ms.load(std::memory_order_relaxed);
      }
    }
    ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.65f);
    if (ImGui::Begin("##nfsmw_persistent_fps_hud", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoInputs)) {
      const char* fmt = (GetActiveUiLang() == UiLang::kDe) ? "FPS: %.1f (%.2f ms Bildzeit)" :
                        (GetActiveUiLang() == UiLang::kEn) ? "FPS: %.1f (%.2f ms frame time)" :
                                                           "FPS: %.1f (%.2f ms por cuadro)";
      ImGui::Text(fmt, fps, ms);
    }
    ImGui::End();
  }

 private:
  DebugOverlayDialog::FrameStatsProvider stats_provider_;
};

std::unique_ptr<PersistentFpsDialog> g_persistent_fps_dialog;

// --- nfsmw-debug-i18n ---
enum class DebugLangMode {
  kAuto = 0,
  kEs = 1,
  kEn = 2,
  kDe = 3,
};

enum class ResolvedDebugLang {
  kEs,
  kEn,
  kDe,
};

struct DebugStrings {
  const char* window_title;
  const char* lang_label;
  const char* mode_auto;
  const char* mode_es;
  const char* mode_en;
  const char* mode_de;
  const char* persistent_fps;
  const char* fps_line;
  const char* frame_plot;
  const char* gpu_line;
  const char* audio_line;
  const char* dispatch_line;
  const char* threads_line;
  const char* cache_line;
};

int g_debug_lang_mode = static_cast<int>(DebugLangMode::kAuto);

ResolvedDebugLang DetectConsoleLanguage() {
#if defined(REX_PLATFORM_SWITCH) && defined(__SWITCH__)
  u64 lang_code = 0;
  if (R_SUCCEEDED(setGetSystemLanguage(&lang_code))) {
    SetLanguage sys_lang = SetLanguage_ENUS;
    if (R_SUCCEEDED(setMakeLanguage(SetLanguage_DE, &sys_lang)) && lang_code == static_cast<u64>(sys_lang)) {
      return ResolvedDebugLang::kDe;
    }
    SetLanguage sys_en = SetLanguage_ENUS;
    if (R_SUCCEEDED(setMakeLanguage(SetLanguage_ENUS, &sys_en)) && lang_code == static_cast<u64>(sys_en)) {
      return ResolvedDebugLang::kEn;
    }
    SetLanguage sys_en_gb = SetLanguage_ENGB;
    if (R_SUCCEEDED(setMakeLanguage(SetLanguage_ENGB, &sys_en_gb)) && lang_code == static_cast<u64>(sys_en_gb)) {
      return ResolvedDebugLang::kEn;
    }
    SetLanguage sys_es = SetLanguage_ES;
    if (R_SUCCEEDED(setMakeLanguage(SetLanguage_ES, &sys_es)) && lang_code == static_cast<u64>(sys_es)) {
      return ResolvedDebugLang::kEs;
    }
    SetLanguage sys_es_419 = SetLanguage_ES419;
    if (R_SUCCEEDED(setMakeLanguage(SetLanguage_ES419, &sys_es_419)) && lang_code == static_cast<u64>(sys_es_419)) {
      return ResolvedDebugLang::kEs;
    }
  }
#endif
  return ResolvedDebugLang::kEs;
}

ResolvedDebugLang GetActiveDebugLang() {
  switch (static_cast<DebugLangMode>(g_debug_lang_mode)) {
    case DebugLangMode::kEs:
      return ResolvedDebugLang::kEs;
    case DebugLangMode::kEn:
      return ResolvedDebugLang::kEn;
    case DebugLangMode::kDe:
      return ResolvedDebugLang::kDe;
    case DebugLangMode::kAuto:
    default:
      return DetectConsoleLanguage();
  }
}

}  // namespace

// --- nfsmw-settings-cvars ---
namespace {

std::once_flag g_nfsmw_settings_cvars_once;
std::string g_console_language_setting = "auto";
std::mutex g_console_language_mutex;

std::string NormalizeLanguageValue(std::string_view raw) {
  std::string val(raw);
  for (auto& ch : val) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  if (val == "de" || val == "de-de" || val == "deutsch" || val == "german") {
    return "de";
  }
  if (val == "en" || val == "en-us" || val == "en-gb" || val == "englisch" || val == "english") {
    return "en";
  }
  if (val == "es" || val == "es-es" || val == "es-419" || val == "spanisch" || val == "spanish") {
    return "es";
  }
  return "auto";
}

void ApplyLanguageMode(std::string_view norm) {
  if (norm == "de") {
    g_debug_lang_mode = 3;
  } else if (norm == "en") {
    g_debug_lang_mode = 2;
  } else if (norm == "es") {
    g_debug_lang_mode = 1;
  } else {
    g_debug_lang_mode = 0;
  }
}

}  // namespace

UiLang GetActiveUiLang() {
  switch (GetActiveDebugLang()) {
    case ResolvedDebugLang::kEn:
      return UiLang::kEn;
    case ResolvedDebugLang::kDe:
      return UiLang::kDe;
    case ResolvedDebugLang::kEs:
    default:
      return UiLang::kEs;
  }
}

void EnsureNfsmwSettingsCvarsRegistered() {
  std::call_once(g_nfsmw_settings_cvars_once, []() {
    rex::cvar::FlagEntry fps_flag;
    fps_flag.name = "persistent_fps";
    fps_flag.type = rex::cvar::FlagType::Boolean;
    fps_flag.category = "Graphics";
    fps_flag.description = "Dauerhaftes FPS-HUD auch bei geschlossenem Menue anzeigen";
    fps_flag.default_value = "false";
    fps_flag.lifecycle = rex::cvar::Lifecycle::kHotReload;
    fps_flag.getter = []() -> std::string {
      return rex::ui::DebugOverlayDialog::IsPersistentFpsEnabled() ? "true" : "false";
    };
    fps_flag.setter = [](std::string_view v) -> bool {
      bool enabled = (v == "1" || v == "true" || v == "TRUE" || v == "True");
      rex::ui::DebugOverlayDialog::SetPersistentFpsEnabled(nullptr, enabled, {});
      return true;
    };
    rex::cvar::RegisterFlag(std::move(fps_flag));

    rex::cvar::FlagEntry lang_flag;
    lang_flag.name = "console_language";
    lang_flag.type = rex::cvar::FlagType::String;
    lang_flag.category = "Console";
    lang_flag.description = "Sprache (auto = Konsole erkennen, de, en, es)";
    lang_flag.default_value = "auto";
    lang_flag.lifecycle = rex::cvar::Lifecycle::kHotReload;
    lang_flag.constraints.allowed_values = {"auto", "de", "en", "es"};
    lang_flag.getter = []() -> std::string {
      std::lock_guard<std::mutex> lock(g_console_language_mutex);
      return g_console_language_setting;
    };
    lang_flag.setter = [](std::string_view v) -> bool {
      std::string norm = NormalizeLanguageValue(v);
      {
        std::lock_guard<std::mutex> lock(g_console_language_mutex);
        g_console_language_setting = norm;
      }
      ApplyLanguageMode(norm);
      return true;
    };
    rex::cvar::RegisterFlag(std::move(lang_flag));
  });
}

namespace {

const DebugStrings& GetDebugStrings() {
  static const DebugStrings kEs{
      "Depuracion (Debug)##overlay",
      "Idioma",
      "Auto (Consola)",
      "Espanol",
      "English",
      "Deutsch",
      "HUD FPS fijo (sin menu)##fps_persist",
      "FPS: %.1f (%.2f ms por cuadro)",
      "Tiempo de cuadro (ms)",
      "GPU Dibujos: %" PRId64 " | Esperas: %" PRId64 " | Vertices: %" PRId64,
      "Audio XMA: %" PRId64 " | Retardo: %.1f ms | Cola: %" PRId64,
      "Tareas GPU/CPU: %" PRId64 " | Interrupciones IRQ: %" PRId64,
      "Hilos activos: %" PRId64 " | Cola APC: %" PRId64 " | Bloqueos: %" PRId64,
      "Cache Texturas: %" PRId64 "/%" PRId64 " | Cache Pipelines: %" PRId64 "/%" PRId64,
  };
  static const DebugStrings kEn{
      "Debug Overlay##overlay",
      "Language",
      "Auto (Console)",
      "Espanol",
      "English",
      "Deutsch",
      "Persistent FPS HUD##fps_persist",
      "FPS: %.1f (%.2f ms frame time)",
      "Frame time (ms)",
      "GPU Draws: %" PRId64 " | Stalls (waits): %" PRId64 " | Vertices: %" PRId64,
      "Audio XMA: %" PRId64 " | Latency: %.1f ms | Queue: %" PRId64,
      "Dispatches: %" PRId64 " | IRQ interrupts: %" PRId64,
      "Active threads: %" PRId64 " | APC queue: %" PRId64 " | Lock contention: %" PRId64,
      "Texture cache: %" PRId64 "/%" PRId64 " | Pipeline cache: %" PRId64 "/%" PRId64,
  };
  static const DebugStrings kDe{
      "Debug-Menue##overlay",
      "Sprache",
      "Auto (Konsole)",
      "Espanol",
      "English",
      "Deutsch",
      "Dauerhaftes FPS-HUD##fps_persist",
      "FPS: %.1f (%.2f ms Bildzeit)",
      "Bildzeit / Frametime (ms)",
      "GPU Draw-Calls: %" PRId64 " | Wartezeiten: %" PRId64 " | Vertices: %" PRId64,
      "Audio XMA: %" PRId64 " | Latenz: %.1f ms | Puffer-Queue: %" PRId64,
      "Auftraege: %" PRId64 " | IRQ-Interrupts: %" PRId64,
      "Aktive Threads: %" PRId64 " | APC-Warteschlange: %" PRId64 " | Lock-Konflikte: %" PRId64,
      "Textur-Cache: %" PRId64 "/%" PRId64 " | Pipeline-Cache: %" PRId64 "/%" PRId64,
  };
  switch (GetActiveDebugLang()) {
    case ResolvedDebugLang::kEn:
      return kEn;
    case ResolvedDebugLang::kDe:
      return kDe;
    case ResolvedDebugLang::kEs:
    default:
      return kEs;
  }
}
// --- end nfsmw-debug-i18n ---
}  // namespace

void DebugOverlayDialog::SetPersistentFpsEnabled(ImGuiDrawer* drawer, bool enabled,
                                               FrameStatsProvider stats_provider) {
  static ImGuiDrawer* s_last_drawer = nullptr;
  static FrameStatsProvider s_last_provider = {};
  if (drawer) {
    s_last_drawer = drawer;
  }
  if (stats_provider) {
    s_last_provider = stats_provider;
  }
  if (!drawer) {
    drawer = s_last_drawer;
  }
  if (!stats_provider) {
    stats_provider = s_last_provider;
  }
  if (enabled) {
    if (!g_persistent_fps_dialog && drawer) {
      g_persistent_fps_dialog =
          std::make_unique<PersistentFpsDialog>(drawer, std::move(stats_provider));
    }
  } else {
    g_persistent_fps_dialog.reset();
  }
}

bool DebugOverlayDialog::IsPersistentFpsEnabled() {
  return static_cast<bool>(g_persistent_fps_dialog);
}

namespace {
}  // namespace

bool DebugOverlayAbierto() { return g_debug_overlays.load(std::memory_order_relaxed) > 0; }

DebugOverlayDialog::DebugOverlayDialog(ImGuiDrawer* imgui_drawer, FrameStatsProvider stats_provider)
    : ImGuiDialog(imgui_drawer), stats_provider_(std::move(stats_provider)) {
  g_debug_overlays.fetch_add(1, std::memory_order_relaxed);
}

DebugOverlayDialog::~DebugOverlayDialog() { g_debug_overlays.fetch_sub(1, std::memory_order_relaxed); }

// On the TV there is no touch screen to drag it with. With L and R held, the right stick moves it at
// the UI's pace, which repaints continuously while it is open. The position is restored when it opens
// and saved one second after it stops moving, also when it was dragged with a finger.
void DebugOverlayDialog::PositionBeforeBegin(ImGuiIO& io) {
  if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) {
    return;
  }
  if (!position_loaded_) {
    position_loaded_ = true;
    if (!position_file_.empty()) {
      std::ifstream f(position_file_);
      float x = 0.0f;
      float y = 0.0f;
      if (f >> x >> y && x >= 0.0f && x <= 1.0f && y >= 0.0f && y <= 1.0f) {
        position_x_ = saved_x_ = x;
        position_y_ = saved_y_ = y;
        position_known_ = true;
        position_apply_ = true;
      }
    }
  }
  // When the screen size changes (console <-> TV) it is put back at its fractional position.
  if (io.DisplaySize.x != display_w_ || io.DisplaySize.y != display_h_) {
    display_w_ = io.DisplaySize.x;
    display_h_ = io.DisplaySize.y;
    position_apply_ = position_known_;
  }
  const auto analog = [&io](ImGuiKey key) { return io.KeysData[key - ImGuiKey_NamedKey_BEGIN].AnalogValue; };
  const bool lr = ImGui::IsKeyDown(ImGuiKey_GamepadL1) && ImGui::IsKeyDown(ImGuiKey_GamepadR1);
  const float dx = analog(ImGuiKey_GamepadRStickRight) - analog(ImGuiKey_GamepadRStickLeft);
  const float dy = analog(ImGuiKey_GamepadRStickDown) - analog(ImGuiKey_GamepadRStickUp);
  moved_by_stick_ = false;
  if (lr && position_known_ && (dx != 0.0f || dy != 0.0f)) {
    // At full tilt, 80 % of the screen height per second, on both axes.
    const float paso = 0.8f * io.DisplaySize.y * io.DeltaTime;
    position_x_ += dx * paso / io.DisplaySize.x;
    position_y_ += dy * paso / io.DisplaySize.y;
    position_apply_ = true;
    moved_by_stick_ = true;
    last_move_time_ = ImGui::GetTime();
  }
  if (position_apply_) {
    position_apply_ = false;
    position_x_ = std::clamp(position_x_, 0.0f, 1.0f);
    position_y_ = std::clamp(position_y_, 0.0f, 1.0f);
    ImGui::SetNextWindowPos(ImVec2(position_x_ * io.DisplaySize.x, position_y_ * io.DisplaySize.y),
                            ImGuiCond_Always);
  }
}

void DebugOverlayDialog::PositionAfterBegin(ImGuiIO& io) {
  if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) {
    return;
  }
  // Fully inside the screen: when moving it, dragging it or switching from the console to the TV.
  const ImVec2 pos = ImGui::GetWindowPos();
  const ImVec2 size = ImGui::GetWindowSize();
  const float x = std::clamp(pos.x, 0.0f, std::max(0.0f, io.DisplaySize.x - size.x));
  const float y = std::clamp(pos.y, 0.0f, std::max(0.0f, io.DisplaySize.y - size.y));
  const bool fuera = x != pos.x || y != pos.y;
  if (!position_known_) {
    // First time without a saved position: take the current one, without writing anything.
    position_x_ = saved_x_ = x / io.DisplaySize.x;
    position_y_ = saved_y_ = y / io.DisplaySize.y;
    position_known_ = true;
    position_apply_ = fuera;
    return;
  }
  // ImGui rounds the position to the pixel: with the stick the fraction is kept, so that a gentle tilt
  // moves it too. Without the stick and more than one pixel from where it was placed, a finger has
  // dragged it.
  const bool arrastrada = !moved_by_stick_ && (std::abs(x - position_x_ * io.DisplaySize.x) > 1.0f ||
                                               std::abs(y - position_y_ * io.DisplaySize.y) > 1.0f);
  if (fuera || arrastrada) {
    position_x_ = x / io.DisplaySize.x;
    position_y_ = y / io.DisplaySize.y;
    position_apply_ = fuera;  // corrected on the next frame
  }
  if (arrastrada) {
    last_move_time_ = ImGui::GetTime();
  }
  if (!position_file_.empty() && ImGui::GetTime() - last_move_time_ > 1.0 &&
      (std::abs(position_x_ - saved_x_) > 1e-3f || std::abs(position_y_ - saved_y_) > 1e-3f)) {
    std::ofstream f(position_file_, std::ios::trunc);
    f << std::fixed << std::setprecision(4) << position_x_ << ' ' << position_y_ << '\n';
    // Even if the write fails: it is not retried every frame.
    saved_x_ = position_x_;
    saved_y_ = position_y_;
  }
}

void DebugOverlayDialog::OnDraw(ImGuiIO& io) {
  ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
#if REX_PLATFORM_SWITCH
  PositionBeforeBegin(io);
#endif
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
  ImGui::SetNextWindowSize(ImVec2(280, 280), ImGuiCond_FirstUseEver);
#else
  ImGui::SetNextWindowSize(ImVec2(220, 60), ImGuiCond_FirstUseEver);
#endif
  ImGui::SetNextWindowBgAlpha(0.5f);
  // It only shows data: no navigation and no focus when it appears. On Switch
  // the menus are driven with the game controller, and opening this overlay
  // (L+R+Up) must not take the controller away while driving.
  EnsureNfsmwSettingsCvarsRegistered();
  const auto& dstr = GetDebugStrings();
  if (ImGui::Begin(dstr.window_title, nullptr,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                       ImGuiWindowFlags_NoFocusOnAppearing)) {
#if REX_PLATFORM_SWITCH
    PositionAfterBegin(io);
#endif
// --- nfsmw-debug-fps-toggle ---
    float cur_fps = 0.0f;
    float cur_ms = 0.0f;
    bool have_stats = false;
    if (stats_provider_) {
      auto stats = stats_provider_();
      if (stats.frame_count > 0) {
        cur_fps = static_cast<float>(stats.fps);
        cur_ms = static_cast<float>(stats.frame_time_ms);
        g_latest_frames.store(stats.frame_count, std::memory_order_relaxed);
        have_stats = true;
      }
    }
    if (!have_stats && io.DeltaTime > 0.0f) {
      const float inst_fps = 1.0f / io.DeltaTime;
      smooth_fps_ = (smooth_fps_ <= 0.0f) ? inst_fps : (smooth_fps_ * 0.9f + inst_fps * 0.1f);
      cur_fps = smooth_fps_;
      cur_ms = (smooth_fps_ > 0.0f) ? (1000.0f / smooth_fps_) : 0.0f;
      g_latest_frames.fetch_add(1, std::memory_order_relaxed);
    }
    g_latest_fps.store(cur_fps, std::memory_order_relaxed);
    g_latest_frametime_ms.store(cur_ms, std::memory_order_relaxed);
    const char* lang_items[] = {dstr.mode_auto, dstr.mode_es, dstr.mode_en, dstr.mode_de};
    ImGui::Combo(dstr.lang_label, &g_debug_lang_mode, lang_items, 4);
    bool persist = DebugOverlayDialog::IsPersistentFpsEnabled();
    if (ImGui::Checkbox(dstr.persistent_fps, &persist)) {
      DebugOverlayDialog::SetPersistentFpsEnabled(imgui_drawer(), persist, stats_provider_);
    }
    ImGui::Text(dstr.fps_line, cur_fps, cur_ms);
// --- end nfsmw-debug-fps-toggle ---
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    ImGui::Separator();

    // Frame time graph
    auto ft_us = rex::perf::GetSnapshotCounter(rex::perf::CounterId::kFrameTimeUs);
    float ft_ms = static_cast<float>(ft_us) / 1000.0f;
    frame_time_history_[frame_history_idx_] = ft_ms;
    frame_history_idx_ = (frame_history_idx_ + 1) % kFrameHistorySize;
    ImGui::PlotLines("##ft", frame_time_history_.data(), kFrameHistorySize,
                     static_cast<int>(frame_history_idx_), dstr.frame_plot, 0.0f, 50.0f,
                     ImVec2(200, 40));

    // GPU
    ImGui::Text(dstr.gpu_line,
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kDrawCalls),
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kCommandBufferStalls),
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kVerticesProcessed));

    // Audio
    ImGui::Text(dstr.audio_line,
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kXmaFramesDecoded),
                static_cast<float>(
                    rex::perf::GetSnapshotCounter(rex::perf::CounterId::kAudioFrameLatencyUs)) /
                    1000.0f,
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kBufferQueueDepth));

    // Dispatch
    ImGui::Text(dstr.dispatch_line,
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kFunctionsDispatched),
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kInterruptDispatches));

    // Threading
    ImGui::Text(dstr.threads_line,
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kActiveThreads),
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kApcQueueDepth),
                rex::perf::GetSnapshotCounter(rex::perf::CounterId::kCriticalRegionContentions));

    // Caches
    auto tex_h = rex::perf::GetSnapshotCounter(rex::perf::CounterId::kTextureCacheHits);
    auto tex_m = rex::perf::GetSnapshotCounter(rex::perf::CounterId::kTextureCacheMisses);
    auto pip_h = rex::perf::GetSnapshotCounter(rex::perf::CounterId::kPipelineCacheHits);
    auto pip_m = rex::perf::GetSnapshotCounter(rex::perf::CounterId::kPipelineCacheMisses);
    ImGui::Text(dstr.cache_line, tex_h, tex_h + tex_m, pip_h, pip_h + pip_m);
#endif
  }
  ImGui::End();

  // Build stamp watermark -- centered near bottom of screen
  auto text_size = ImGui::CalcTextSize(REXGLUE_BUILD_STAMP);
  float padding = ImGui::GetStyle().WindowPadding.x * 2.0f;
  float bottom_offset = io.DisplaySize.y * 0.03f;
  ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - text_size.x - padding) * 0.5f,
                                 io.DisplaySize.y - text_size.y - bottom_offset));
  ImGui::SetNextWindowSize(ImVec2(0, 0));
  ImGui::PushStyleColor(ImGuiCol_Text, imgui_drawer()->style().debug.muted_text);
  if (ImGui::Begin("##watermark", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                       ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted(REXGLUE_BUILD_STAMP);
  }
  ImGui::End();
  ImGui::PopStyleColor();
}



}  // namespace rex::ui
