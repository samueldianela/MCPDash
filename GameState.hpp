#pragma once
#include <Geode/Geode.hpp>

// Game access only, no UI or network. Call on the main thread.
namespace state {
    matjson::Value editorSnapshot(int offset = 0, int limit = 8, bool selectedOnly = true);
    matjson::Value execute(std::string const& tool, matjson::Value const& args);
    // Returns how many objects were selected (0 = nothing done).
    int nudgeSelectionRight();
}
