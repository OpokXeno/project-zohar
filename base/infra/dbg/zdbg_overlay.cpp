#include "zohar/zdbg.h"

#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zstr.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

const int kHistory = 240;
const float kBuiltInFontSize = 13.0f;

/* The overlay's own words. The debug panels' contents are developer tools and stay English. */
const ZstrEntry kStrings[] = {
    {"overlay.menu.panels", "Panels"},
    {"overlay.menu.settings", "Settings"},
    {"overlay.menu.settings_open", "Open the settings page"},
};
const int kBuckets = 24; /* 2 ms each, the last one holds everything slower */

struct Panel {
    std::string name;
    void (*draw)(void *);
    void *user;
    bool open;
    int tile = -1; /* position in the arrangement made by zdbg_overlay_open_panels */
    int tile_count = 0;
};

} // namespace

struct ZdbgOverlay {
    ZpWindow *window = nullptr;
    ZrGpuDevice *gpu = nullptr;
    ImGuiContext *context = nullptr;
    bool visible = false;
    std::vector<Panel> panels;
    bool single = false;
    Panel single_panel = {};
    std::string open_words; /* the request of zdbg_overlay_open_panels, applied to later panels too */
    Panel page = {};
    bool has_page = false;
    bool page_open = false;
    bool page_focus = false; /* the page was just opened and takes the focus */
    bool font_pending = false;
    std::string font_path;
    float font_size = 0;

    std::vector<ZrGpuUiVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<ZrGpuUiCommand> commands;
    ZrGpuUiList list = {};

    std::mutex stats_mutex;
    float intervals_ms[kHistory] = {};
    float work_ms[kHistory] = {};
    int stats_next = 0;
    uint64_t stats_count = 0;
};

