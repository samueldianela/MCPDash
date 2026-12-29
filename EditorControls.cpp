#include "EditorInternal.hpp"

namespace mcpdash {
    namespace {
        int s_previousLayer = 0;
    }

    matjson::Value handleControlTools(std::string const& tool, matjson::Value const& args) {
        matjson::Value err;

        if (tool == "swipe_control") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            if (args.contains("enabled")) {
                bool want = args["enabled"].asBool().unwrapOr(ctx.ui->m_swipeEnabled);
                if (want != ctx.ui->m_swipeEnabled) {
                    ctx.ui->toggleSwipe(nullptr);
                }
            }
            bool swiped = false;
            if (args.contains("toX") && args.contains("toY")) {
                float tx = static_cast<float>(args["toX"].asDouble().unwrapOr(0.0));
                float ty = static_cast<float>(args["toY"].asDouble().unwrapOr(0.0));
                swiped = ctx.ui->swipeToPosition(ccp(tx, ty));
            }
            return okResult(tool, matjson::makeObject({
                { "swipeEnabled", ctx.ui->m_swipeEnabled },
                { "swipeActive", ctx.ui->m_swipeActive },
                { "swipedToPosition", swiped },
            }));
        }

        if (tool == "go_to_layer") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            int current = static_cast<int>(ctx.editor->m_currentLayer);
            std::string mode = args["mode"].asString().unwrapOr("inspect");

            if (mode == "inspect") {
                return okResult(tool, matjson::makeObject({
                    { "currentLayer", current },
                    { "previousLayer", s_previousLayer },
                    { "layerLocked", ctx.editor->isLayerLocked(current) },
                }));
            }

            if (mode == "base") {
                s_previousLayer = current;
                ctx.ui->onGoToBaseLayer(nullptr);
            } else if (mode == "free") {
                s_previousLayer = current;
                ctx.ui->onGoToFreeLayer(nullptr);
            } else if (mode == "previous") {
                int target = s_previousLayer;
                s_previousLayer = current;
                ctx.editor->m_currentLayer = static_cast<short>(target);
                if (ctx.ui->m_currentLayerLabel) {
                    ctx.ui->m_currentLayerLabel->setString(target == -1 ? "All" : std::to_string(target).c_str());
                }
            } else if (mode == "set" && args.contains("layer")) {
                int target = std::clamp(static_cast<int>(args["layer"].asInt().unwrapOr(0)), -1, 9999);
                s_previousLayer = current;
                ctx.editor->m_currentLayer = static_cast<short>(target);
                if (ctx.ui->m_currentLayerLabel) {
                    ctx.ui->m_currentLayerLabel->setString(target == -1 ? "All" : std::to_string(target).c_str());
                }
            } else {
                return errResult(tool, "invalid_mode", "mode must be inspect, set (with layer), base, free, or previous.");
            }

