#include "GameState.hpp"
#include <unordered_set>

using namespace geode::prelude;

matjson::Value state::editorSnapshot(int offset, int limit, bool selectedOnly) {
    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_editorUI) {
        return matjson::makeObject({ { "ok", false }, { "error", "not_in_editor" } });
    }

    auto selected = editor->m_editorUI->getSelectedObjects();
    auto source = selectedOnly ? selected : editor->m_objects;
    int total = source ? static_cast<int>(source->count()) : 0;
    if (offset < 0) offset = 0;
    if (limit < 1) limit = 1;
    if (limit > 100) limit = 100;

    auto items = matjson::Value::array();
    int idx = 0;
    int shown = 0;
    if (source) {
        for (auto obj : CCArrayExt<GameObject*>(source)) {
            if (idx++ < offset) continue;
            if (shown++ >= limit) break;
            items.push(matjson::makeObject({
                { "uid", obj->m_uniqueID },
                { "objectId", obj->m_objectID },
                { "x", obj->getPositionX() },
                { "y", obj->getPositionY() },
            }));
        }
    }

    return matjson::makeObject({
        { "ok", true },
        { "level", std::string(editor->m_level->m_levelName) },
        { "objectCount", static_cast<int>(editor->m_objects ? editor->m_objects->count() : 0) },
        { "selectedCount", static_cast<int>(selected ? selected->count() : 0) },
        { "offset", offset },
        { "total", total },
        { "selection", items },
    });
}

matjson::Value state::execute(std::string const& tool, matjson::Value const& args) {
    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_editorUI) {
        return matjson::makeObject({ { "ok", false }, { "error", "not_in_editor" } });
    }
    auto ui = editor->m_editorUI;

    if (tool == "get_editor_state") {
        int offset = static_cast<int>(args["offset"].asInt().unwrapOr(0));
        int limit = static_cast<int>(args["limit"].asInt().unwrapOr(30));
        bool selectedOnly = args["selectedOnly"].asBool().unwrapOr(false);
        return editorSnapshot(offset, limit, selectedOnly);
    }

    if (tool == "add_object") {
        int objectId = static_cast<int>(args["objectId"].asInt().unwrapOr(0));
        float x = static_cast<float>(args["x"].asDouble().unwrapOr(0.0));
        float y = static_cast<float>(args["y"].asDouble().unwrapOr(0.0));
        if (objectId < 1 || objectId > 10000) {
            return matjson::makeObject({ { "ok", false }, { "error", "invalid_object_id" } });
        }
        auto obj = editor->createObject(objectId, ccp(x, y), false);
        if (!obj) {
            return matjson::makeObject({ { "ok", false }, { "error", "create_object_failed" } });
        }
        return matjson::makeObject({
            { "ok", true },
            { "uid", obj->m_uniqueID },
            { "objectId", obj->m_objectID },
            { "x", obj->getPositionX() },
            { "y", obj->getPositionY() },
        });
    }

    if (tool == "select_objects") {
        auto uidsVal = args["uids"].asArray();
        if (uidsVal.isErr()) {
            return matjson::makeObject({ { "ok", false }, { "error", "missing_uids" } });
        }
        std::unordered_set<int> wanted;
        for (auto const& v : uidsVal.unwrap()) {
            if (auto id = v.asInt()) wanted.insert(static_cast<int>(id.unwrap()));
        }
        auto toSelect = CCArray::create();
        if (editor->m_objects) {
            for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
                if (wanted.contains(obj->m_uniqueID)) {
                    toSelect->addObject(obj);
                }
            }
        }
        ui->deselectAll();
        if (toSelect->count() > 0) {
            ui->selectObjects(toSelect, false);
        }
        return matjson::makeObject({
            { "ok", true },
            { "selectedCount", static_cast<int>(toSelect->count()) },
        });
    }

    if (tool == "move_selected") {
        float dx = static_cast<float>(args["dx"].asDouble().unwrapOr(0.0));
        float dy = static_cast<float>(args["dy"].asDouble().unwrapOr(0.0));
        auto selected = ui->getSelectedObjects();
        int moved = 0;
        if (selected) {
            for (auto obj : CCArrayExt<GameObject*>(selected)) {
                ui->moveObject(obj, ccp(dx, dy));
                ++moved;
            }
        }
        return matjson::makeObject({
            { "ok", true },
            { "movedCount", moved },
        });
    }

    if (tool == "delete_selected") {
        if (!args["confirm"].asBool().unwrapOr(false)) {
            return matjson::makeObject({ { "ok", false }, { "error", "confirm_required" } });
        }
        auto selected = ui->getSelectedObjects();
        int count = selected ? static_cast<int>(selected->count()) : 0;
        if (count > 0) {
            ui->onDeleteSelected(nullptr);
        }
        return matjson::makeObject({
            { "ok", true },
            { "deletedCount", count },
        });
    }

    return matjson::makeObject({ { "ok", false }, { "error", "unknown_tool" } });
}

int state::nudgeSelectionRight() {
    auto ui = EditorUI::get();
    if (!ui) return 0;
    int count = ui->getSelectedObjects()->count();
    // Same entry point as the editor's own move buttons.
    if (count > 0) ui->moveObjectCall(EditCommand::SmallRight);
    return count;
}
