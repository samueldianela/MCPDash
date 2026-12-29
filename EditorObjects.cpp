#include "EditorInternal.hpp"

namespace mcpdash {
    namespace {
        std::string s_lastClipboard;
    }

    matjson::Value handleObjectTools(std::string const& tool, matjson::Value const& args) {
        matjson::Value err;

        if (tool == "add_object") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            int objectId = static_cast<int>(args["objectId"].asInt().unwrapOr(0));
            float x = static_cast<float>(args["x"].asDouble().unwrapOr(0.0));
            float y = static_cast<float>(args["y"].asDouble().unwrapOr(0.0));
            if (objectId < 1 || objectId > 10000) {
                return errResult(tool, "invalid_object_id", "objectId must be between 1 and 10000.");
            }
            auto obj = ctx.editor->createObject(objectId, ccp(x, y), false);
            if (!obj) {
                return errResult(tool, "create_object_failed", fmt::format("Failed to create objectId {}.", objectId));
            }
            auto applied = matjson::Value::array();
            auto unsupported = matjson::Value::array();
            auto props = args;
            props.erase("objectId");
            props.erase("x");
            props.erase("y");
            applyObjectProperties(ctx, obj, props, applied, unsupported);
            ctx.ui->updateObjectInfoLabel();
            auto out = serializeObject(obj, true);
            out["appliedFields"] = applied;
            return okResult(tool, out);
        }

