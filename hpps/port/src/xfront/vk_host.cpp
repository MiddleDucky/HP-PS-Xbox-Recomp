#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "app/app.h"
#include "render_queue.h"
#include "vk_host.h"
#include "xgpu.h"

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#if defined(_WIN32) && !defined(XBE_LIFTER)
#include <backends/imgui_impl_win32.h>
#else
#include <chrono>
#endif

namespace gpu {

namespace {
#if !defined(_WIN32) || defined(XBE_LIFTER)
void ImGuiHostNewFrame() {
    static auto last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    ImGuiIO& io = ImGui::GetIO();
    RECT r{};
    GetClientRect(static_cast<HWND>(app::Window()), &r);
    io.DisplaySize = ImVec2(float(std::max<LONG>(r.right, 1)), float(std::max<LONG>(r.bottom, 1)));
    io.DeltaTime = std::max(1e-4f, std::chrono::duration<float>(now - last).count());
    last = now;
}
#endif
void CountFps() {
    static uint32_t fps_n_ = 0;
    static int64_t fps_t_ = 0;
    static uint64_t cpu_last_ = 0;
    fps_n_++;
    LARGE_INTEGER now, freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    if (!fps_t_) fps_t_ = now.QuadPart;
    double el = double(now.QuadPart - fps_t_) / double(freq.QuadPart);
    if (el < 0.5) return;
    app::g_fps = float(fps_n_ / el);
    app::g_perf.frame_ms = float(el * 1000.0 / fps_n_);
    XgpuStats st{};
    if (xgpu_stats(&st)) {
        if (st.gpu_ms >= 0 && st.frames) {
            app::g_perf.gpu_ms = float(st.gpu_ms / st.frames);
            app::g_perf.gpu_pct = float(std::min(100.0, st.gpu_ms / (el * 10.0)));
        }
        app::g_perf.vram_mb = st.vram_mb;
        app::g_perf.vram_budget_mb = st.vram_budget_mb;
    }
    FILETIME c, e, k, u;
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
        uint64_t t = (uint64_t(k.dwHighDateTime) << 32 | k.dwLowDateTime) +
                     (uint64_t(u.dwHighDateTime) << 32 | u.dwLowDateTime);
        if (cpu_last_) {
            double cores = double(t - cpu_last_) / (el * 1e7);
            static const double ncpu = double(std::max<DWORD>(1, GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)));
            app::g_perf.cpu_cores = float(cores);
            app::g_perf.cpu_pct = float(std::min(100.0, cores * 100.0 / ncpu));
        }
        cpu_last_ = t;
    }
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        app::g_perf.ram_mb = float(double(pmc.WorkingSetSize) / 1048576.0);
    fps_n_ = 0;
    fps_t_ = now.QuadPart;
}
}

}
#include "ui/f10.h"
#include "ui/rml_vk.h"
namespace gpu {

void VkHostPanel() {
    XgpuVkInfo vi{};
    if (!xgpu_vk_info(&vi)) return;
    app::InitUi();
    static XgpuVkInfo info;
    info = vi;
    bool loaded = ImGui_ImplVulkan_LoadFunctions(
        [](const char* name, void*) { return reinterpret_cast<PFN_vkVoidFunction>(info.proc(name)); });
    static VkFormat format;
    format = VkFormat(vi.window_format);
    ImGui_ImplVulkan_InitInfo ii{};
    ii.Instance = static_cast<VkInstance>(vi.instance);
    ii.PhysicalDevice = static_cast<VkPhysicalDevice>(vi.physical_device);
    ii.Device = static_cast<VkDevice>(vi.device);
    ii.QueueFamily = vi.queue_family;
    ii.Queue = static_cast<VkQueue>(vi.queue);
    ii.DescriptorPool = static_cast<VkDescriptorPool>(vi.descriptor_pool);
    ii.MinImageCount = 2;
    ii.ImageCount = vi.image_count;
    ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    ii.UseDynamicRendering = true;
    ii.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ii.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    ii.PipelineRenderingCreateInfo.pColorAttachmentFormats = &format;
    if (!loaded || !ImGui_ImplVulkan_Init(&ii)) {
        std::fprintf(stderr, "[VK] the F10 panel could not start (ImGui Vulkan backend)\n");
        return;
    }
    xgpu_set_ui(
        [](void* cmd, void*) {
            std::lock_guard lock(app::UiLock());
            ImGui_ImplVulkan_NewFrame();
#if defined(_WIN32) && !defined(XBE_LIFTER)
            ImGui_ImplWin32_NewFrame();
#else
            ImGuiHostNewFrame();
#endif
            ImGui::NewFrame();
            app::DrawUi();
            ImGui::Render();
            ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), static_cast<VkCommandBuffer>(cmd));
            ui::F10Frame(cmd);
        },
        nullptr);
    static ui::RmlVk rml;
    if (rml.Init(info) && ui::F10Init(&rml)) std::fprintf(stderr, "[VK] F10 panel on Vulkan (RmlUi); FPS counter and skip hint on ImGui\n");
    else std::fprintf(stderr, "[VK] RmlUi could not start: no F10 panel\n");
}

void VkHostAfterPresent() {
    static bool capture_key = false;
#ifndef HPPOA_RELEASE
    bool key = ((GetAsyncKeyState(VK_F12) | GetAsyncKeyState(VK_INSERT)) & 0x8000) != 0;
    if (key && !capture_key) {
        CreateDirectoryA("captures", nullptr);
        char dir[64];
        std::snprintf(dir, sizeof dir, "captures/vk_%llu", (unsigned long long)GetTickCount64());
        CreateDirectoryA(dir, nullptr);
        const std::string d = dir;
        xf::rq::Run([d] { xgpu_capture(d.c_str()); });
    }
    capture_key = key;
#endif
    CountFps();
}

}
