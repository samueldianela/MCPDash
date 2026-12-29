#include "GameState.hpp"
#include "EditorInternal.hpp"

using namespace geode::prelude;

matjson::Value state::editorSnapshot(int offset, int limit, bool selectedOnly) {
    matjson::Value err;
    auto ctx = mcpdash::getContext("get_editor_state", err, true);
    if (!ctx.editor) return err;

    auto editor = ctx.editor;
    auto ui = ctx.ui;
    auto selected = ui->getSelectedObjects();
    auto source = selectedOnly ? selected : editor->m_objects;
    int total = source ? static_cast<int>(source->count()) : 0;
    if (offset < 0) offset = 0;
    limit = std::clamp(limit, 1, 100);

    auto items = matjson::Value::array();
    int idx = 0;
    int shown = 0;
    if (source) {
        for (auto obj : CCArrayExt<GameObject*>(source)) {
            if (idx++ < offset) continue;
            if (shown++ >= limit) break;
            items.push(mcpdash::serializeObject(obj, false));
        }
    }

    auto mode = editor->m_playbackMode;
    std::string modeStr = mode == PlaybackMode::Playing ? "playing"
                        : (mode == PlaybackMode::Paused ? "paused" : "stopped");

    float layerX = 0.f, layerY = 0.f, zoom = 1.f, centerX = 0.f, centerY = 0.f;
    if (editor->m_objectLayer) {
        auto p = editor->m_objectLayer->getPosition();
        layerX = p.x;
        layerY = p.y;
        zoom = editor->m_objectLayer->getScale() > 0.f ? editor->m_objectLayer->getScale() : 1.f;
        auto win = CCDirector::get()->getWinSize();
        centerX = (win.width * 0.5f - layerX) / zoom;
        centerY = (win.height * 0.5f - layerY) / zoom;
    }

    int undoCount = editor->m_undoObjects ? static_cast<int>(editor->m_undoObjects->count()) : 0;
    int redoCount = editor->m_redoObjects ? static_cast<int>(editor->m_redoObjects->count()) : 0;

    return mcpdash::okResult("get_editor_state", matjson::makeObject({
        { "level", editor->m_level ? std::string(editor->m_level->m_levelName) : std::string("") },
        { "objectCount", static_cast<int>(editor->m_objects ? editor->m_objects->count() : 0) },
        { "selectedCount", static_cast<int>(selected ? selected->count() : 0) },
        { "offset", offset },
        { "total", total },
        { "objects", items },
        { "selection", items }, // backward-compatible alias
        { "currentLayer", static_cast<int>(editor->m_currentLayer) },
        { "layerLocked", editor->isLayerLocked(editor->m_currentLayer) },
        { "playbackMode", modeStr },
        { "isPlaytesting", mode != PlaybackMode::Not },
        { "isPaused", mcpdash::findPauseLayer() != nullptr },
        { "viewport", matjson::makeObject({
            { "layerX", layerX },
            { "layerY", layerY },
            { "centerX", centerX },
            { "centerY", centerY },
            { "zoom", zoom },
        }) },
        { "settings", matjson::makeObject({
            { "showGrid", editor->m_showGrid },
            { "hideGridOnPlay", editor->m_hideGridOnPlay },
            { "layerLockingEnabled", editor->m_layerLockingEnabled },
            { "keepEditorLayer", editor->m_keepEditorLayer },
            { "showGround", editor->m_showGround },
            { "previewMode", editor->m_previewMode },
            { "gridSize", ui->m_gridSize },
            { "customGridEnabled", ui->m_customGridEnabled },
            { "customGridSize", ui->m_customGridSize },
            { "swipeEnabled", ui->m_swipeEnabled },
            { "freeMoveEnabled", ui->m_freeMoveEnabled },
        }) },
        { "history", matjson::makeObject({
            { "undoAvailable", undoCount },
            { "redoAvailable", redoCount },
        }) },
    }));
}

matjson::Value state::execute(std::string const& tool, matjson::Value const& args) {
    if (tool == "get_editor_state") {
        int offset = static_cast<int>(args["offset"].asInt().unwrapOr(0));
        int limit = static_cast<int>(args["limit"].asInt().unwrapOr(30));
        bool selectedOnly = args["selectedOnly"].asBool().unwrapOr(false);
        return editorSnapshot(offset, limit, selectedOnly);
    }

    if (tool == "get_capabilities") {
        auto editor = LevelEditorLayer::get();
        auto tools = matjson::Value::array();
        for (char const* name : {
            "get_editor_state", "get_capabilities",
            "add_object", "add_objects", "edit_objects", "move_selected",
            "remove_objects", "delete_selected", "select_objects", "deselect_all",
            "copy_objects", "paste_objects", "duplicate_selected",
            "edit_groups", "inspect_object_values", "copy_values", "paste_state",
            "inspect_colors", "copy_color", "paste_color", "edit_color_channel",
            "rotate_objects", "scale_objects", "flip_objects", "set_slope", "set_snap",
            "swipe_control", "go_to_layer", "set_zoom", "move_viewport",
            "playtest_control", "pause_menu_control", "editor_settings",
            "undo_action", "redo_action"
        }) {
            tools.push(std::string(name));
        }
        return mcpdash::okResult(tool, matjson::makeObject({
            { "version", "0.3.0" },
            { "inEditor", editor != nullptr && editor->m_editorUI != nullptr },
            { "isPlaytesting", mcpdash::isPlaytesting(editor) },
            { "tools", tools },
            { "limitations", matjson::makeObject({
                { "objectIdMutation", "GameObject::m_objectID cannot be safely mutated in place; use set_slope action='replace' or remove+create." },
                { "destructivePauseActions", "Exit-without-save and delete-level pause actions are intentionally not exposed." },
                { "liveInGameVerification", "Build-verified via GitHub Actions; live GD verification depends on user device." },
            }) },
        }));
    }

    if (auto res = mcpdash::handleObjectTools(tool, args); res.isObject()) return res;
    if (auto res = mcpdash::handleConfigTools(tool, args); res.isObject()) return res;
    if (auto res = mcpdash::handleGeometryTools(tool, args); res.isObject()) return res;
    if (auto res = mcpdash::handleControlTools(tool, args); res.isObject()) return res;

    return mcpdash::errResult(tool, "unknown_tool", fmt::format("Unknown tool '{}'.", tool));
}

int state::nudgeSelectionRight() {
    auto ui = EditorUI::get();
    if (!ui) return 0;
    auto sel = ui->getSelectedObjects();
    int count = sel ? static_cast<int>(sel->count()) : 0;
    if (count > 0) ui->moveObjectCall(EditCommand::SmallRight);
    return count;
}
