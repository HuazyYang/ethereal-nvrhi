/*
* Copyright (c) 2014-2021, NVIDIA CORPORATION. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a
* copy of this software and associated documentation files (the "Software"),
* to deal in the Software without restriction, including without limitation
* the rights to use, copy, modify, merge, publish, distribute, sublicense,
* and/or sell copies of the Software, and to permit persons to whom the
* Software is furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
* THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
* DEALINGS IN THE SOFTWARE.
*/

#include "vulkan-backend.h"
#include <unordered_map>
#include <sstream>

#include <nvrhi/common/misc.h>
#include "../common/backend-factories.h"

// The Vulkan-Hpp default dispatcher of the program (or of nvrhi.dll in a shared build). NVRHI owns it (ADR 0014): the
// Vulkan graphics factory initializes it, and applications that link NVRHI statically use this one instead of
// defining their own.
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace nvrhi::vulkan
{
    FRESULT CreateDevice(const DeviceDesc& desc, const NativeDeviceOwnership* ownership, IDevice** ppDevice) noexcept
    {
        *ppDevice = nullptr;

        try
        {
            // A wrapped device may come from an instance that the factory did not create: initialize the dispatcher
            // for it. The library stays loaded by the caller (or the factory) while the device lives.
            const std::string vulkanLibraryName(desc.vulkanLibraryName.c_str(), desc.vulkanLibraryName.size());
#if VK_HEADER_VERSION >= 301
            vk::detail::DynamicLoader dl(vulkanLibraryName);
#else
            vk::DynamicLoader dl(vulkanLibraryName);
#endif
            const PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr =   // NOLINT(misc-misplaced-const)
                dl.getProcAddress<PFN_vkGetInstanceProcAddr>("vkGetInstanceProcAddr");
            // Two calls: Vulkan-Hpp 1.4.363 no longer defaults the device proc address of the four-argument init.
            VULKAN_HPP_DEFAULT_DISPATCHER.init(desc.instance, vkGetInstanceProcAddr);
            VULKAN_HPP_DEFAULT_DISPATCHER.init(vk::Device(desc.device));

            *ppDevice = MAKE_RC_OBJ(Device, desc, ownership);
        }
        catch (const std::bad_alloc&)
        {
            return FE_OUT_OF_MEMORY;
        }
        catch (...)
        {
            // vk::DynamicLoader throws std::runtime_error when the Vulkan library cannot be loaded
            return FE_GENERIC_ERROR;
        }
        return *ppDevice ? FS_OK : FE_GENERIC_ERROR;
    }
        
    Device::Device(const DeviceDesc& desc, const NativeDeviceOwnership* ownership)
        : m_Context(desc.instance, desc.physicalDevice, desc.device, reinterpret_cast<vk::AllocationCallbacks*>(desc.allocationCallbacks))
        , m_Allocator(m_Context)
        , m_TimerQueryAllocator(desc.maxTimerQueries, true)
    {
        if (ownership)
        {
            m_OwnedNativeDevice.owner = ownership->owner;
            if (ownership->ownsDevice)
                m_OwnedNativeDevice.device = desc.device;
            m_PresentQueue = ownership->presentQueue;
            m_PresentQueueFamily = ownership->presentQueueFamily;
        }

        for (size_t i = 0; i < desc.numDeviceExtensions; i++)
            m_EnabledExtensionNames.emplace_back(desc.deviceExtensions[i]);

        // The queues share the device's reference count (ADR 0016).
        IObject* const owner = static_cast<nvrhi::IDevice*>(this);
        if (desc.graphicsQueue)
        {
            m_Queues[uint32_t(CommandQueue::Graphics)] = MonoPtr<Queue, DelegatingObjectDeleter>(MAKE_RC_DELEGATING(Queue, owner,
                m_Context, CommandQueue::Graphics, desc.graphicsQueue, uint32_t(desc.graphicsQueueIndex)));
        }

        if (desc.computeQueue)
        {
            m_Queues[uint32_t(CommandQueue::Compute)] = MonoPtr<Queue, DelegatingObjectDeleter>(MAKE_RC_DELEGATING(Queue, owner,
                m_Context, CommandQueue::Compute, desc.computeQueue, uint32_t(desc.computeQueueIndex)));
        }

        if (desc.transferQueue)
        {
            m_Queues[uint32_t(CommandQueue::Copy)] = MonoPtr<Queue, DelegatingObjectDeleter>(MAKE_RC_DELEGATING(Queue, owner,
                m_Context, CommandQueue::Copy, desc.transferQueue, uint32_t(desc.transferQueueIndex)));
        }

        // maps Vulkan extension strings into the corresponding boolean flags in Device
        const std::unordered_map<std::string, bool*> extensionStringMap = {
            { VK_EXT_CONSERVATIVE_RASTERIZATION_EXTENSION_NAME, &m_Context.extensions.EXT_conservative_rasterization},
            { VK_EXT_DEBUG_MARKER_EXTENSION_NAME, &m_Context.extensions.EXT_debug_marker },
            { VK_EXT_DEBUG_REPORT_EXTENSION_NAME, &m_Context.extensions.EXT_debug_report },
            { VK_EXT_DEBUG_UTILS_EXTENSION_NAME, &m_Context.extensions.EXT_debug_utils },
            { VK_EXT_OPACITY_MICROMAP_EXTENSION_NAME, &m_Context.extensions.EXT_opacity_micromap },
            { VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, &m_Context.extensions.KHR_acceleration_structure },
            { VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME, &m_Context.extensions.buffer_device_address },
            { VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME, &m_Context.extensions.KHR_fragment_shading_rate },
            { VK_KHR_RAY_QUERY_EXTENSION_NAME,&m_Context.extensions.KHR_ray_query },
            { VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME, &m_Context.extensions.KHR_ray_tracing_pipeline },
            { VK_KHR_RAY_TRACING_POSITION_FETCH_EXTENSION_NAME, &m_Context.extensions.KHR_ray_tracing_position_fetch },
            { VK_EXT_MESH_SHADER_EXTENSION_NAME, &m_Context.extensions.EXT_mesh_shader },
            { VK_NV_RAY_TRACING_INVOCATION_REORDER_EXTENSION_NAME, &m_Context.extensions.NV_ray_tracing_invocation_reorder },
            { VK_NV_CLUSTER_ACCELERATION_STRUCTURE_EXTENSION_NAME, &m_Context.extensions.NV_cluster_acceleration_structure },
            { VK_EXT_MUTABLE_DESCRIPTOR_TYPE_EXTENSION_NAME, &m_Context.extensions.EXT_mutable_descriptor_type },
            { VK_NV_COOPERATIVE_VECTOR_EXTENSION_NAME, &m_Context.extensions.NV_cooperative_vector },
            { VK_NV_RAY_TRACING_LINEAR_SWEPT_SPHERES_EXTENSION_NAME, &m_Context.extensions.NV_ray_tracing_linear_swept_spheres },
            { VK_EXT_DEPTH_CLIP_ENABLE_EXTENSION_NAME, &m_Context.extensions.EXT_depth_clip_enable },
            // This section must be last for trailing commas.
#if NVRHI_WITH_AFTERMATH
            { VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME, &m_Context.extensions.NV_device_diagnostic_checkpoints },
            { VK_NV_DEVICE_DIAGNOSTICS_CONFIG_EXTENSION_NAME, &m_Context.extensions.NV_device_diagnostics_config }
#endif
        };

        // parse the extension/layer lists and figure out which extensions are enabled
        for(size_t i = 0; i < desc.numInstanceExtensions; i++)
        {
            auto ext = extensionStringMap.find(desc.instanceExtensions[i]);
            if (ext != extensionStringMap.end())
            {
                *(ext->second) = true;
            }
        }
        
        for(size_t i = 0; i < desc.numDeviceExtensions; i++)
        {
            auto ext = extensionStringMap.find(desc.deviceExtensions[i]);
            if (ext != extensionStringMap.end())
            {
                *(ext->second) = true;
            }
        }

        // The Vulkan 1.2 way of enabling bufferDeviceAddress
        if (desc.bufferDeviceAddressSupported)
            m_Context.extensions.buffer_device_address = true;

        m_Context.descriptorBindingUniformBufferUpdateAfterBind = desc.descriptorBindingUniformBufferUpdateAfterBind;
        m_Context.separateDepthStencilLayouts = desc.separateDepthStencilLayoutsSupported;

        void* pNext = nullptr;
        vk::PhysicalDeviceAccelerationStructurePropertiesKHR accelStructProperties;
        vk::PhysicalDeviceRayTracingPipelinePropertiesKHR rayTracingPipelineProperties;
        vk::PhysicalDeviceConservativeRasterizationPropertiesEXT conservativeRasterizationProperties;
        vk::PhysicalDeviceFragmentShadingRatePropertiesKHR shadingRateProperties;
        vk::PhysicalDeviceOpacityMicromapPropertiesEXT opacityMicromapProperties;
        vk::PhysicalDeviceRayTracingInvocationReorderPropertiesNV nvRayTracingInvocationReorderProperties;
        vk::PhysicalDeviceClusterAccelerationStructurePropertiesNV nvClusterAccelerationStructureProperties;
        vk::PhysicalDeviceCooperativeVectorPropertiesNV nvCoopVecProperties;
        vk::PhysicalDeviceSubgroupProperties subgroupProperties;
        
        vk::PhysicalDeviceProperties2 deviceProperties2;

        // Subgroup properties are provided by core Vulkan 1.1
        subgroupProperties.pNext = pNext;
        pNext = &subgroupProperties;

        if (m_Context.extensions.KHR_acceleration_structure)
        {
            accelStructProperties.pNext = pNext;
            pNext = &accelStructProperties;
        }

        if (m_Context.extensions.KHR_ray_tracing_pipeline)
        {
            rayTracingPipelineProperties.pNext = pNext;
            pNext = &rayTracingPipelineProperties;
        }

        if (m_Context.extensions.KHR_fragment_shading_rate)
        {
            shadingRateProperties.pNext = pNext;
            pNext = &shadingRateProperties;
        }

        if (m_Context.extensions.EXT_conservative_rasterization)
        {
            conservativeRasterizationProperties.pNext = pNext;
            pNext = &conservativeRasterizationProperties;
        }

        if (m_Context.extensions.EXT_opacity_micromap)
        {
            opacityMicromapProperties.pNext = pNext;
            pNext = &opacityMicromapProperties;
        }

        if (m_Context.extensions.NV_ray_tracing_invocation_reorder)
        {
            nvRayTracingInvocationReorderProperties.pNext = pNext;
            pNext = &nvRayTracingInvocationReorderProperties;
        }

        if (m_Context.extensions.NV_cluster_acceleration_structure)
        {
            nvClusterAccelerationStructureProperties.pNext = pNext;
            pNext = &nvClusterAccelerationStructureProperties;
        }

        if (m_Context.extensions.NV_cooperative_vector)
        {
            nvCoopVecProperties.pNext = pNext;
            pNext = &nvCoopVecProperties;
        }

        deviceProperties2.pNext = pNext;

        m_Context.physicalDevice.getProperties2(&deviceProperties2);

        m_Context.physicalDeviceProperties = deviceProperties2.properties;
        m_Context.accelStructProperties = accelStructProperties;
        m_Context.rayTracingPipelineProperties = rayTracingPipelineProperties;
        m_Context.conservativeRasterizationProperties = conservativeRasterizationProperties;
        m_Context.shadingRateProperties = shadingRateProperties;
        m_Context.opacityMicromapProperties = opacityMicromapProperties;
        m_Context.nvRayTracingInvocationReorderProperties = nvRayTracingInvocationReorderProperties;
        m_Context.subgroupProperties = subgroupProperties;
        m_Context.nvClusterAccelerationStructureProperties = nvClusterAccelerationStructureProperties;
        m_Context.coopVecProperties = nvCoopVecProperties;
        m_Context.messageCallback = desc.errorCB;
        m_Context.logBufferLifetime = desc.logBufferLifetime;

        if (m_Context.extensions.KHR_fragment_shading_rate)
        {
            vk::PhysicalDeviceFeatures2 deviceFeatures2;
            deviceFeatures2.setPNext(&m_Context.shadingRateFeatures);
            m_Context.physicalDevice.getFeatures2(&deviceFeatures2);
        }

        if (m_Context.extensions.NV_cooperative_vector)
        {
            vk::PhysicalDeviceFeatures2 deviceFeatures2;
            deviceFeatures2.setPNext(&m_Context.coopVecFeatures);
            m_Context.physicalDevice.getFeatures2(&deviceFeatures2);
        }

        if (m_Context.extensions.NV_ray_tracing_linear_swept_spheres)
        {
            vk::PhysicalDeviceFeatures2 deviceFeatures2;
            deviceFeatures2.setPNext(&m_Context.linearSweptSpheresFeatures);
            m_Context.physicalDevice.getFeatures2(&deviceFeatures2);
        }
#ifdef NVRHI_WITH_RTXMU
        if (m_Context.extensions.KHR_acceleration_structure)
        {
            m_Context.rtxMemUtil = MakeMono<rtxmu::VkAccelStructManager>(desc.instance, desc.device, desc.physicalDevice);

            // Initialize suballocator blocks to 8 MB
            m_Context.rtxMemUtil->Initialize(8388608);

            m_Context.rtxMuResources = MakeMono<RtxMuResources>();
        }

        if (m_Context.extensions.EXT_opacity_micromap)
        {
            m_Context.warning("Opacity micro-maps are not currently supported by RTXMU.");
        }
#endif
        auto pipelineInfo = vk::PipelineCacheCreateInfo();
        vk::Result res = m_Context.device.createPipelineCache(&pipelineInfo,
            m_Context.allocationCallbacks,
            &m_Context.pipelineCache);

        if (res != vk::Result::eSuccess)
        {
            m_Context.error("Failed to create the pipeline cache");
        }

        // Create an empty Vk::DescriptorSetLayout
        auto descriptorSetLayoutInfo = vk::DescriptorSetLayoutCreateInfo()
            .setBindingCount(0)
            .setPBindings(nullptr);
        res = m_Context.device.createDescriptorSetLayout(&descriptorSetLayoutInfo,
            m_Context.allocationCallbacks,
            &m_Context.emptyDescriptorSetLayout);

        if (res != vk::Result::eSuccess)
        {
            m_Context.error("Failed to create an empty descriptor set layout");
        }

#if NVRHI_WITH_AFTERMATH
        m_AftermathEnabled = desc.aftermathEnabled;
#endif
    }

    Device::~Device()
    {
        if (m_TimerQueryPool)
        {
            m_Context.device.destroyQueryPool(m_TimerQueryPool);
            m_TimerQueryPool = vk::QueryPool();
        }

        if (m_Context.pipelineCache)
        {
            m_Context.device.destroyPipelineCache(m_Context.pipelineCache);
            m_Context.pipelineCache = vk::PipelineCache();
        }

        if (m_Context.emptyDescriptorSetLayout)
        {
            m_Context.device.destroyDescriptorSetLayout(m_Context.emptyDescriptorSetLayout);
            m_Context.emptyDescriptorSetLayout = vk::DescriptorSetLayout();
        }
    }

    bool Device::isDeviceExtensionEnabled(const char* name) const
    {
        for (const std::string& extension : m_EnabledExtensionNames)
        {
            if (extension == name)
                return true;
        }
        return false;
    }

    uint32_t Device::getEnabledExtensions(const char** names, uint32_t capacity) noexcept
    {
        const uint32_t count = uint32_t(m_EnabledExtensionNames.size());
        if (names)
        {
            for (uint32_t i = 0; i < count && i < capacity; i++)
                names[i] = m_EnabledExtensionNames[i].c_str();
        }
        return count;
    }

    NativeObject Device::getNativeObject(ObjectType objectType) noexcept
    {
        switch (objectType)
        {
        case ObjectTypes::VK_Device:
            return NativeObject(m_Context.device);
        case ObjectTypes::VK_PhysicalDevice:
            return NativeObject(m_Context.physicalDevice);
        case ObjectTypes::VK_Instance:
            return NativeObject(m_Context.instance);
        case ObjectTypes::Nvrhi_VK_Device:
            return NativeObject(static_cast<nvrhi::vulkan::IDevice*>(this));
        default:
            return nullptr;
        }
    }

    GraphicsAPI Device::getGraphicsAPI() noexcept
    {
        return GraphicsAPI::VULKAN;
    }

    bool Device::waitForIdle() noexcept
    {
        // The public method is noexcept and reports failure through bool.
        return VULKAN_HPP_DEFAULT_DISPATCHER.vkDeviceWaitIdle(VkDevice(m_Context.device)) == VK_SUCCESS;
    }

    CommandListLifetimeTrackerHandle Device::createCommandListLifetimeTracker(CommandQueue executionQueue)
    {
        Queue* const queue = getQueue(executionQueue);
        if (!queue)
            return nullptr;

        return TakeOver(MAKE_RC_OBJ(CommandListLifetimeTracker, m_Context, queue));
    }

    void Device::runGarbageCollection() noexcept
    {
        for (auto& m_Queue : m_Queues)
        {
            if (m_Queue)
            {
                m_Queue->runGarbageCollection();
            }
        }
    }

    bool Device::queryFeatureSupport(Feature feature, void* pInfo, size_t infoSize) noexcept
    {
        switch (feature)  // NOLINT(clang-diagnostic-switch-enum)
        {
        case Feature::DeferredCommandLists:
            return true;
        case Feature::SplitBarriers:            // events
        case Feature::AliasingBarriers:         // memory barriers
        case Feature::QueueOwnershipTransfer:   // queue-family release and acquire
            return true;
        case Feature::RayTracingAccelStruct:
            return m_Context.extensions.KHR_acceleration_structure;
        case Feature::RayTracingPipeline:
            return m_Context.extensions.KHR_ray_tracing_pipeline;
        case Feature::RayTracingOpacityMicromap:
#ifdef NVRHI_WITH_RTXMU
            return false; // RTXMU does not support OMMs
#else
            return m_Context.extensions.EXT_opacity_micromap;
#endif
        case Feature::RayQuery:
            return m_Context.extensions.KHR_ray_query;
        case Feature::ShaderExecutionReordering:
        {
            if (m_Context.extensions.NV_ray_tracing_invocation_reorder)
            {
                return vk::RayTracingInvocationReorderModeNV::eReorder == m_Context.nvRayTracingInvocationReorderProperties.rayTracingInvocationReorderReorderingHint;
            }
            return false;
        }
        case Feature::RayTracingClusters:
            return m_Context.extensions.NV_cluster_acceleration_structure;
        case Feature::RayTracingPositionFetch:
            return m_Context.extensions.KHR_ray_tracing_position_fetch;
        case Feature::ShaderSpecializations:
            return true;
        case Feature::Meshlets:
            return m_Context.extensions.EXT_mesh_shader;
        case Feature::VariableRateShading:
            if (pInfo)
            {
                if (infoSize == sizeof(VariableRateShadingFeatureInfo))
                {
                    auto* pVrsInfo = reinterpret_cast<VariableRateShadingFeatureInfo*>(pInfo);
                    const auto& tileExtent = m_Context.shadingRateProperties.minFragmentShadingRateAttachmentTexelSize;
                    pVrsInfo->shadingRateImageTileSize = std::max(tileExtent.width, tileExtent.height);
                }
                else
                    utils::NotSupported();
            }
            return m_Context.extensions.KHR_fragment_shading_rate && m_Context.shadingRateFeatures.attachmentFragmentShadingRate;
        case Feature::ConservativeRasterization:
            return m_Context.extensions.EXT_conservative_rasterization;
        case Feature::VirtualResources:
            return true;
        case Feature::MixedResourceHeaps:
            return true;   // a heap is a memory allocation; memoryTypeBits decide what fits
        case Feature::ComputeQueue:
            return (m_Queues[uint32_t(CommandQueue::Compute)] != nullptr);
        case Feature::CopyQueue:
            return (m_Queues[uint32_t(CommandQueue::Copy)] != nullptr);
        case Feature::ConstantBufferRanges:
            return true;
        case Feature::WaveLaneCountMinMax:
            if (m_Context.subgroupProperties.subgroupSize == 0)
                return false;
            if (pInfo)
            {
                if (infoSize == sizeof(WaveLaneCountMinMaxFeatureInfo))
                {
                    auto* pWaveLaneCountMinMaxInfo = reinterpret_cast<WaveLaneCountMinMaxFeatureInfo*>(pInfo);
                    // Only one subgroup/wave size is supported on Vulkan
                    pWaveLaneCountMinMaxInfo->minWaveLaneCount = m_Context.subgroupProperties.subgroupSize;
                    pWaveLaneCountMinMaxInfo->maxWaveLaneCount = m_Context.subgroupProperties.subgroupSize;
                }
                else
                    utils::NotSupported();
            }
            return true;
        case Feature::HeapDirectlyIndexed:
            return m_Context.extensions.EXT_mutable_descriptor_type;
        case Feature::CooperativeVectorInferencing:
            return m_Context.extensions.NV_cooperative_vector && m_Context.coopVecFeatures.cooperativeVector;
        case Feature::CooperativeVectorTraining:
            return m_Context.extensions.NV_cooperative_vector && m_Context.coopVecFeatures.cooperativeVectorTraining;
        case Feature::Spheres:
            return m_Context.extensions.NV_ray_tracing_linear_swept_spheres && m_Context.linearSweptSpheresFeatures.spheres;
        case Feature::LinearSweptSpheres:
            return m_Context.extensions.NV_ray_tracing_linear_swept_spheres && m_Context.linearSweptSpheresFeatures.linearSweptSpheres;
        default:
            return false;
        }
    }

    FormatSupport Device::queryFormatSupport(Format format) noexcept
    {
        VkFormat vulkanFormat = convertFormat(format);

        if (vulkanFormat == VK_FORMAT_UNDEFINED)
            return FormatSupport::None;

        vk::FormatProperties props;
        m_Context.physicalDevice.getFormatProperties(vk::Format(vulkanFormat), &props);

        FormatSupport result = FormatSupport::None;

        if (props.bufferFeatures)
            result = result | FormatSupport::Buffer;

        if (format == Format::R32_UINT || format == Format::R16_UINT) {
            // There is no explicit bit in vk::FormatFeatureFlags for index buffers
            result = result | FormatSupport::IndexBuffer;
        }
        
        if (props.bufferFeatures & vk::FormatFeatureFlagBits::eVertexBuffer)
            result = result | FormatSupport::VertexBuffer;

        if (props.optimalTilingFeatures)
            result = result | FormatSupport::Texture;

        if (props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eDepthStencilAttachment)
            result = result | FormatSupport::DepthStencil;

        if (props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eColorAttachment)
            result = result | FormatSupport::RenderTarget;

        if (props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eColorAttachmentBlend)
            result = result | FormatSupport::Blendable;

        if ((props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eSampledImage) ||
            (props.bufferFeatures & vk::FormatFeatureFlagBits::eUniformTexelBuffer))
        {
            result = result | FormatSupport::ShaderLoad;
        }

        if (props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eSampledImageFilterLinear)
            result = result | FormatSupport::ShaderSample;

        if ((props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eStorageImage) ||
            (props.bufferFeatures & vk::FormatFeatureFlagBits::eStorageTexelBuffer))
        {
            result = result | FormatSupport::ShaderUavLoad;
            result = result | FormatSupport::ShaderUavStore;
        }

        if ((props.optimalTilingFeatures & vk::FormatFeatureFlagBits::eStorageImageAtomic) ||
            (props.bufferFeatures & vk::FormatFeatureFlagBits::eStorageTexelBufferAtomic))
        {
            result = result | FormatSupport::ShaderAtomic;
        }

        return result;
    }

    void Device::getCoopVecMatMulProperties() const
    {
        if (m_CoopVecMatMulPropertiesPopulated)
            return;
        m_CoopVecMatMulPropertiesPopulated = true;

        if (!m_Context.extensions.NV_cooperative_vector || !m_Context.coopVecFeatures.cooperativeVector)
            return;

        uint32_t propertyCount = 0;
        if (m_Context.physicalDevice.getCooperativeVectorPropertiesNV(
                &propertyCount, nullptr) != vk::Result::eSuccess || propertyCount == 0)
            return;

        m_CoopVecMatMulProperties.resize(propertyCount);
        if (m_Context.physicalDevice.getCooperativeVectorPropertiesNV(
                &propertyCount, m_CoopVecMatMulProperties.data()) != vk::Result::eSuccess)
            m_CoopVecMatMulProperties.clear();
    }

    // Deprecated aggregate query. Prefer the per-format CoopVec queries on IDevice.
    coopvec::DeviceFeatures Device::queryCoopVecFeatures()
    {
        coopvec::DeviceFeatures result;

        if (!m_Context.extensions.NV_cooperative_vector || !m_Context.coopVecFeatures.cooperativeVector)
            return result;

        getCoopVecMatMulProperties();

        result.matMulFormats.reserve(m_CoopVecMatMulProperties.size());
        for (const vk::CooperativeVectorPropertiesNV& prop : m_CoopVecMatMulProperties)
        {
            coopvec::MatMulFormatCombo& combo = result.matMulFormats.emplace_back();
            combo.inputType = convertCoopVecDataType(prop.inputType);
            combo.inputInterpretation = convertCoopVecDataType(prop.inputInterpretation);
            combo.matrixInterpretation = convertCoopVecDataType(prop.matrixInterpretation);
            combo.biasInterpretation = convertCoopVecDataType(prop.biasInterpretation);
            combo.outputType = convertCoopVecDataType(prop.resultType);
            combo.transposeSupported = !!prop.transpose;
        }

        result.trainingFloat16 = queryCoopVecTrainingFormatSupport(coopvec::DataType::Float16).bufferTrainingSupported;
        result.trainingFloat32 = queryCoopVecTrainingFormatSupport(coopvec::DataType::Float32).bufferTrainingSupported;

        return result;
    }

    // Matches the requested type combination against the cached CoopVec property list.
    coopvec::MatMulFormatSupport Device::queryCoopVecMatMulFormatSupport(const coopvec::MatMulFormatCombo& combination)
    {
        coopvec::MatMulFormatSupport result{};
        if (!m_Context.extensions.NV_cooperative_vector || !m_Context.coopVecFeatures.cooperativeVector)
            return result;

        getCoopVecMatMulProperties();

        const vk::ComponentTypeKHR inputType = convertCoopVecDataType(combination.inputType);
        const vk::ComponentTypeKHR inputInterpretation = convertCoopVecDataType(combination.inputInterpretation);
        const vk::ComponentTypeKHR matrixInterpretation = convertCoopVecDataType(combination.matrixInterpretation);
        const vk::ComponentTypeKHR biasInterpretation = convertCoopVecDataType(combination.biasInterpretation);
        const vk::ComponentTypeKHR resultType = convertCoopVecDataType(combination.outputType);

        for (const vk::CooperativeVectorPropertiesNV& prop : m_CoopVecMatMulProperties)
        {
            if (prop.inputType == inputType &&
                prop.inputInterpretation == inputInterpretation &&
                prop.matrixInterpretation == matrixInterpretation &&
                prop.biasInterpretation == biasInterpretation &&
                prop.resultType == resultType)
            {
                result.supported = true;
                result.transposeSupported = prop.transpose != VK_FALSE;
                return result;
            }
        }

        return result;
    }

    // Vulkan reports one training accumulation flag per precision.
    // It does not distinguish buffer and group-shared accumulate-store support.
    coopvec::TrainingFormatSupport Device::queryCoopVecTrainingFormatSupport(coopvec::DataType componentType)
    {
        coopvec::TrainingFormatSupport result{};

        if (!m_Context.extensions.NV_cooperative_vector || !m_Context.coopVecFeatures.cooperativeVectorTraining)
            return result;

        const auto& props = m_Context.coopVecProperties;

        vk::Bool32 vkTrainingAccumulationSupported = vk::False;
        if (componentType == coopvec::DataType::Float16)
            vkTrainingAccumulationSupported = props.cooperativeVectorTrainingFloat16Accumulation;
        else if (componentType == coopvec::DataType::Float32)
            vkTrainingAccumulationSupported = props.cooperativeVectorTrainingFloat32Accumulation;
        else
            return result;

        const bool trainingAccumulationSupported = (vkTrainingAccumulationSupported != vk::False);

        // Mirror the aggregate Vulkan flag into the buffer-training details.
        result.threadOuterProductSupported = trainingAccumulationSupported;
        result.bufferAccumulateStoreSupported = trainingAccumulationSupported;
        result.bufferTrainingSupported = result.threadOuterProductSupported && result.bufferAccumulateStoreSupported;

        return result;
    }

    size_t Device::getCoopVecMatrixSize(coopvec::DataType type, coopvec::MatrixLayout layout, int rows, int columns) noexcept
    {
        if (!m_Context.extensions.NV_cooperative_vector || !m_Context.coopVecFeatures.cooperativeVector)
            return 0;

        size_t dstSize = 0;
        size_t dataTypeSize = coopvec::getDataTypeSize(type);
        vk::ConvertCooperativeVectorMatrixInfoNV convertInfo = {};
        convertInfo.sType = vk::StructureType::eConvertCooperativeVectorMatrixInfoNV;
        convertInfo.srcSize = dataTypeSize * rows * columns;
        convertInfo.srcData.hostAddress = nullptr;
        convertInfo.pDstSize = &dstSize;
        convertInfo.dstData.hostAddress = nullptr;
        convertInfo.srcComponentType = vk::ComponentTypeKHR(convertCoopVecDataType(type));
        convertInfo.dstComponentType = convertInfo.srcComponentType;
        convertInfo.numRows = rows;
        convertInfo.numColumns = columns;
        convertInfo.srcLayout = vk::CooperativeVectorMatrixLayoutNV::eRowMajor;
        convertInfo.srcStride = dataTypeSize * columns;
        convertInfo.dstLayout = convertCoopVecMatrixLayout(layout);
        convertInfo.dstStride = coopvec::getOptimalMatrixStride(type, layout, rows, columns);

        if (m_Context.device.convertCooperativeVectorMatrixNV(&convertInfo) == vk::Result::eSuccess)
            return dstSize;

        return 0;
    }

    NativeObject Device::getNativeQueue(ObjectType objectType, CommandQueue queue) noexcept
    {
        if (objectType != ObjectTypes::VK_Queue)
            return nullptr;

        if (queue >= CommandQueue::Count)
            return nullptr;

        return NativeObject(m_Queues[uint32_t(queue)]->getVkQueue());
    }

    uint32_t Device::getCommandQueueCount(CommandQueue type) noexcept
    {
        return type < CommandQueue::Count && m_Queues[uint32_t(type)] ? 1u : 0u;
    }

    FRESULT Device::getCommandQueue(CommandQueue type, uint32_t index, ICommandQueue** ppQueue) noexcept
    {
        if (!ppQueue)
            return FE_INVALID_ARGS;
        *ppQueue = nullptr;
        if (index >= getCommandQueueCount(type))
            return FE_INVALID_ARGS;
        *ppQueue = m_Queues[uint32_t(type)].Get();
        (*ppQueue)->AddRef();
        return FS_OK;
    }

    CommandListHandle Device::createCommandList(const CommandListParameters& params)
    {
        if (!m_Queues[uint32_t(params.queueType)])
            return nullptr;
        // A pinned queue (ADR 0016) is the type's one queue.
        if (params.commandQueue && params.commandQueue != static_cast<ICommandQueue*>(m_Queues[uint32_t(params.queueType)].Get()))
        {
            m_Context.error("createCommandList: commandQueue is not this device's queue of the command list's type");
            return nullptr;
        }

        CommandList* cmdList = MAKE_RC_OBJ(CommandList, this, m_Context, params);

        return TakeOver(cmdList);
    }
    
    uint64_t Device::executeCommandLists(ICommandList* const* pCommandLists, size_t numCommandLists, CommandQueue executionQueue) noexcept
    {
        // A submission without fences (ADR 0015).
        SubmitDesc desc;
        desc.commandLists = pCommandLists;
        desc.numCommandLists = uint32_t(numCommandLists);
        desc.queue = executionQueue;
        return submit(desc);
    }

    void Device::getTextureTiling(ITexture* _texture, uint32_t* numTiles, PackedMipDesc* desc, TileShape* tileShape, uint32_t* subresourceTilingsNum, SubresourceTiling* subresourceTilings) noexcept
    {
        Texture* texture = checked_cast<Texture*>(_texture);
        uint32_t numStandardMips = 0;
        uint32_t tileWidth = 1;
        uint32_t tileHeight = 1;
        uint32_t tileDepth = 1;

        {
            auto memoryRequirements = m_Context.device.getImageSparseMemoryRequirements(texture->image);
            if (!memoryRequirements.empty())
            {
                numStandardMips = memoryRequirements[0].imageMipTailFirstLod;
            }

            if (desc)
            {
                desc->numStandardMips = numStandardMips;
                desc->numPackedMips = texture->imageInfo.mipLevels - memoryRequirements[0].imageMipTailFirstLod;
                desc->startTileIndexInOverallResource = (uint32_t)(memoryRequirements[0].imageMipTailOffset / texture->tileByteSize);
                desc->numTilesForPackedMips = (uint32_t)(memoryRequirements[0].imageMipTailSize / texture->tileByteSize);
            }
        }

        {
            auto formatProperties = m_Context.physicalDevice.getSparseImageFormatProperties(texture->imageInfo.format, texture->imageInfo.imageType, texture->imageInfo.samples, texture->imageInfo.usage, texture->imageInfo.tiling);
            if (!formatProperties.empty())
            {   
                tileWidth = formatProperties[0].imageGranularity.width;
                tileHeight = formatProperties[0].imageGranularity.height;
                tileDepth = formatProperties[0].imageGranularity.depth;
            }

            if (tileShape)
            {
                tileShape->widthInTexels = tileWidth;
                tileShape->heightInTexels = tileHeight;
                tileShape->depthInTexels = tileDepth;
            }
        }

        if (subresourceTilingsNum)
        {
            *subresourceTilingsNum = std::min(*subresourceTilingsNum, texture->desc.mipLevels);
            uint32_t startTileIndexInOverallResource = 0;

            uint32_t width = texture->desc.width;
            uint32_t height = texture->desc.height;
            uint32_t depth = texture->desc.depth;

            for (uint32_t i = 0; i < *subresourceTilingsNum; ++i)
            {
                if (i < numStandardMips)
                {
                    subresourceTilings[i].widthInTiles = (width + tileWidth - 1) / tileWidth;
                    subresourceTilings[i].heightInTiles = (height + tileHeight - 1) / tileHeight;
                    subresourceTilings[i].depthInTiles = (depth + tileDepth - 1) / tileDepth;
                    subresourceTilings[i].startTileIndexInOverallResource = startTileIndexInOverallResource;
                }
                else
                {
                    subresourceTilings[i].widthInTiles = 0;
                    subresourceTilings[i].heightInTiles = 0;
                    subresourceTilings[i].depthInTiles = 0;
                    subresourceTilings[i].startTileIndexInOverallResource = UINT32_MAX;
                }

                width = std::max(width / 2, tileWidth);
                height = std::max(height / 2, tileHeight);
                depth = std::max(depth / 2, tileDepth);

                startTileIndexInOverallResource += subresourceTilings[i].widthInTiles * subresourceTilings[i].heightInTiles * subresourceTilings[i].depthInTiles;
            }
        }

        if (numTiles)
        {
            auto memoryRequirements = m_Context.device.getImageMemoryRequirements(texture->image);
            *numTiles = (uint32_t)(memoryRequirements.size / texture->tileByteSize);
        }
    }

    SamplerFeedbackTextureHandle Device::createSamplerFeedbackTexture(ITexture* pairedTexture, const SamplerFeedbackTextureDesc& desc)
    {
        (void)pairedTexture;
        (void)desc;

        utils::NotSupported();

        return nullptr;
    }

    SamplerFeedbackTextureHandle Device::createSamplerFeedbackForNativeTexture(ObjectType objectType, NativeObject texture, ITexture* pairedTexture)
    {
        (void)objectType;
        (void)texture;
        (void)pairedTexture;

        utils::NotSupported();

        return nullptr;
    }

    HeapHandle Device::createHeap(const HeapDesc& d)
    {
        vk::MemoryRequirements memoryRequirements;
        memoryRequirements.alignment = 0;
        memoryRequirements.memoryTypeBits = ~0u; // just pick whatever fits the property flags
        memoryRequirements.size = d.capacity;

        vk::MemoryPropertyFlags memoryPropertyFlags;
        switch(d.type)
        {
        case HeapType::DeviceLocal:
            memoryPropertyFlags = vk::MemoryPropertyFlagBits::eDeviceLocal;
            break;
        case HeapType::Upload: 
            memoryPropertyFlags = vk::MemoryPropertyFlagBits::eHostVisible;
            break;
        case HeapType::Readback: 
            memoryPropertyFlags = vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCached;
            break;
        default:
            utils::InvalidEnum();
            return nullptr;
        }

        Heap* heap = MAKE_RC_OBJ(Heap, m_Allocator);
        heap->desc = d;
        heap->managed = true;

        // Set the Device Address bit if that feature is supported, because the heap might be used to store acceleration structures
        const bool enableDeviceAddress = m_Context.extensions.buffer_device_address;

        const vk::Result res = m_Allocator.allocateMemory(heap, memoryRequirements, memoryPropertyFlags, enableDeviceAddress);

        if (res != vk::Result::eSuccess)
        {
            std::stringstream ss;
            ss << "Failed to allocate memory for Heap " << utils::DebugNameToString(d.debugName)
                << ", VkResult = " << resultToString(VkResult(res));

            m_Context.error(ss.str());

            heap->Release();
            return nullptr;
        }

        if (!d.debugName.empty())
        {
            m_Context.nameVKObject(heap->memory, vk::ObjectType::eDeviceMemory, vk::DebugReportObjectTypeEXT::eDeviceMemory, d.debugName.c_str());
        }

        return TakeOver(heap);
    }

    Heap::~Heap()
    {
        if (memory && managed)
        {
            m_Allocator.freeMemory(this);
            memory = vk::DeviceMemory();
        }
    }

    void VulkanContext::nameVKObject(const void* handle, const vk::ObjectType objtype,
        const vk::DebugReportObjectTypeEXT objtypeEXT, const char* name) const
    {
        if (!(name && *name && handle))
            return;

        if (extensions.EXT_debug_utils)
        {
            auto info = vk::DebugUtilsObjectNameInfoEXT()
                .setObjectType(objtype)
                .setObjectHandle(reinterpret_cast<uint64_t>(handle))
                .setPObjectName(name);
            device.setDebugUtilsObjectNameEXT(info);
        }
        else if (extensions.EXT_debug_marker)
        {
            auto info = vk::DebugMarkerObjectNameInfoEXT()
                .setObjectType(objtypeEXT)
                .setObject(reinterpret_cast<uint64_t>(handle))
                .setPObjectName(name);

            (void)device.debugMarkerSetObjectNameEXT(&info);
        }
    }

    void VulkanContext::error(const std::string& message) const
    {
        messageCallback->message(MessageSeverity::Error, message.c_str());
    }

    void VulkanContext::warning(const std::string& message) const
    {
        messageCallback->message(MessageSeverity::Warning, message.c_str());
    }

    void VulkanContext::info(const std::string& message) const
    {
        messageCallback->message(MessageSeverity::Info, message.c_str());
    }
} // namespace nvrhi::vulkan