        if (tool == "add_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto listRes = args["objects"].asArray();
            if (listRes.isErr()) {
                return errResult(tool, "missing_objects", "Provide an 'objects' array.");
            }
            auto const& list = listRes.unwrap();
            if (list.empty() || list.size() > 100) {
                return errResult(tool, "invalid_batch_size", "objects array must contain 1 to 100 items.");
            }
            auto created = matjson::Value::array();
            auto errors = matjson::Value::array();
            for (size_t i = 0; i < list.size(); ++i) {
                auto const& item = list[i];
                int objectId = static_cast<int>(item["objectId"].asInt().unwrapOr(0));
                float x = static_cast<float>(item["x"].asDouble().unwrapOr(0.0));
                float y = static_cast<float>(item["y"].asDouble().unwrapOr(0.0));
                if (objectId < 1 || objectId > 10000) {
                    errors.push(matjson::makeObject({ { "index", static_cast<int>(i) }, { "error", "invalid_object_id" } }));
                    continue;
                }
                auto obj = ctx.editor->createObject(objectId, ccp(x, y), false);
                if (!obj) {
                    errors.push(matjson::makeObject({ { "index", static_cast<int>(i) }, { "error", "create_object_failed" } }));
                    continue;
                }
                auto applied = matjson::Value::array();
                auto unsupported = matjson::Value::array();
                auto props = item;
                props.erase("objectId");
                props.erase("x");
                props.erase("y");
                applyObjectProperties(ctx, obj, props, applied, unsupported);
                created.push(serializeObject(obj, false));
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "createdCount", static_cast<int>(created.size()) },
                { "errorCount", static_cast<int>(errors.size()) },
                { "created", created },
                { "errors", errors },
            }));
        }

        if (tool == "edit_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "No objects selected or matched the provided uids.");
            }
            auto updated = matjson::Value::array();
            auto appliedAny = matjson::Value::array();
            auto unsupportedAny = matjson::Value::array();
            bool recordedFields = false;
            for (auto obj : CCArrayExt<GameObject*>(targets)) {
                auto applied = matjson::Value::array();
                auto unsupported = matjson::Value::array();
                applyObjectProperties(ctx, obj, args, applied, unsupported);
                if (!recordedFields) {
                    appliedAny = applied;
                    unsupportedAny = unsupported;
                    recordedFields = true;
                }
                updated.push(serializeObject(obj, false));
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "affectedCount", static_cast<int>(targets->count()) },
                { "appliedFields", appliedAny },
                { "unsupportedFields", unsupportedAny },
                { "objects", updated },
            }));
        }

        if (tool == "move_selected") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            float dx = static_cast<float>(args["dx"].asDouble().unwrapOr(0.0));
            float dy = static_cast<float>(args["dy"].asDouble().unwrapOr(0.0));
            auto selected = ctx.ui->getSelectedObjects();
            int moved = 0;
            if (selected) {
                for (auto obj : CCArrayExt<GameObject*>(selected)) {
                    ctx.ui->moveObject(obj, ccp(dx, dy));
                    obj->updateStartValues();
                    ++moved;
                }
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "movedCount", moved },
                { "dx", dx },
                { "dy", dy },
            }));
        }

        if (tool == "remove_objects" || tool == "delete_selected") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            bool confirm = args["confirm"].asBool().unwrapOr(false);
            if (!confirm) {
                return errResult(tool, "confirm_required", "Pass confirm: true to delete objects.");
            }
            if (args["deleteAll"].asBool().unwrapOr(false)) {
                int count = ctx.editor->m_objects ? static_cast<int>(ctx.editor->m_objects->count()) : 0;
                if (count > 0) ctx.ui->onDeleteAll(nullptr);
                return okResult(tool, matjson::makeObject({ { "deletedCount", count }, { "deleteAll", true } }));
            }
            auto targets = resolveTargets(ctx, args);
            int count = static_cast<int>(targets->count());
            if (count == 0) {
                return okResult(tool, matjson::makeObject({ { "deletedCount", 0 } }));
            }
            if (tool == "delete_selected" || !args.contains("uids")) {
                ctx.ui->onDeleteSelected(nullptr);
            } else {
                for (auto obj : CCArrayExt<GameObject*>(targets)) {
                    ctx.editor->removeObject(obj, false);
                }
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({ { "deletedCount", count } }));
        }

        if (tool == "select_objects") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            bool addToSelection = args["add"].asBool().unwrapOr(false);
            auto toSelect = CCArray::create();

            if (args["all"].asBool().unwrapOr(false) && ctx.editor->m_objects) {
                for (auto obj : CCArrayExt<GameObject*>(ctx.editor->m_objects)) toSelect->addObject(obj);
            } else if (args.contains("uids") && args["uids"].isArray()) {
                toSelect = findObjectsByUids(ctx.editor, args["uids"]);
            } else if (ctx.editor->m_objects) {
                std::unordered_set<int> filterObjIds;
                if (args.contains("objectIds") && args["objectIds"].isArray()) {
                    for (auto const& v : args["objectIds"].asArray().unwrap()) {
                        if (auto id = v.asInt()) filterObjIds.insert(static_cast<int>(id.unwrap()));
                    }
                }
                bool hasType = args.contains("objectType");
                int filterType = static_cast<int>(args["objectType"].asInt().unwrapOr(-1));
                bool hasLayer = args.contains("layer");
                int filterLayer = static_cast<int>(args["layer"].asInt().unwrapOr(0));
                bool hasGroup = args.contains("groupId");
                int filterGroup = static_cast<int>(args["groupId"].asInt().unwrapOr(0));
                bool hasRect = args.contains("rect") && args["rect"].isObject();
                float rMinX = 0, rMinY = 0, rMaxX = 0, rMaxY = 0;
                if (hasRect) {
                    auto const& r = args["rect"];
                    rMinX = static_cast<float>(r["minX"].asDouble().unwrapOr(-1e9));
                    rMinY = static_cast<float>(r["minY"].asDouble().unwrapOr(-1e9));
                    rMaxX = static_cast<float>(r["maxX"].asDouble().unwrapOr(1e9));
                    rMaxY = static_cast<float>(r["maxY"].asDouble().unwrapOr(1e9));
                }
                bool anyFilter = !filterObjIds.empty() || hasType || hasLayer || hasGroup || hasRect;
                if (!anyFilter) {
                    return errResult(tool, "missing_criteria", "Provide uids, all, objectIds, objectType, layer, groupId, or rect.");
                }
                for (auto obj : CCArrayExt<GameObject*>(ctx.editor->m_objects)) {
                    if (!filterObjIds.empty() && !filterObjIds.contains(obj->m_objectID)) continue;
                    if (hasType && static_cast<int>(obj->m_objectType) != filterType) continue;
                    if (hasLayer && obj->m_editorLayer != filterLayer && obj->m_editorLayer2 != filterLayer) continue;
                    if (hasGroup) {
                        auto gs = getGroupIds(obj);
                        if (std::find(gs.begin(), gs.end(), filterGroup) == gs.end()) continue;
                    }
                    if (hasRect) {
                        auto p = obj->getPosition();
                        if (p.x < rMinX || p.x > rMaxX || p.y < rMinY || p.y > rMaxY) continue;
                    }
                    toSelect->addObject(obj);
                }
            }

            if (!addToSelection) ctx.ui->deselectAll();
            if (toSelect->count() > 0) ctx.ui->selectObjects(toSelect, false);
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "matchedCount", static_cast<int>(toSelect->count()) },
                { "selectedCount", static_cast<int>(ctx.ui->getSelectedObjects() ? ctx.ui->getSelectedObjects()->count() : 0) },
            }));
        }

        if (tool == "deselect_all") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            ctx.ui->deselectAll();
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({ { "selectedCount", 0 } }));
        }

        if (tool == "copy_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            bool withColor = args["withColor"].asBool().unwrapOr(true);
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select objects or provide uids to copy.");
            }
            s_lastClipboard = ctx.ui->copyObjects(targets, withColor, true);
            GameManager::get()->m_editorClipboard = s_lastClipboard;
            return okResult(tool, matjson::makeObject({
                { "copiedCount", static_cast<int>(targets->count()) },
                { "withColor", withColor },
                { "clipboardLength", static_cast<int>(s_lastClipboard.size()) },
            }));
        }

        if (tool == "paste_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            std::string clip = s_lastClipboard.empty() ? GameManager::get()->m_editorClipboard : s_lastClipboard;
            if (clip.empty()) {
                return errResult(tool, "empty_clipboard", "Copy objects first before pasting.");
            }
            bool withColor = args["withColor"].asBool().unwrapOr(true);
            float offsetX = static_cast<float>(args["offsetX"].asDouble().unwrapOr(0.0));
            float offsetY = static_cast<float>(args["offsetY"].asDouble().unwrapOr(0.0));
            int repeat = std::clamp(static_cast<int>(args["repeat"].asInt().unwrapOr(1)), 1, 20);

            auto allPasted = matjson::Value::array();
            int totalCount = 0;
            for (int r = 1; r <= repeat; ++r) {
                auto pasted = ctx.ui->pasteObjects(clip, withColor, false);
                if (!pasted) continue;
                float dx = offsetX * static_cast<float>(r);
                float dy = offsetY * static_cast<float>(r);
                for (auto obj : CCArrayExt<GameObject*>(pasted)) {
                    if (dx != 0.f || dy != 0.f) {
                        ctx.ui->moveObject(obj, ccp(dx, dy));
                        obj->updateStartValues();
                    }
                    allPasted.push(serializeObject(obj, false));
                    ++totalCount;
                }
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "pastedCount", totalCount },
                { "repeat", repeat },
                { "offsetX", offsetX },
                { "offsetY", offsetY },
                { "objects", allPasted },
            }));
        }

        if (tool == "duplicate_selected") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto sel = ctx.ui->getSelectedObjects();
            if (!sel || sel->count() == 0) {
                return errResult(tool, "nothing_selected", "Select at least one object to duplicate.");
            }
            int before = sel->count();
            ctx.ui->onDuplicate(nullptr);
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({ { "duplicatedFromCount", before } }));
        }

        return matjson::Value();
    }
}
