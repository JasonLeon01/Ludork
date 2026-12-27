#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include "PreviewHostSession.hpp"

#include "Protocol/PreviewProtocol.hpp"

#include <EngineState.hpp>
#include <Graphics/Materials/MaterialResource.hpp>
#include <Runtime/AssetStore.hpp>
#include <Runtime/RuntimeDataReader.hpp>
#include <Runtime/StructuredArchive.hpp>
#include <UI/UiControlAdapterRegistry.hpp>
#include <UI/UiResources.hpp>
#include <UI/UiVector4CurveResource.hpp>
#include <Utf8Path.hpp>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

namespace ludork::preview_host {

PreviewHostSession::PreviewHostSession(std::string_view adapterFingerprint,
                                       std::string_view registryHash)
    : adapterFingerprint_(adapterFingerprint), registryHash_(registryHash) {}

PreviewHostSession::~PreviewHostSession() noexcept {
    mapSession_.reset();
    materialSession_.reset();
    subtitleSession_.reset();
    particleSession_.reset();
    uiSession_.reset();
    clearUiVector4CurveResourceCache();
    clearUiControlAdapterResourceCache();
    uiResources().reset();
}

RuntimeData PreviewHostSession::handle(const RuntimeData& requestValue) {
    const RuntimeData::Map& request = ludork::runtime::value_reader::requireMap(
        requestValue, "Preview request");
    const runtime::StructuredArchive::Reader input(request, "Preview request");
    const auto type = input.required<std::string>("type");
    if (type == generated::editor::PreviewHandshake) {
        return handshake(request);
    }
    if (!accepted_) {
        throw std::runtime_error(
            "Preview protocol handshake has not completed");
    }
    if (type == generated::editor::PreviewCloseMap) {
        const runtime::StructuredArchive::Reader close(request,
                                                       "Close map request");
        const auto sessionId = close.required<std::string>("sessionId");
        const auto sceneKey = close.required<std::string>("sceneKey");
        mapSession_.close(sceneKey);
        return RuntimeData(object({
            {"type", RuntimeData(generated::editor::PreviewMapClosed)},
            {"sessionId", RuntimeData(sessionId)},
            {"sceneKey", RuntimeData(sceneKey)},
        }));
    }
    if (type == generated::editor::PreviewRenderMap) {
        engineState().setScale(1.0f);
        return mapSession_.render(request, frameFiles_);
    }
    const RuntimeData* materials =
        ludork::runtime::value_reader::findValue(request, "materials");
    const ludork::engine::materials::MaterialResource::Overrides
        materialDocuments(materials == nullptr || materials->isNil()
                              ? RuntimeData::Map{}
                              : ludork::runtime::value_reader::requireMap(
                                    *materials, "Preview request.materials"));
    const ludork::engine::materials::MaterialResource::ScopedOverrides
        materialScope(materialDocuments);
    if (type == generated::editor::PreviewDescribeMaterials) {
        return MaterialPreviewSession::describe();
    }
    if (type == generated::editor::PreviewRenderMaterial) {
        engineState().setScale(1.0f);
        return materialSession_.render(request, frameFiles_);
    }
    if (type == generated::editor::PreviewRender) {
        return uiSession_.render(request, frameFiles_);
    }
    if (type == generated::editor::PreviewHitTest) {
        return uiSession_.hitTest(request);
    }
    if (type == generated::editor::PreviewResolveReparent) {
        return uiSession_.resolveReparent(request);
    }
    if (type == generated::editor::PreviewRenderActorBatch) {
        engineState().setScale(1.0f);
        return actorRenderer_.render(request, frameFiles_);
    }
    if (type == generated::editor::PreviewRenderParticle) {
        engineState().setScale(1.0f);
        return particleSession_.render(request, frameFiles_);
    }
    if (type == generated::editor::PreviewRenderSubtitle) {
        return subtitleSession_.render(request, frameFiles_);
    }
    throw std::invalid_argument("Unknown preview request type: " + type);
}

RuntimeData PreviewHostSession::handshake(const RuntimeData::Map& request) {
    mapSession_.reset();
    materialSession_.reset();
    subtitleSession_.reset();
    particleSession_.reset();
    clearUiVector4CurveResourceCache();
    accepted_ = false;
    uiSession_.reset();
    const runtime::StructuredArchive::Reader input(request, "Handshake");
    const auto requestedProtocol =
        input.required<std::int64_t>("protocolVersion");
    const auto requestedFingerprint =
        input.required<std::string>("adapterFingerprint");
    const bool accepted =
        requestedProtocol == generated::editor::PreviewVersion &&
        requestedFingerprint == adapterFingerprint_ &&
        input.required<std::string>("registryHash") == registryHash_;
    std::string message;
    if (!accepted) {
        message =
            "PreviewHost protocol, adapter fingerprint or registry hash is "
            "incompatible.";
    } else {
        const auto projectPath = input.required<std::string>("projectPath");
        const std::filesystem::path project = std::filesystem::weakly_canonical(
            ludork::standard::pathFromUtf8(projectPath));
        if (!std::filesystem::is_directory(project)) {
            throw std::invalid_argument(
                "Handshake projectPath is not a directory");
        }
        std::filesystem::current_path(project);
        ludork::runtime::assetStore().configure(project);
        ludork::engine::materials::MaterialResource::clearCache();
        engineState().setScale(1.0f);
        actorRenderer_.reset(project);
        accepted_ = true;
    }
    RuntimeData::Array capabilities;
    capabilities.emplace_back(RuntimeData("ui"));
    capabilities.emplace_back(RuntimeData("actor"));
    capabilities.emplace_back(RuntimeData("particle"));
    capabilities.emplace_back(RuntimeData("subtitle"));
    capabilities.emplace_back(RuntimeData("map"));
    capabilities.emplace_back(RuntimeData("material"));
    capabilities.emplace_back(RuntimeData("materialSnapshots"));
    capabilities.emplace_back(RuntimeData("mapActorChanges"));
    capabilities.emplace_back(RuntimeData("mapEmitters"));
    capabilities.emplace_back(RuntimeData("instancedSprites"));
    capabilities.emplace_back(RuntimeData("mapMaterialSnapshots"));
    capabilities.emplace_back(RuntimeData("persistentFrames"));
    return RuntimeData(object({
        {"type", RuntimeData(generated::editor::PreviewHandshake)},
        {"accepted", RuntimeData(accepted)},
        {"protocolVersion", RuntimeData(generated::editor::PreviewVersion)},
        {"adapterFingerprint", RuntimeData(adapterFingerprint_)},
        {"registryHash", RuntimeData(registryHash_)},
        {"capabilities", RuntimeData(std::move(capabilities))},
        {"ffmpeg", RuntimeData(LUDORK_HAS_FFMPEG != 0)},
        {"message", RuntimeData(std::move(message))},
    }));
}

}  // namespace ludork::preview_host
