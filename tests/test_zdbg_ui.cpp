/* The C drawing calls of the debug overlay, on an interface context without a window. */
#include "zohar/zdbg.h"
#include "ztest.h"

#include <imgui.h>

#include <cstring>

int main() {
    IMGUI_CHECKVERSION();
    ImGuiContext *context = ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;

    bool flag = true;
    int number = 5;
    char text[16] = "abc";
    float values[4] = {0.1f, 0.5f, 0.2f, 0.9f};
    int rows = 0;
    bool clicked = true;

    for (int frame = 0; frame < 3; frame++) {
        ImGui::NewFrame();
        ImGui::Begin("test");
        zdbg_text("number %d, text %s", number, text);
        zdbg_text_colored(0xFF40C0FFu, "colored");
        zdbg_separator();
        clicked = zdbg_button("press");
        zdbg_same_line();
        ZTEST_CHECK(!zdbg_checkbox("flag", &flag));
        ZTEST_CHECK(!zdbg_input_int("number", &number));
        ZTEST_CHECK(!zdbg_input_text("text", text, sizeof(text)));
        ZTEST_CHECK(!zdbg_selectable("item", false));
        zdbg_progress_bar(0.5f, 0, "half");
        zdbg_plot_lines("plot", values, 4, 0, 0.0f, 1.0f, 30.0f);
        zdbg_push_id(7);
        zdbg_pop_id();
        ZTEST_CHECK(zdbg_collapsing_header("header", true));
        if (zdbg_begin_table("table", 2, 0)) {
            zdbg_table_column("a");
            zdbg_table_column("b");
            zdbg_table_headers();
            for (int i = 0; i < 3; i++) {
                zdbg_table_next_row();
                zdbg_table_next_column();
                zdbg_text("row %d", i);
                zdbg_table_next_column();
                zdbg_text("cell");
                if (frame == 0)
                    rows++;
            }
            zdbg_end_table();
        }
        if (zdbg_begin_child("child", 0, 60)) {
            zdbg_text("inside");
            zdbg_scroll_to_end_if_at_end();
        }
        zdbg_end_child();
        ImGui::End();
        ImGui::Render();
    }
    ZTEST_CHECK(!clicked);
    ZTEST_CHECK_EQ(rows, 3);
    ZTEST_CHECK_EQ(number, 5);
    ZTEST_CHECK_STR(text, "abc");
    const ImDrawData *data = ImGui::GetDrawData();
    ZTEST_CHECK(data != nullptr && data->CmdListsCount > 0 && data->TotalVtxCount > 100);
    ImGui::DestroyContext(context);
    ZTEST_END();
}
