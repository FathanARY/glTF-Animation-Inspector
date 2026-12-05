#include "glb.h"

#include <exception>
#include <filesystem>
#include <iostream>

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cout << "Usage: gltf-inspector <file.glb>\n";
        return argc == 1 ? 0 : 1;
    }
    try {
        const auto asset = inspector::load_glb(std::filesystem::u8path(argv[1]));
        std::cout << asset.skin.joints.size() << " joints, " << asset.primitives.size() << " primitives\n";
        for (const auto& clip : asset.clips) {
            std::cout << clip.name << " (" << clip.duration << " s)\n";
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
