#include "MapRenderStatistics.hpp"

#include <Runtime/StructuredArchive.hpp>

#include <utility>

namespace ludork::preview_host {

RuntimeData mapRenderStatistics(const MapRenderer::Statistics& statistics) {
    RuntimeData::Map result;
    const runtime::StructuredArchive::Writer writer(result, "Map statistics");
    writer.field("materialDrawCalls", statistics.materialDrawCalls);
    writer.field("reflectionPasses", statistics.reflectionPasses);
    writer.field("renderTextureAllocations",
                 statistics.renderTextureAllocations);
    writer.field("residentRenderTextures", statistics.residentRenderTextures);
    writer.field("occupancyTextureAllocations",
                 statistics.occupancyTextureAllocations);
    writer.field("occupancyBufferGrowths", statistics.occupancyBufferGrowths);
    writer.field("staticLightRedraws", statistics.staticLightRedraws);
    writer.field("dynamicLightingCacheBytes",
                 statistics.dynamicLightingCacheBytes);
    return RuntimeData(std::move(result));
}

}  // namespace ludork::preview_host
