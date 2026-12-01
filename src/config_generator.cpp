#include "mod/Config.h"
#include <filesystem>
#include <fstream>
#include <iostream>
static bool writeJson(const std::filesystem::path& path, const nlohmann::json& value) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << value.dump(2) << '\n';
    return out.good();
}
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "Usage: config_generator <output-directory>\n"; return 2; }
    const std::filesystem::path dir(argv[1]);
    if (!writeJson(dir / "config.json", hybridlod_mod::makeDefaultConfigJson())) return 1;
    if (!writeJson(dir / "config.schema.json", hybridlod_mod::makeConfigSchemaJson())) return 1;
    return 0;
}
