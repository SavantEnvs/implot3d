// implot3d_selftest: known-answer functional checks for implot3d (upstream ships no test suite).
// Drives a headless Dear ImGui context and asserts concrete values: built-in colormap keys, colormap
// sampling, quaternion math, the plot->pixel projection (center/axis ordering), that items emit draw
// geometry proportional to their data, and that a negative spec.Offset indexes like its positive
// modular equivalent (upstream fix 987afca). Prints "PASS <name>" / "FAIL <name>" per check and a
// final "SUMMARY passed=<p> failed=<f>" line that mayhem/test.sh turns into a CTRF report.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "imgui.h"
#include "implot3d.h"

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond)                              \
    do {                                               \
        if (cond) {                                    \
            g_pass++;                                  \
            printf("PASS %s\n", name);                 \
        } else {                                       \
            g_fail++;                                  \
            printf("FAIL %s (%s)\n", name, #cond);     \
        }                                              \
    } while (0)

static bool near(double a, double b, double eps = 1e-4) { return fabs(a - b) <= eps; }

// Run one frame with a single plot; `body` runs between BeginPlot and EndPlot. Returns the number of
// vertices the window draw list holds after the plot (items + decorations).
template <class F> static int run_frame(F body, bool* began = nullptr) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(780, 580));
    ImGui::Begin("w");
    bool ok = ImPlot3D::BeginPlot("plot", ImVec2(600, 500), ImPlot3DFlags_NoLegend | ImPlot3DFlags_NoTitle);
    if (began) *began = ok;
    int vtx = 0;
    if (ok) {
        body();
        ImPlot3D::EndPlot();
    }
    vtx = ImGui::GetWindowDrawList()->VtxBuffer.Size;
    ImGui::End();
    ImGui::Render();
    return vtx;
}

static std::vector<ImDrawVert> capture_line(int offset) {
    const double xs[5] = {0.0, 1.0, 2.0, 3.0, 4.0};
    const double ys[5] = {0.0, 2.0, 0.5, 1.5, 4.0};
    const double zs[5] = {4.0, 0.0, 3.0, 1.0, 2.0};
    std::vector<ImDrawVert> out;
    run_frame([&] {
        ImPlot3D::SetupAxesLimits(0, 4, 0, 4, 0, 4, ImPlot3DCond_Always);
        ImPlot3DSpec spec;
        spec.Offset = offset;
        spec.LineColor = ImVec4(1, 0, 0, 1);
        ImPlot3D::PlotLine("line", xs, ys, zs, 5, spec);
        ImDrawList* dl = ImPlot3D::GetPlotDrawList();
        (void)dl;
    });
    ImDrawData* dd = ImGui::GetDrawData();
    for (int l = 0; l < dd->CmdListsCount; l++)
        for (int v = 0; v < dd->CmdLists[l]->VtxBuffer.Size; v++) out.push_back(dd->CmdLists[l]->VtxBuffer[v]);
    return out;
}

