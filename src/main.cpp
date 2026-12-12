#include "app.h"
#include "ui.h"

#include <Windows.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

#include <algorithm>
#include <filesystem>
#include <string_view>

namespace
{
using Microsoft::WRL::ComPtr;

/** @brief 从只读演示窗口的 OpenGL 后缓冲区写出 PNG。绝不抓取桌面或用户文件。 */
auto WritePreview(const wchar_t* name, int width, int height) -> bool
{
    if (width <= 0 || height <= 0 || std::filesystem::exists(name)) return false;
    const auto stride { static_cast<UINT>(width * 3) };
    std::vector<BYTE> pixels(static_cast<std::size_t>(stride) * height);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    if (glGetError() != GL_NO_ERROR) return false;
    for (std::size_t i {}; i < pixels.size(); i += 3) std::swap(pixels[i], pixels[i+2]);

    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IWICStream> stream;
    auto format { GUID_WICPixelFormat24bppBGR };
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(name, GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(width, height)) || FAILED(frame->SetPixelFormat(&format)) || format != GUID_WICPixelFormat24bppBGR)
        return false;
    for (int y { height - 1 }; y >= 0; --y)
        if (FAILED(frame->WritePixels(1, stride, stride, pixels.data() + static_cast<std::size_t>(y) * stride)))
            return false;
    return SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

auto Run(std::wstring_view args) -> int
{
    const bool files { args == L"--snapshot-files" };
    const bool capture { files || args == L"--snapshot" || args == L"--snapshot-compact" };
    const bool demo { capture || args == L"--demo" };
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    int x {}, y {}, availableW {}, availableH {};
    auto* monitor { glfwGetPrimaryMonitor() };
    glfwGetMonitorWorkarea(monitor, &x, &y, &availableW, &availableH);
    float dpi { 1.0f };
    glfwGetMonitorContentScale(monitor, &dpi, nullptr);
    const auto factor { capture ? 1.f : std::min({ dpi, (availableW - 30) / 1160.f, (availableH - 52) / 780.f }) };
    const int width { args == L"--snapshot-compact" ? 900 : static_cast<int>(1160 * factor) };
    const int height { args == L"--snapshot-compact" ? 650 : static_cast<int>(780 * factor) };
    auto* window { glfwCreateWindow(width, height, demo ? "Fuck OneDrive  |  Demo" : "Fuck OneDrive", nullptr, nullptr) };
    if (!window)
    {
        glfwTerminate();
        return 2;
    }
    const BOOL dark { TRUE };
    DwmSetWindowAttribute(glfwGetWin32Window(window), 20, &dark, sizeof(dark));
    glfwSetWindowSizeLimits(window, std::min(900, width), std::min(650, height), GLFW_DONT_CARE, GLFW_DONT_CARE);
    if (!capture)
    {
        glfwSetWindowPos(window, x + (availableW - width) / 2, y + (availableH - height) / 2);
        glfwShowWindow(window);
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(capture ? 0 : 1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ui::Init();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");
    int code {};
    {
        RecoveryApp app { demo, files ? 1 : 0 };
        int frame {};
        bool closing {};
        while (true)
        {
            if (capture) glfwPollEvents();
            else glfwWaitEventsTimeout(app.Busy() ? 0.033 : 0.08);
            if (glfwWindowShouldClose(window)) closing = true;
            if (closing)
            {
                if (!app.Busy()) break;
                app.Cancel();
                glfwSetWindowShouldClose(window, GLFW_FALSE);
            }
            int w {}, h {};
            glfwGetFramebufferSize(window, &w, &h);
            if ((w == 0 || h == 0) && !closing) continue;
            glfwGetWindowContentScale(window, &dpi, nullptr);
            ui::Layout(capture ? 1.f : std::max(0.6f, std::min({ dpi, w / 900.f, h / 650.f })));
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            app.Render();
            ImGui::Render();
            glViewport(0, 0, w, h);
            glClearColor(0.06f, 0.07f, 0.09f, 1.f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            if (capture && ++frame == 4)
            {
                const auto* filename { files ? L"files.png" : width == 900 ? L"compact.png" : L"overview.png" };
                code = WritePreview(filename, w, h) ? 0 : 3;
                break;
            }
            glfwSwapBuffers(window);
        }
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return code;
}
} // namespace

int APIENTRY wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int)
{
    const auto init { CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED) };
    if (FAILED(init)) return 1;
    const auto code { Run(arguments) };
    CoUninitialize();
    return code;
}