namespace {

void update_texture(ZdbgOverlay *o, ImTextureData *tex) {
    if (tex->Status == ImTextureStatus_WantCreate) {
        ZrGpuTexture *t = zr_gpu_texture_create(o->gpu, tex->Width, tex->Height, ZR_GPU_FORMAT_RGBA8,
                                                ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
        zr_gpu_texture_write(o->gpu, t, 0, 0, tex->Width, tex->Height, tex->GetPixels());
        tex->SetTexID(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(t)));
        tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantUpdates) {
        ZrGpuTexture *t = reinterpret_cast<ZrGpuTexture *>(static_cast<uintptr_t>(tex->GetTexID()));
        std::vector<uint8_t> rows;
        for (const ImTextureRect &r : tex->Updates) {
            /* The rectangle's rows are not contiguous in the atlas, so they are gathered first. */
            rows.resize(static_cast<size_t>(r.w) * r.h * 4);
            for (int y = 0; y < r.h; y++)
                std::memcpy(&rows[static_cast<size_t>(y) * r.w * 4], tex->GetPixelsAt(r.x, r.y + y),
                            static_cast<size_t>(r.w) * 4);
            zr_gpu_texture_write(o->gpu, t, r.x, r.y, r.w, r.h, rows.data());
        }
        tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantDestroy && tex->UnusedFrames > 0) {
        ZrGpuTexture *t = reinterpret_cast<ZrGpuTexture *>(static_cast<uintptr_t>(tex->GetTexID()));
        zr_gpu_texture_destroy(o->gpu, t);
        tex->SetTexID(ImTextureID_Invalid);
        tex->SetStatus(ImTextureStatus_Destroyed);
    }
}

void draw_frame_stats(void *user) {
    ZdbgOverlay *o = static_cast<ZdbgOverlay *>(user);
    float intervals[kHistory], work[kHistory];
    int next;
    uint64_t count;
    {
        std::lock_guard<std::mutex> lock(o->stats_mutex);
        std::memcpy(intervals, o->intervals_ms, sizeof(intervals));
        std::memcpy(work, o->work_ms, sizeof(work));
        next = o->stats_next;
        count = o->stats_count;
    }
    int filled = static_cast<int>(std::min<uint64_t>(count, kHistory));
    if (filled == 0) {
        ImGui::TextUnformatted("no frames yet");
        return;
    }
    float sum = 0, worst = 0, work_sum = 0;
    float histogram[kBuckets] = {};
    for (int i = 0; i < filled; i++) {
        sum += intervals[i];
        work_sum += work[i];
        worst = std::max(worst, intervals[i]);
        int bucket = std::min(kBuckets - 1, static_cast<int>(intervals[i] / 2.0f));
        histogram[bucket] += 1.0f;
    }
    float mean = sum / static_cast<float>(filled);
    ImGui::Text("present interval: mean %.2f ms (%.2f per second), worst %.2f ms", static_cast<double>(mean),
                mean > 0 ? 1000.0 / static_cast<double>(mean) : 0.0, static_cast<double>(worst));
    ImGui::Text("frame work: mean %.2f ms", static_cast<double>(work_sum / static_cast<float>(filled)));
    ImGui::PlotLines("interval", intervals, kHistory, next, nullptr, 0.0f, 50.0f, ImVec2(0, 60));
    ImGui::PlotHistogram("2 ms buckets", histogram, kBuckets, 0, nullptr, 0.0f, static_cast<float>(filled),
                         ImVec2(0, 60));
    ZrGpuInfo info;
    zr_gpu_get_info(o->gpu, &info);
    ImGui::Text("adapter: %s (%s)", info.adapter, info.backend);
    ImGui::Text("pipelines: %d, graphics errors: %llu", zr_gpu_pipeline_count(o->gpu),
                static_cast<unsigned long long>(zr_gpu_error_count(o->gpu)));
}

void draw_memory(void *) {
    static const char *const kKinds[] = {"process", "session", "scene", "screen", "overlay", "frame"};
    ZmemInfo info;
    zmem_info(&info);
    if (info.range_bytes == 0) {
        ImGui::TextUnformatted("the game range is not reserved");
        return;
    }
    ImGui::Text("range %.0f MiB, committed %.1f MiB", static_cast<double>(info.range_bytes) / 1048576.0,
                static_cast<double>(info.committed_bytes) / 1048576.0);
    ImGui::Text("live %.2f MiB in %u blocks, high water %.2f MiB", static_cast<double>(info.live_bytes) / 1048576.0,
                info.live_blocks, static_cast<double>(info.high_water_bytes) / 1048576.0);
    ZmemScopeInfo scopes[64];
    int count = zmem_scope_list(scopes, 64);
    if (ImGui::BeginTable("scopes", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("scope");
        ImGui::TableSetupColumn("kind");
        ImGui::TableSetupColumn("blocks");
        ImGui::TableSetupColumn("live KiB");
        ImGui::TableSetupColumn("high water KiB");
        ImGui::TableSetupColumn("limit KiB");
        ImGui::TableHeadersRow();
        for (int i = 0; i < count && i < 64; i++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(scopes[i].name);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(scopes[i].kind >= 0 && scopes[i].kind < 6 ? kKinds[scopes[i].kind] : "?");
            ImGui::TableNextColumn();
            ImGui::Text("%u", scopes[i].live_blocks);
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", static_cast<double>(scopes[i].live_bytes) / 1024.0);
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", static_cast<double>(scopes[i].high_water_bytes) / 1024.0);
            ImGui::TableNextColumn();
            if (scopes[i].limit_bytes)
                ImGui::Text("%.1f", static_cast<double>(scopes[i].limit_bytes) / 1024.0);
            else
                ImGui::TextUnformatted("-");
        }
        ImGui::EndTable();
    }
}

} // namespace

void zdbg_register_strings(void) {
    zstr_add_table(kStrings, static_cast<int>(sizeof(kStrings) / sizeof(kStrings[0])));
}

ZdbgOverlay *zdbg_overlay_create(ZpWindow *window, ZrGpuDevice *gpu) {
    ZdbgOverlay *o = new ZdbgOverlay();
    o->window = window;
    o->gpu = gpu;
    IMGUI_CHECKVERSION();
    o->context = ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; /* the overlay keeps no file of its own */
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
    io.BackendRendererName = "zr_gpu";
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForOther(static_cast<SDL_Window *>(zp_window_library_handle(window)));
    zdbg_register_strings();
    zdbg_register_panel(o, "Frame statistics", draw_frame_stats, o);
    o->panels.back().open = true;
    zdbg_register_panel(o, "Memory", draw_memory, nullptr);
    return o;
}

void zdbg_overlay_destroy(ZdbgOverlay *o) {
    if (!o)
        return;
    ImGui::SetCurrentContext(o->context);
    for (ImTextureData *tex : ImGui::GetPlatformIO().Textures) {
        if (tex->RefCount == 1 && tex->GetTexID() != ImTextureID_Invalid) {
            zr_gpu_texture_destroy(o->gpu, reinterpret_cast<ZrGpuTexture *>(static_cast<uintptr_t>(tex->GetTexID())));
            tex->SetTexID(ImTextureID_Invalid);
            tex->SetStatus(ImTextureStatus_Destroyed);
        }
    }
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(o->context);
    delete o;
}

void zdbg_register_panel(ZdbgOverlay *o, const char *name, void (*draw)(void *user), void *user) {
    o->panels.push_back({name, draw, user, false});
    if (!o->open_words.empty())
        zdbg_overlay_open_panels(o, o->open_words.c_str());
}

int zdbg_overlay_open_panels(ZdbgOverlay *o, const char *words) {
    o->open_words = words ? words : "";
    std::vector<std::string> list;
    std::string word;
    for (const char *c = words ? words : "";; c++) {
        if (*c == ',' || *c == 0) {
            if (!word.empty())
                list.push_back(word);
            word.clear();
            if (*c == 0)
                break;
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
        }
    }
    std::vector<Panel *> chosen;
    for (Panel &panel : o->panels) {
        std::string name = panel.name;
        for (char &c : name)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (const std::string &w : list) {
            if (name.find(w) != std::string::npos) {
                chosen.push_back(&panel);
                break;
            }
        }
    }
    for (Panel &panel : o->panels)
        panel.open = false;
    for (size_t i = 0; i < chosen.size(); i++) {
        chosen[i]->open = true;
        chosen[i]->tile = static_cast<int>(i);
        chosen[i]->tile_count = static_cast<int>(chosen.size());
    }
    return static_cast<int>(chosen.size());
}

void zdbg_overlay_set_single_panel(ZdbgOverlay *o, const char *title, void (*draw)(void *user), void *user) {
    o->single = true;
    o->single_panel = {title, draw, user, true};
}

void zdbg_overlay_set_visible(ZdbgOverlay *o, bool visible) {
    o->visible = visible;
}

bool zdbg_overlay_visible(const ZdbgOverlay *o) {
    return o->visible;
}

void zdbg_overlay_set_page(ZdbgOverlay *o, const char *title, void (*draw)(void *user), void *user) {
    o->page = {title ? title : "", draw, user, false};
    o->has_page = draw != nullptr;
}

void zdbg_overlay_set_page_open(ZdbgOverlay *o, bool open) {
    open = open && o->has_page;
    o->page_focus = open && !o->page_open;
    o->page_open = open;
}

bool zdbg_overlay_page_open(const ZdbgOverlay *o) {
    return o->page_open;
}

bool zdbg_overlay_active(const ZdbgOverlay *o) {
    return o->visible || o->page_open;
}

bool zdbg_overlay_takes_input(const ZdbgOverlay *o) {
    if (o->page_open || o->single)
        return true;
    if (!o->visible)
        return false;
    ImGui::SetCurrentContext(o->context);
    return ImGui::GetIO().WantTextInput;
}

int zdbg_overlay_set_font(ZdbgOverlay *o, const char *path, float size) {
    std::string file = path ? path : "";
    if (!file.empty()) {
        std::FILE *f = std::fopen(file.c_str(), "rb");
        if (!f)
            return Z_ERROR_NOT_FOUND;
        std::fclose(f);
    }
    o->font_path = file;
    o->font_size = size;
    o->font_pending = true;
    return Z_OK;
}

bool zdbg_overlay_event(ZdbgOverlay *o, const ZpEvent *event) {
    if (!zdbg_overlay_active(o) || !event->native)
        return false;
    ImGui::SetCurrentContext(o->context);
    ImGui_ImplSDL3_ProcessEvent(static_cast<const SDL_Event *>(event->native));
    const ImGuiIO &io = ImGui::GetIO();
    switch (event->type) {
    case ZP_EVENT_KEY_DOWN:
    case ZP_EVENT_KEY_UP:
    case ZP_EVENT_TEXT: return (o->page_open || o->single) ? io.WantCaptureKeyboard : io.WantTextInput;
    case ZP_EVENT_MOUSE_MOVE:
    case ZP_EVENT_MOUSE_BUTTON:
    case ZP_EVENT_MOUSE_WHEEL: return io.WantCaptureMouse;
    case ZP_EVENT_GAMEPAD_BUTTON:
    case ZP_EVENT_GAMEPAD_AXIS: return (o->page_open || o->single) && io.NavActive;
    default: return false;
    }
}

namespace {

/* A font asked for by zdbg_overlay_set_font, loaded between frames. */
void apply_font(ZdbgOverlay *o) {
    o->font_pending = false;
    ImGuiIO &io = ImGui::GetIO();
    float size = o->font_size > 0 ? o->font_size : kBuiltInFontSize;
    if (o->font_path.empty()) {
        io.FontDefault = nullptr; /* the first font of the atlas, the built-in one */
        return;
    }
    if (io.Fonts->Fonts.empty())
        io.Fonts->AddFontDefault(); /* first, so that going back to it finds it */
    ImFont *font = io.Fonts->AddFontFromFileTTF(o->font_path.c_str(), size);
    if (font)
        io.FontDefault = font;
    else
        zlog_write(zlog_channel("dbg"), ZLOG_WARN, "the font file '%s' cannot be read", o->font_path.c_str());
}

/* The settings page: a window at the centre that takes most of the picture. */
void draw_page(ZdbgOverlay *o) {
    const ImGuiViewport *viewport = ImGui::GetMainViewport();
    ImVec2 size(std::min(viewport->WorkSize.x, std::max(640.0f, viewport->WorkSize.x * 0.8f)),
                std::min(viewport->WorkSize.y, std::max(480.0f, viewport->WorkSize.y * 0.85f)));
    ImGui::SetNextWindowPos(
        ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
        ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
    if (o->page_focus)
        ImGui::SetNextWindowFocus();
    o->page_focus = false;
    std::string title = std::string(zstr_get(o->page.name.c_str())) + "###zdbg_page";
    bool open = true;
    if (ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
        o->page.draw(o->page.user);
    ImGui::End();
    if (!open)
        o->page_open = false;
}

} // namespace

const ZrGpuUiList *zdbg_overlay_build(ZdbgOverlay *o) {
    if (!zdbg_overlay_active(o))
        return nullptr;
    ImGui::SetCurrentContext(o->context);
    if (o->font_pending)
        apply_font(o);
    /* The debug panels are worked with the mouse, so that the keyboard and the gamepad stay with
     * the game. Only the settings page and a single panel are moved through with them. */
    const ImGuiConfigFlags nav = ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    if (o->page_open || o->single)
        ImGui::GetIO().ConfigFlags |= nav;
    else
        ImGui::GetIO().ConfigFlags &= ~nav;
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    if (o->single) {
        const ImGuiViewport *viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        if (ImGui::Begin(o->single_panel.name.c_str(), nullptr,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoSavedSettings))
            o->single_panel.draw(o->single_panel.user);
        ImGui::End();
    } else if (o->visible && ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu((std::string(zstr_get("overlay.menu.panels")) + "###panels").c_str())) {
            for (Panel &panel : o->panels)
                ImGui::MenuItem(panel.name.c_str(), nullptr, &panel.open);
            ImGui::EndMenu();
        }
        if (o->has_page && ImGui::BeginMenu((std::string(zstr_get("overlay.menu.settings")) + "###settings").c_str())) {
            if (ImGui::MenuItem(zstr_get("overlay.menu.settings_open"), nullptr, o->page_open))
                zdbg_overlay_set_page_open(o, !o->page_open);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
    if (!o->single && o->page_open)
        draw_page(o);
    for (Panel &panel : o->panels) {
        if (o->single || !panel.open || !o->visible)
            continue;
        if (panel.tile >= 0) {
            const ImGuiViewport *viewport = ImGui::GetMainViewport();
            int columns = panel.tile_count <= 1 ? 1 : panel.tile_count <= 4 ? 2 : 3;
            int rows = (panel.tile_count + columns - 1) / columns;
            float width = viewport->WorkSize.x / static_cast<float>(columns);
            float height = viewport->WorkSize.y / static_cast<float>(rows);
            ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + width * static_cast<float>(panel.tile % columns),
                                           viewport->WorkPos.y + height * static_cast<float>(panel.tile / columns)),
                                    ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_FirstUseEver);
        } else {
            ImGui::SetNextWindowSize(ImVec2(520, 300), ImGuiCond_FirstUseEver);
        }
        if (ImGui::Begin(panel.name.c_str(), &panel.open))
            panel.draw(panel.user);
        ImGui::End();
    }
    ImGui::Render();

    ImDrawData *data = ImGui::GetDrawData();
    if (data->Textures) {
        for (ImTextureData *tex : *data->Textures) {
            if (tex->Status != ImTextureStatus_OK)
                update_texture(o, tex);
        }
    }
    o->vertices.clear();
    o->indices.clear();
    o->commands.clear();
    const ImVec2 scale = data->FramebufferScale;
    const ImVec2 origin = data->DisplayPos;
    for (const ImDrawList *draw_list : data->CmdLists) {
        const uint32_t vertex_base = static_cast<uint32_t>(o->vertices.size());
        const uint32_t index_base = static_cast<uint32_t>(o->indices.size());
        for (const ImDrawVert &v : draw_list->VtxBuffer)
            o->vertices.push_back(
                {(v.pos.x - origin.x) * scale.x, (v.pos.y - origin.y) * scale.y, v.uv.x, v.uv.y, v.col});
        for (ImDrawIdx index : draw_list->IdxBuffer)
            o->indices.push_back(index);
        for (const ImDrawCmd &cmd : draw_list->CmdBuffer) {
            if (cmd.UserCallback)
                continue;
            ZrGpuUiCommand c = {};
            c.texture = reinterpret_cast<ZrGpuTexture *>(static_cast<uintptr_t>(cmd.GetTexID()));
            c.first_index = index_base + cmd.IdxOffset;
            c.index_count = cmd.ElemCount;
            c.base_vertex = static_cast<int32_t>(vertex_base + cmd.VtxOffset);
            c.clip_x = static_cast<int>((cmd.ClipRect.x - origin.x) * scale.x);
            c.clip_y = static_cast<int>((cmd.ClipRect.y - origin.y) * scale.y);
            c.clip_w = static_cast<int>((cmd.ClipRect.z - cmd.ClipRect.x) * scale.x);
            c.clip_h = static_cast<int>((cmd.ClipRect.w - cmd.ClipRect.y) * scale.y);
            o->commands.push_back(c);
        }
    }
    o->list.vertices = o->vertices.data();
    o->list.vertex_count = static_cast<uint32_t>(o->vertices.size());
    o->list.indices = o->indices.data();
    o->list.index_count = static_cast<uint32_t>(o->indices.size());
    o->list.commands = o->commands.data();
    o->list.command_count = static_cast<uint32_t>(o->commands.size());
    return &o->list;
}

void zdbg_frame_stats_add(ZdbgOverlay *o, uint64_t present_interval_ns, uint64_t frame_work_ns) {
    std::lock_guard<std::mutex> lock(o->stats_mutex);
    o->intervals_ms[o->stats_next] = static_cast<float>(present_interval_ns) / 1e6f;
    o->work_ms[o->stats_next] = static_cast<float>(frame_work_ns) / 1e6f;
    o->stats_next = (o->stats_next + 1) % kHistory;
    o->stats_count++;
}
