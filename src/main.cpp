#include "desktop.h"

#include <exception>
#include <stdexcept>

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <windows.h>
#include <shellapi.h>

namespace {

struct Glfw {
    Glfw()
    {
        if (!glfwInit()) {
            throw std::runtime_error("Could not initialize GLFW.");
        }
    }
    ~Glfw() { glfwTerminate(); }
};

struct Gui {
    explicit Gui(GLFWwindow* window)
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        try {
            inspector::style_desktop();
            if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
                throw std::runtime_error("Could not initialize the desktop input backend.");
            }
            glfw_initialized = true;
            if (!ImGui_ImplOpenGL3_Init("#version 330 core")) {
                throw std::runtime_error("Could not initialize the desktop rendering backend.");
            }
        } catch (...) {
            if (glfw_initialized) {
                ImGui_ImplGlfw_Shutdown();
            }
            ImGui::DestroyContext();
            throw;
        }
    }
    ~Gui()
    {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }

    bool glfw_initialized = false;
};

int run(int show_command)
{
    const Glfw glfw;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, show_command == SW_HIDE ? GLFW_FALSE : GLFW_TRUE);
    const std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window(
        glfwCreateWindow(1320, 810, "glTF Animation Inspector", nullptr, nullptr), glfwDestroyWindow);
    if (!window) {
        throw std::runtime_error("Could not open a window with OpenGL 3.3. Check the graphics driver.");
    }
    glfwSetWindowSizeLimits(window.get(), 860, 580, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window.get());
    glfwSwapInterval(1);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        throw std::runtime_error("Could not load OpenGL functions.");
    }
    glGetError();

    const Gui gui(window.get());
    inspector::Desktop desktop;
    int arg_count = 0;
    const std::unique_ptr<wchar_t*, decltype(&LocalFree)> args(
        CommandLineToArgvW(GetCommandLineW(), &arg_count), LocalFree);
    if (args && arg_count > 1) {
        if (desktop.open(inspector::Side::a, std::filesystem::path(args.get()[1])) && arg_count > 2) {
            desktop.open(inspector::Side::b, std::filesystem::path(args.get()[2]));
        }
    }

    double previous = glfwGetTime();
    while (!glfwWindowShouldClose(window.get())) {
        if (glfwGetWindowAttrib(window.get(), GLFW_ICONIFIED)) {
            glfwWaitEventsTimeout(0.05);
        } else {
            glfwPollEvents();
        }
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window.get(), &width, &height);
        const double now = glfwGetTime();
        if (width > 0 && height > 0) {
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            desktop.draw(window.get(), now - previous);
            ImGui::Render();
            glViewport(0, 0, width, height);
            glClearColor(0.07f, 0.09f, 0.12f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(window.get());
        }
        previous = now;
    }
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show_command)
{
    try {
        return run(show_command);
    } catch (const std::exception& error) {
        if (show_command != SW_HIDE) {
            MessageBoxA(nullptr, error.what(), "glTF Animation Inspector", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
