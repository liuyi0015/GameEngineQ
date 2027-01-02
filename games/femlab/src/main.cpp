#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "FemCase.h"
#include "FemLabApplication.h"

namespace {

std::string outputPath(int argc, char* argv[]) {
    if (argc == 1) return "femlab_result.png";
    if (argc == 3 && std::string(argv[1]) == "--output") return argv[2];
    throw std::runtime_error("Usage: FemLab [--output result.png]");
}

} // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::string path;
    try {
        path = outputPath(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "FemLab: SDL_Init failed: " << SDL_GetError() << '\n';
        return 1;
    }
    if (!TTF_Init()) {
        std::cerr << "FemLab: TTF_Init failed: " << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }

    int exitCode = 0;
    try {
        FemLabApplication app(1120, 720, fem::makeCantileverCase());
        app.init();
        const auto& conditions = app.conditions();
        for (int step = 0; step < conditions.steps; ++step) {
            app.fixed_update(conditions.timeStep);
        }
        app.draw();
        if (!app.saveFrame(path)) {
            throw std::runtime_error("FemLab: failed to save " + path);
        }

        const auto& result = app.results();
        std::cout << std::fixed << std::setprecision(6)
                  << "FemLab offline case complete\n"
                  << "  material: " << result.material().name << '\n'
                  << "  nodes: " << result.restPositions().size() << '\n'
                  << "  tetrahedra: " << result.elements().size() << '\n'
                  << "  steps: " << result.stepCount() << '\n'
                  << "  max displacement: " << result.maxDisplacement() * 1000.0 << " mm\n"
                  << "  max von Mises: " << result.maxVonMises() / 1.0e6 << " MPa\n"
                  << "  elastic energy: " << result.elasticEnergy() << " J\n"
                  << std::scientific
                  << "  direct residual: " << result.residual() << '\n'
                  << "  result image: " << path << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        exitCode = 1;
    }

    TTF_Quit();
    SDL_Quit();
    return exitCode;
}