static bool same_verts(const std::vector<ImDrawVert>& a, const std::vector<ImDrawVert>& b) {
    if (a.size() != b.size() || a.empty()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (!near(a[i].pos.x, b[i].pos.x, 1e-3) || !near(a[i].pos.y, b[i].pos.y, 1e-3) || a[i].col != b[i].col) return false;
    return true;
}

int main() {
    ImGui::CreateContext();
    ImPlot3D::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    unsigned char* px;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);

    // --- Colormaps -------------------------------------------------------------------------------
    CHECK("colormap_count_builtin", ImPlot3D::GetColormapCount() == 16);
    CHECK("colormap_name_viridis", strcmp(ImPlot3D::GetColormapName(ImPlot3DColormap_Viridis), "Viridis") == 0);
    CHECK("colormap_index_jet", ImPlot3D::GetColormapIndex("Jet") == ImPlot3DColormap_Jet);
    CHECK("colormap_index_unknown", ImPlot3D::GetColormapIndex("no-such-map") == -1);
    {
        ImU32 cols[3] = {IM_COL32(255, 0, 0, 255), IM_COL32(0, 255, 0, 255), IM_COL32(0, 0, 255, 255)};
        int cm = ImPlot3D::AddColormap("rgb", cols, 3, false);
        CHECK("colormap_add_index", cm == 16 && ImPlot3D::GetColormapCount() == 17);
        CHECK("colormap_size", ImPlot3D::GetColormapSize(cm) == 3);
        ImVec4 c1 = ImPlot3D::GetColormapColor(1, cm);
        CHECK("colormap_key_green", near(c1.x, 0) && near(c1.y, 1) && near(c1.z, 0) && near(c1.w, 1));
        ImVec4 c4 = ImPlot3D::GetColormapColor(4, cm);  // wraps modulo size -> key 1
        CHECK("colormap_key_wraps", near(c4.y, 1) && near(c4.x, 0));
        ImVec4 s0 = ImPlot3D::SampleColormap(0.0f, cm), s1 = ImPlot3D::SampleColormap(1.0f, cm);
        CHECK("colormap_sample_ends", near(s0.x, 1) && near(s0.z, 0) && near(s1.z, 1) && near(s1.x, 0));
        ImVec4 sm = ImPlot3D::SampleColormap(0.25f, cm);  // halfway between red and green
        CHECK("colormap_sample_lerp", near(sm.x, 0.5, 0.01) && near(sm.y, 0.5, 0.01) && near(sm.z, 0, 0.01));
    }

    // --- Quaternion / point math -----------------------------------------------------------------
    {
        ImPlot3DQuat q = ImPlot3DQuat::FromElAz(0.3, 0.7);
        ImPlot3DPoint p = q.Inverse() * (q * ImPlot3DPoint(1, 2, 3));
        CHECK("quat_inverse_roundtrip", near(p.x, 1) && near(p.y, 2) && near(p.z, 3) && near(q.Length(), 1.0));
        ImPlot3DQuat r90(M_PI / 2, ImPlot3DPoint(0, 0, 1));
        ImPlot3DPoint v = r90 * ImPlot3DPoint(1, 0, 0);
        CHECK("quat_rotate_z90", near(v.x, 0) && near(v.y, 1) && near(v.z, 0));
        CHECK("quat_unit_length", near(r90.Length(), 1.0));
        ImPlot3DPoint a(1, 0, 0), b(0, 1, 0);
        ImPlot3DPoint c = a.Cross(b);
        CHECK("point_cross", near(c.x, 0) && near(c.y, 0) && near(c.z, 1) && near(a.Dot(b), 0));
    }

    // --- Projection -------------------------------------------------------------------------------
    {
        ImVec2 center, px_x, rect_pos, rect_size;
        bool began = false;
        for (int f = 0; f < 3; f++)  // let the plot settle (first frames lay out the window)
            run_frame(
                [&] {
                    ImPlot3D::SetupAxesLimits(-1, 1, -1, 1, -1, 1, ImPlot3DCond_Always);
                    ImPlot3D::SetupBoxRotation(0.0, 0.0, false, ImPlot3DCond_Always);  // looking down -Y: X right, Z up
                    center = ImPlot3D::PlotToPixels(0, 0, 0);
                    px_x = ImPlot3D::PlotToPixels(1, 0, 0);
                    rect_pos = ImPlot3D::GetPlotRectPos();
                    rect_size = ImPlot3D::GetPlotRectSize();
                },
                &began);
        CHECK("plot_begins", began);
        CHECK("plot_rect_nonempty", rect_size.x > 100 && rect_size.y > 100);
        CHECK("project_center_inside", center.x > rect_pos.x && center.x < rect_pos.x + rect_size.x && center.y > rect_pos.y &&
                                           center.y < rect_pos.y + rect_size.y);
        CHECK("project_center_middle", near(center.x, rect_pos.x + rect_size.x / 2, 2.0) && near(center.y, rect_pos.y + rect_size.y / 2, 2.0));
        CHECK("project_x_to_right", px_x.x > center.x + 10 && near(px_x.y, center.y, 1.0));
    }

    // --- Items emit geometry ------------------------------------------------------------------------
    {
        const double xs[8] = {0, 1, 2, 3, 0, 1, 2, 3}, ys[8] = {0, 1, 0, 1, 2, 3, 2, 3}, zs[8] = {0, 0, 1, 1, 2, 2, 3, 3};
        auto lim = [] { ImPlot3D::SetupAxesLimits(0, 4, 0, 4, 0, 4, ImPlot3DCond_Always); };
        int base = run_frame([&] { lim(); });
        int sc2 = run_frame([&] { lim(); ImPlot3DSpec s; s.Marker = ImPlot3DMarker_Square; ImPlot3D::PlotScatter("s", xs, ys, zs, 2, s); });
        int sc8 = run_frame([&] { lim(); ImPlot3DSpec s; s.Marker = ImPlot3DMarker_Square; ImPlot3D::PlotScatter("s", xs, ys, zs, 8, s); });
        CHECK("scatter_emits_vertices", sc2 > base);
        CHECK("scatter_scales_with_count", sc8 > sc2);
        int tri = run_frame([&] { lim(); ImPlot3D::PlotTriangle("t", xs, ys, zs, 6); });
        CHECK("triangle_emits_vertices", tri > base);
        unsigned int idx[6] = {0, 1, 2, 2, 3, 0};
        int mesh = run_frame([&] { lim(); ImPlot3D::PlotMesh("m", xs, ys, zs, idx, 4, 6); });
        CHECK("mesh_emits_vertices", mesh > base);
        double sx[9], sy[9], sz[9];
        for (int i = 0; i < 9; i++) { sx[i] = i % 3; sy[i] = i / 3; sz[i] = (i * 7) % 4; }
        int surf = run_frame([&] { lim(); ImPlot3D::PlotSurface("sf", sx, sy, sz, 3, 3); });
        CHECK("surface_emits_vertices", surf > base);
    }

    // --- Offset semantics (987afca) ---------------------------------------------------------------
    {
        for (int f = 0; f < 2; f++) capture_line(0);
        std::vector<ImDrawVert> pos2 = capture_line(2);
        std::vector<ImDrawVert> neg3 = capture_line(-3);  // -3 mod 5 == 2
        std::vector<ImDrawVert> zero = capture_line(0);
        std::vector<ImDrawVert> five = capture_line(5);   //  5 mod 5 == 0
        CHECK("offset_negative_equals_positive_mod", same_verts(pos2, neg3));
        CHECK("offset_wraps_at_count", same_verts(zero, five));
        CHECK("offset_changes_geometry", !same_verts(zero, pos2));
    }

    ImPlot3D::DestroyContext();
    ImGui::DestroyContext();
    printf("SUMMARY passed=%d failed=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