            int after = static_cast<int>(ctx.editor->m_currentLayer);
            return okResult(tool, matjson::makeObject({
                { "previousLayer", s_previousLayer },
                { "currentLayer", after },
                { "layerLocked", ctx.editor->isLayerLocked(after) },
            }));
        }

        if (tool == "set_zoom") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor || !ctx.editor->m_objectLayer) return err;
            std::string action = args["action"].asString().unwrapOr("get");
            if (action == "in") {
                ctx.ui->zoomGameLayer(true);
            } else if (action == "out") {
                ctx.ui->zoomGameLayer(false);
            } else if (action == "reset") {
                ctx.ui->updateZoom(1.f);
            } else if (action == "set") {
                float z = std::clamp(static_cast<float>(args["zoom"].asDouble().unwrapOr(1.0)), 0.1f, 4.0f);
                ctx.ui->updateZoom(z);
            } else if (action != "get") {
                return errResult(tool, "invalid_action", "action must be get, in, out, set, or reset.");
            }
            return okResult(tool, matjson::makeObject({
                { "zoom", ctx.editor->m_objectLayer->getScale() },
            }));
        }

        if (tool == "move_viewport") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor || !ctx.editor->m_objectLayer) return err;
            auto layer = ctx.editor->m_objectLayer;
            auto pos = layer->getPosition();
            if (args.contains("x") || args.contains("y")) {
                float scale = layer->getScale() > 0.f ? layer->getScale() : 1.f;
                auto win = CCDirector::get()->getWinSize();
                float targetX = args.contains("x") ? static_cast<float>(args["x"].asDouble().unwrapOr(0.0)) : (win.width * 0.5f - pos.x) / scale;
                float targetY = args.contains("y") ? static_cast<float>(args["y"].asDouble().unwrapOr(0.0)) : (win.height * 0.5f - pos.y) / scale;
                layer->setPosition(ccp(win.width * 0.5f - targetX * scale, win.height * 0.5f - targetY * scale));
                ctx.ui->constrainGameLayerPosition();
            } else if (args.contains("dx") || args.contains("dy")) {
                float dx = static_cast<float>(args["dx"].asDouble().unwrapOr(0.0));
                float dy = static_cast<float>(args["dy"].asDouble().unwrapOr(0.0));
                ctx.ui->moveGamelayer(ccp(-dx, -dy));
                ctx.ui->constrainGameLayerPosition();
            }
            auto finalPos = layer->getPosition();
            float scale = layer->getScale() > 0.f ? layer->getScale() : 1.f;
            auto win = CCDirector::get()->getWinSize();
            return okResult(tool, matjson::makeObject({
                { "layerX", finalPos.x },
                { "layerY", finalPos.y },
                { "centerX", (win.width * 0.5f - finalPos.x) / scale },
                { "centerY", (win.height * 0.5f - finalPos.y) / scale },
                { "visibleWidth", win.width / scale },
                { "visibleHeight", win.height / scale },
                { "zoom", scale },
            }));
        }

        if (tool == "playtest_control") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            std::string action = args["action"].asString().unwrapOr("status");
            if (action == "start") {
                if (ctx.editor->m_playbackMode == PlaybackMode::Not) ctx.ui->onPlaytest(nullptr);
            } else if (action == "stop") {
                if (ctx.editor->m_playbackMode != PlaybackMode::Not) ctx.ui->onStopPlaytest(nullptr);
            } else if (action == "pause") {
                if (ctx.editor->m_playbackMode == PlaybackMode::Playing) ctx.editor->onPausePlaytest();
            } else if (action != "status") {
                return errResult(tool, "invalid_action", "action must be status, start, stop, or pause.");
            }
            auto mode = ctx.editor->m_playbackMode;
            std::string modeStr = mode == PlaybackMode::Playing ? "playing" : (mode == PlaybackMode::Paused ? "paused" : "stopped");
            return okResult(tool, matjson::makeObject({
                { "playbackMode", modeStr },
                { "isPlaytesting", mode != PlaybackMode::Not },
            }));
        }

        if (tool == "pause_menu_control") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            std::string action = args["action"].asString().unwrapOr("status");
            auto pauseLayer = findPauseLayer();
            if (action == "open") {
                if (!pauseLayer) ctx.ui->onPause(nullptr);
                pauseLayer = findPauseLayer();
            } else if (action == "resume") {
                if (pauseLayer) pauseLayer->onResume(nullptr);
                pauseLayer = findPauseLayer();
            } else if (action != "status") {
                return errResult(tool, "invalid_action", "action must be status, open, or resume.");
            }
            return okResult(tool, matjson::makeObject({
                { "isPaused", pauseLayer != nullptr },
                { "availableOptions", matjson::Value::array() },
            }));
        }

        if (tool == "editor_settings") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            if (args.contains("showGrid")) {
                ctx.editor->toggleGrid(args["showGrid"].asBool().unwrapOr(ctx.editor->m_showGrid));
            }
            if (args.contains("hideGridOnPlay")) {
                ctx.editor->m_hideGridOnPlay = args["hideGridOnPlay"].asBool().unwrapOr(ctx.editor->m_hideGridOnPlay);
            }
            if (args.contains("layerLockingEnabled")) {
                ctx.editor->m_layerLockingEnabled = args["layerLockingEnabled"].asBool().unwrapOr(ctx.editor->m_layerLockingEnabled);
            }
            if (args.contains("lockActiveLayer") && args["lockActiveLayer"].asBool().unwrapOr(false)) {
                ctx.editor->toggleLockActiveLayer();
            }
            if (args.contains("unlockAllLayers") && args["unlockAllLayers"].asBool().unwrapOr(false)) {
                ctx.editor->unlockAllLayers();
            }
            if (args.contains("keepEditorLayer")) {
                ctx.editor->m_keepEditorLayer = args["keepEditorLayer"].asBool().unwrapOr(ctx.editor->m_keepEditorLayer);
            }
            if (args.contains("showGround")) {
                ctx.editor->m_showGround = args["showGround"].asBool().unwrapOr(ctx.editor->m_showGround);
            }
            if (args.contains("previewMode")) {
                ctx.editor->m_previewMode = args["previewMode"].asBool().unwrapOr(ctx.editor->m_previewMode);
            }
            if (args.contains("customGridEnabled")) {
                ctx.ui->setCustomGridEnabled(args["customGridEnabled"].asBool().unwrapOr(ctx.ui->m_customGridEnabled));
            }
            if (args.contains("customGridSize")) {
                float sz = std::clamp(static_cast<float>(args["customGridSize"].asDouble().unwrapOr(ctx.ui->m_customGridSize)), 1.f, 120.f);
                ctx.ui->setCustomGridNodeSize(sz);
                ctx.ui->updateGridNodeSize();
            }
            if (args.contains("showUI")) {
                ctx.ui->showUI(args["showUI"].asBool().unwrapOr(true));
            }
            if (args.contains("toggleObjectInfoLabel") && args["toggleObjectInfoLabel"].asBool().unwrapOr(false)) {
                ctx.ui->toggleObjectInfoLabel();
            }
            return okResult(tool, matjson::makeObject({
                { "showGrid", ctx.editor->m_showGrid },
                { "hideGridOnPlay", ctx.editor->m_hideGridOnPlay },
                { "layerLockingEnabled", ctx.editor->m_layerLockingEnabled },
                { "currentLayerLocked", ctx.editor->isLayerLocked(ctx.editor->m_currentLayer) },
                { "keepEditorLayer", ctx.editor->m_keepEditorLayer },
                { "showGround", ctx.editor->m_showGround },
                { "previewMode", ctx.editor->m_previewMode },
                { "gridSize", ctx.ui->m_gridSize },
                { "customGridEnabled", ctx.ui->m_customGridEnabled },
                { "customGridSize", ctx.ui->m_customGridSize },
                { "swipeEnabled", ctx.ui->m_swipeEnabled },
                { "freeMoveEnabled", ctx.ui->m_freeMoveEnabled },
            }));
        }

        if (tool == "undo_action") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            int before = ctx.editor->m_undoObjects ? static_cast<int>(ctx.editor->m_undoObjects->count()) : 0;
            if (before <= 0) {
                return errResult(tool, "nothing_to_undo", "Undo stack is empty.");
            }
            ctx.editor->undoLastAction();
            int afterUndo = ctx.editor->m_undoObjects ? static_cast<int>(ctx.editor->m_undoObjects->count()) : 0;
            int afterRedo = ctx.editor->m_redoObjects ? static_cast<int>(ctx.editor->m_redoObjects->count()) : 0;
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "undoRemaining", afterUndo },
                { "redoAvailable", afterRedo },
            }));
        }

        if (tool == "redo_action") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            int before = ctx.editor->m_redoObjects ? static_cast<int>(ctx.editor->m_redoObjects->count()) : 0;
            if (before <= 0) {
                return errResult(tool, "nothing_to_redo", "Redo stack is empty.");
            }
            ctx.editor->redoLastAction();
            int afterUndo = ctx.editor->m_undoObjects ? static_cast<int>(ctx.editor->m_undoObjects->count()) : 0;
            int afterRedo = ctx.editor->m_redoObjects ? static_cast<int>(ctx.editor->m_redoObjects->count()) : 0;
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "undoRemaining", afterUndo },
                { "redoAvailable", afterRedo },
            }));
        }

        return matjson::Value();
    }
}
