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

#pragma once

#include <nvrhi/vulkan.h>
#include "../common/utils-internal.h"
#include "../common/shader-container.h"
#include "../common/bitset-allocator.h"
#include "../common/aftermath.h"
#include "../common/state-tracking.h"
#include "../common/versioning.h"
#include <mutex>
#include <list>

#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#include <vulkan/vulkan.hpp>

#ifdef NVRHI_WITH_RTXMU
#include <rtxmu/VkAccelStructManager.h>
#endif

#if (VK_HEADER_VERSION < 318)
#error "Vulkan SDK version 1.4.318 or later is required to compile NVRHI"
#endif

#define CHECK_VK_RETURN(res) if ((res) != vk::Result::eSuccess) { return res; }
#define CHECK_VK_FAIL(res) if ((res) != vk::Result::eSuccess) { return nullptr; }
#if _DEBUG
#define ASSERT_VK_OK(res) assert((res) == vk::Result::eSuccess)
#else // _DEBUG
#define ASSERT_VK_OK(res) do {(void)(res);} while(0)
#endif // _DEBUG

namespace nvrhi::vulkan
{
    class Texture;
    class StagingTexture;
    class InputLayout;
    class Buffer;
    class Shader;
    class Sampler;
    class Framebuffer;
    class GraphicsPipeline;
    class ComputePipeline;
    class BindingSet;
    class EventQuery;
    class TimerQuery;
    class Marker;
    class Device;

    struct ResourceStateMapping
    {
        ResourceStates nvrhiState;
        vk::PipelineStageFlags2 stageFlags;
        vk::AccessFlags2 accessMask;
        vk::ImageLayout imageLayout;
    };

    vk::SamplerAddressMode convertSamplerAddressMode(SamplerAddressMode mode);
    vk::PipelineStageFlagBits2 convertShaderTypeToPipelineStageFlagBits(ShaderType shaderType);
    vk::ShaderStageFlagBits convertShaderTypeToShaderStageFlagBits(ShaderType shaderType);
    ResourceStateMapping convertResourceState(ResourceStates state, bool isImage);

    // ICommandList::barriers (ADR 0015): like convertResourceState, but combined states that need different image
    // layouts map to eGeneral (eDepthStencilReadOnlyOptimal for depth reads with sampling) instead of asserting,
    // and 'stages', when not None, replaces the pipeline stages of the shader-access states.
    ResourceStateMapping convertResourceStateForExplicitBarriers(ResourceStates state, bool isImage, ShaderType stages);
    vk::PrimitiveTopology convertPrimitiveTopology(PrimitiveType topology);
    vk::PolygonMode convertFillMode(RasterFillMode mode);
    vk::CullModeFlagBits convertCullMode(RasterCullMode mode);
    vk::CompareOp convertCompareOp(ComparisonFunc op);
    vk::StencilOp convertStencilOp(StencilOp op);
    vk::StencilOpState convertStencilState(const DepthStencilState& depthStencilState, const DepthStencilState::StencilOpDesc& desc);
    vk::BlendFactor convertBlendValue(BlendFactor value);
    vk::BlendOp convertBlendOp(BlendOp op);
    vk::ColorComponentFlags convertColorMask(ColorMask mask);
    vk::PipelineColorBlendAttachmentState convertBlendState(const BlendState::RenderTarget& state);
    vk::BuildAccelerationStructureFlagsKHR convertAccelStructBuildFlags(rt::AccelStructBuildFlags buildFlags);
    vk::GeometryInstanceFlagsKHR convertInstanceFlags(rt::InstanceFlags instanceFlags);
    vk::Extent2D convertFragmentShadingRate(VariableShadingRate shadingRate);
    vk::FragmentShadingRateCombinerOpKHR convertShadingRateCombiner(ShadingRateCombiner combiner);
    vk::DescriptorType convertResourceType(ResourceType type);
    vk::ComponentTypeKHR convertCoopVecDataType(coopvec::DataType type);
    coopvec::DataType convertCoopVecDataType(vk::ComponentTypeKHR type);
    vk::CooperativeVectorMatrixLayoutNV convertCoopVecMatrixLayout(coopvec::MatrixLayout layout);

    void countSpecializationConstants(
        Shader* shader,
        size_t& numShaders,
        size_t& numShadersWithSpecializations,
        size_t& numSpecializationConstants);

    vk::PipelineShaderStageCreateInfo makeShaderStageCreateInfo(
        Shader* shader,
        std::vector<vk::SpecializationInfo>& specInfos,
        std::vector<vk::SpecializationMapEntry>& specMapEntries,
        std::vector<uint32_t>& specData);

#ifdef NVRHI_WITH_RTXMU
    struct RtxMuResources
    {
        std::vector<uint64_t> asBuildsCompleted;
        std::mutex asListMutex;
    };
#endif

    // underlying vulkan context
    struct VulkanContext
    {
        VulkanContext(vk::Instance instance,
                      vk::PhysicalDevice physicalDevice,
                      vk::Device device,
                      vk::AllocationCallbacks *allocationCallbacks = nullptr)
            : instance(instance)
            , physicalDevice(physicalDevice)
            , device(device)
            , allocationCallbacks(allocationCallbacks)
            , pipelineCache(nullptr)
        { }

        vk::Instance instance;
        vk::PhysicalDevice physicalDevice;
        vk::Device device;
        vk::AllocationCallbacks *allocationCallbacks;
        vk::PipelineCache pipelineCache;

        struct {
            bool EXT_debug_report = false;
            bool EXT_debug_marker = false;
            bool KHR_acceleration_structure = false;
            bool buffer_device_address = false; // either KHR_ or Vulkan 1.2 versions
            bool KHR_ray_query = false;
            bool KHR_ray_tracing_pipeline = false;
            bool KHR_ray_tracing_position_fetch = false;
            bool EXT_mesh_shader = false;
            bool KHR_fragment_shading_rate = false;
            bool EXT_conservative_rasterization = false;
            bool EXT_opacity_micromap = false;
            bool NV_ray_tracing_invocation_reorder = false;
            bool NV_cluster_acceleration_structure = false;
            bool EXT_mutable_descriptor_type = false;
            bool EXT_debug_utils = false;
            bool NV_cooperative_vector = false;
            bool NV_ray_tracing_linear_swept_spheres = false;
#if NVRHI_WITH_AFTERMATH
            bool NV_device_diagnostic_checkpoints = false;
            bool NV_device_diagnostics_config= false;
#endif
            bool EXT_depth_clip_enable = false;
        } extensions;

        vk::PhysicalDeviceProperties physicalDeviceProperties;
        vk::PhysicalDeviceRayTracingPipelinePropertiesKHR rayTracingPipelineProperties;
        vk::PhysicalDeviceAccelerationStructurePropertiesKHR accelStructProperties;
        vk::PhysicalDeviceConservativeRasterizationPropertiesEXT conservativeRasterizationProperties;
        vk::PhysicalDeviceFragmentShadingRatePropertiesKHR shadingRateProperties;
        vk::PhysicalDeviceOpacityMicromapPropertiesEXT opacityMicromapProperties;
        vk::PhysicalDeviceRayTracingInvocationReorderPropertiesNV nvRayTracingInvocationReorderProperties;
        vk::PhysicalDeviceClusterAccelerationStructurePropertiesNV nvClusterAccelerationStructureProperties;
        vk::PhysicalDeviceFragmentShadingRateFeaturesKHR shadingRateFeatures;
        vk::PhysicalDeviceCooperativeVectorFeaturesNV coopVecFeatures;
        vk::PhysicalDeviceCooperativeVectorPropertiesNV coopVecProperties;
        vk::PhysicalDeviceRayTracingLinearSweptSpheresFeaturesNV linearSweptSpheresFeatures;
        vk::PhysicalDeviceSubgroupProperties subgroupProperties;
        AutoPtr<IMessageCallback> messageCallback;
        bool logBufferLifetime = false;
        bool descriptorBindingUniformBufferUpdateAfterBind = false;
        bool separateDepthStencilLayouts = false;   // ICommandList::barriers on one plane (ADR 0015)
#ifdef NVRHI_WITH_RTXMU
        MonoPtr<rtxmu::VkAccelStructManager> rtxMemUtil;
        MonoPtr<RtxMuResources> rtxMuResources;
#endif
        vk::DescriptorSetLayout emptyDescriptorSetLayout;

        void nameVKObject(const void* handle, const vk::ObjectType objtype,
            const vk::DebugReportObjectTypeEXT objtypeEXT, const char* name) const;
        void error(const std::string& message) const;
        void warning(const std::string& message) const;
        void info(const std::string& message) const;
    };

    // command buffer with resource tracking
    // Shared between the queue's pool, the lifetime trackers and the recording command list, so it is
    // reference counted: create with MAKE_RC_OBJ / MAKE_RC_OBJ_PTR only.
    class TrackedCommandBuffer;
    NVRHI_CCLSID(TrackedCommandBuffer, "ff94813e-7c0d-46fa-b8bf-7a46ab6a6434")
    class TrackedCommandBuffer final : public ObjectImpl<IObject>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(TrackedCommandBuffer)

        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(TrackedCommandBuffer)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IObject)
        NVRHI_IMPLEMENTS_CLASS(TrackedCommandBuffer)
        NVRHI_END_INTERFACE_TABLE()

        // the command buffer itself
        vk::CommandBuffer cmdBuf = vk::CommandBuffer();
        vk::CommandPool cmdPool = vk::CommandPool();

        std::vector<AutoPtr<IRHIObject>> referencedResources; // to keep them alive
        std::vector<AutoPtr<Buffer>> referencedStagingBuffers; // to allow synchronous mapBuffer

        uint64_t recordingID = 0;
        uint64_t submissionID = 0;

        // The events of split barriers (ADR 0015). Each split pair resets its event after the wait, so the events
        // are unsignaled again when the command buffer is reused after its submission retires.
        std::vector<vk::Event> splitEvents;
        size_t splitEventsInUse = 0;

#ifdef NVRHI_WITH_RTXMU
        std::vector<uint64_t> rtxmuBuildIds;
        std::vector<uint64_t> rtxmuCompactionIds;
#endif

        explicit TrackedCommandBuffer(const VulkanContext& context)
            : m_Context(context)
        { }

        ~TrackedCommandBuffer();

        vk::Event acquireSplitEvent();
    
    private:
        const VulkanContext& m_Context;
    };

    typedef AutoPtr<TrackedCommandBuffer> TrackedCommandBufferPtr;

    class Queue;
    NVRHI_CLASS_CLSID(CommandListLifetimeTracker, "799dee5f-c343-403e-bece-7a9e02f0321e")
    class CommandListLifetimeTracker final : public ObjectImpl<ICommandListLifetimeTracker>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(CommandListLifetimeTracker)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(CommandListLifetimeTracker)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ICommandListLifetimeTracker)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(CommandListLifetimeTracker)
        NVRHI_END_INTERFACE_TABLE()

        CommandListLifetimeTracker(const VulkanContext& context, Queue* queue);

        // ICommandListTracker implementation
        virtual void runGarbageCollection() noexcept override;

        // Vulkan specific methods
        void push(TrackedCommandBufferPtr commandBuffer);
        Queue* getQueue() const { return m_Queue; }

    private:
        const VulkanContext& m_Context;
        Queue* m_Queue;
        std::list<TrackedCommandBufferPtr> m_CommandBuffersInFlight;
    };

    // represents a hardware queue, and its ICommandQueue (ADR 0016): it shares the device's reference count, with
    // an interface table of its own. Vulkan has one queue per type.
    NVRHI_CLASS_CLSID(Queue, "8b2e6f1a-3c94-4d07-b5e8-7a1f0c9d2e64")
    class Queue : public DelegatingObjectImpl<ICommandQueue>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Queue)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Queue)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ICommandQueue)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Queue)
        NVRHI_END_INTERFACE_TABLE()
        NVRHI_BEGIN_NON_DELEGATING_INTERFACE_TABLE_INLINE(Queue)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ICommandQueue)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Queue)
        NVRHI_END_INTERFACE_TABLE()

        vk::Semaphore trackingSemaphore;

        Queue(IObject* device, const VulkanContext& context, CommandQueue queueID, vk::Queue queue, uint32_t queueFamilyIndex);
        ~Queue();

        // ICommandQueue
        CommandQueue getType() const noexcept override { return m_QueueID; }
        uint32_t getIndex() const noexcept override { return 0; }
        uint64_t getLastSubmittedInstance() noexcept override { return getLastSubmittedID(); }
        uint64_t getCompletedInstance() noexcept override { return updateLastFinishedID(); }
        NativeObject getNativeObject(ObjectType objectType) noexcept override
        {
            return objectType == ObjectTypes::VK_Queue ? NativeObject(VkQueue(m_Queue)) : nullptr;
        }

        // creates a command buffer and its synchronization resources
        TrackedCommandBufferPtr createCommandBuffer();

        TrackedCommandBufferPtr getOrCreateCommandBuffer();

        void addWaitSemaphore(vk::Semaphore semaphore, uint64_t value);
        void addSignalSemaphore(vk::Semaphore semaphore, uint64_t value);

        // submits a command buffer to this queue, returns submissionID
        uint64_t submit(ICommandList* const* ppCmd, size_t numCmd);
        // The same, with fence waits before the command buffers and fence signals after them (ADR 0015). The waits
        // queued with addWaitSemaphore ride on it too.
        uint64_t submit(ICommandList* const* ppCmd, size_t numCmd, const FenceValue* waits, uint32_t numWaits,
            const FenceValue* signals, uint32_t numSignals);

        void updateTextureTileMappings(ITexture* texture, const TextureTilesMapping* tileMappings, uint32_t numTileMappings);

        // retire any command buffers that have finished execution from the pending execution list
        void runGarbageCollection();

        uint64_t updateLastFinishedID();
        uint64_t getLastSubmittedID() const { return m_LastSubmittedID; }
        uint64_t getLastFinishedID() const { return m_LastFinishedID; }
        CommandQueue getQueueID() const { return m_QueueID; }
        vk::Queue getVkQueue() const { return m_Queue; }
        uint32_t getQueueFamilyIndex() const { return m_QueueFamilyIndex; }

        bool pollCommandList(uint64_t commandListID);
        bool waitCommandList(uint64_t commandListID, uint64_t timeout);

    private:
        const VulkanContext& m_Context;

        vk::Queue m_Queue;
        CommandQueue m_QueueID;
        uint32_t m_QueueFamilyIndex = uint32_t(-1);

        std::recursive_mutex m_Mutex;
        std::vector<vk::PipelineStageFlags> m_SubmitWaitStages;
        std::vector<vk::CommandBuffer> m_SubmitCommandBuffers;
        std::vector<vk::Semaphore> m_WaitSemaphores;
        std::vector<uint64_t> m_WaitSemaphoreValues;
        std::vector<vk::Semaphore> m_SignalSemaphores;
        std::vector<uint64_t> m_SignalSemaphoreValues;

        uint64_t m_LastRecordingID = 0;
        uint64_t m_LastSubmittedID = 0;
        uint64_t m_LastFinishedID = 0;

        // tracks the list of command buffers in flight on this queue
        std::list<TrackedCommandBufferPtr> m_CommandBuffersPool;
        // The queue's default tracker. A by-value member, not created with MAKE_RC_OBJ: it is only used
        // through raw pointers and never handed out as a handle, so its reference count never reaches 0.
        // MakeNewRCObj does not see it, so the per-class table check is spelled out here.
        CommandListLifetimeTracker m_LifetimeTracker;
        static_assert(nvrhi::details::QIDeclaresOwnTable<CommandListLifetimeTracker>,
                      "CommandListLifetimeTracker declares no interface table");

        friend class CommandListLifetimeTracker;
        void returnCommandBuffersToPool(std::list<TrackedCommandBufferPtr> const& commandBuffers);
    };

    class MemoryResource
    {
    public:
        bool managed = true;
        vk::DeviceMemory memory;
    };

    class VulkanAllocator
    {
    public:
        explicit VulkanAllocator(const VulkanContext& context)
            : m_Context(context)
        { }

        vk::Result allocateBufferMemory(Buffer* buffer, bool enableBufferAddress = false) const;
        void freeBufferMemory(Buffer* buffer) const;

        vk::Result allocateTextureMemory(Texture* texture) const;
        void freeTextureMemory(Texture* texture) const;

        vk::Result allocateMemory(MemoryResource* res,
            vk::MemoryRequirements memRequirements,
            vk::MemoryPropertyFlags memPropertyFlags,
            bool enableDeviceAddress = false,
            bool enableExportMemory = false,
            VkImage dedicatedImage = nullptr,
            VkBuffer dedicatedBuffer = nullptr) const;
        void freeMemory(MemoryResource* res) const;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(Heap, "fa0cd98f-ea03-4280-a5b0-078b83f7ccbc")
    class Heap : public MemoryResource, public ObjectImpl<IHeap>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Heap)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Heap)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IHeap)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Heap)
        NVRHI_END_INTERFACE_TABLE()

        explicit Heap(VulkanAllocator& allocator)
            : m_Allocator(allocator)
        { }

        ~Heap();

        HeapDesc desc;
        
        const HeapDesc& getDesc() noexcept override { return desc; }

    private:
        VulkanAllocator& m_Allocator;
    };

    struct TextureSubresourceView
    {
        Texture& texture;
        TextureSubresourceSet subresource;

        vk::ImageView view = nullptr;
        vk::ImageSubresourceRange subresourceRange;

        TextureSubresourceView(Texture& texture)
            : texture(texture)
        { }

        TextureSubresourceView(const TextureSubresourceView&) = delete;

        bool operator==(const TextureSubresourceView& other) const
        {
            return &texture == &other.texture &&
                    subresource == other.subresource &&
                    view == other.view &&
                    subresourceRange == other.subresourceRange;
        }
    };

    NVRHI_CLASS_CLSID(Texture, "29661588-ac9b-4579-a87a-ea1a36ebca49")
    class Texture : public MemoryResource, public ObjectImpl<ITexture>, public TextureStateExtension
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Texture)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Texture)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ITexture)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IResource)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Texture)
        NVRHI_END_INTERFACE_TABLE()
        FRESULT queryHeapBinding(HeapBinding& binding) const noexcept override;


        enum class TextureSubresourceViewType // see getSubresourceView()
        {
            AllAspects,
            DepthOnly,
            StencilOnly
        };

        // The packed ComponentMapping discriminates cache entries because 'usage' is
        // zeroed for non-typeless textures before the key is built.
        typedef std::tuple<TextureSubresourceSet, TextureSubresourceViewType, TextureDimension, Format, vk::ImageUsageFlags, uint16_t> SubresourceViewKey;

        struct Hash
        {
            std::size_t operator()(SubresourceViewKey const& s) const noexcept
            {
                const auto& [subresources, viewType, dimension, format, usage, componentMapping] = s;

                size_t hash = 0;

                hash_combine(hash, subresources.baseMipLevel);
                hash_combine(hash, subresources.numMipLevels);
                hash_combine(hash, subresources.baseArraySlice);
                hash_combine(hash, subresources.numArraySlices);
                hash_combine(hash, viewType);
                hash_combine(hash, dimension);
                hash_combine(hash, format);
                hash_combine(hash, uint32_t(usage));
                hash_combine(hash, componentMapping);

                return hash;
            }
        };

        
        TextureDesc desc;

        vk::ImageCreateInfo imageInfo;
        vk::ExternalMemoryImageCreateInfo externalMemoryImageInfo;
        vk::Image image;
        static constexpr uint32_t tileByteSize = 65536;

        HeapHandle heap;
        uint64_t heapOffset = 0;    // set by bind*Memory, for queryHeapBinding
        uint64_t heapSize = 0;

        void* sharedHandle = nullptr;

        // contains subresource views for this texture
        // note that we only create the views that the app uses, and that multiple views may map to the same subresources
        std::unordered_map<SubresourceViewKey, TextureSubresourceView, Texture::Hash> subresourceViews;

        Texture(const VulkanContext& context, VulkanAllocator& allocator)
            : TextureStateExtension(desc)
            , m_Context(context)
            , m_Allocator(allocator)
        { }

        // returns a subresource view for an arbitrary range of mip levels and array layers.
        // 'viewtype' only matters when asking for a depth-stencil view; in situations where only depth or stencil can be bound
        // (such as an SRV with ImageLayout::eShaderReadOnlyOptimal), but not both, then this specifies which of the two aspect bits is to be set.
        TextureSubresourceView& getSubresourceView(const TextureSubresourceSet& subresources, TextureDimension dimension,
            Format format, vk::ImageUsageFlags usage, TextureSubresourceViewType viewtype = TextureSubresourceViewType::AllAspects,
            ComponentMapping componentMapping = ComponentMapping());
        
        uint32_t getNumSubresources() const;
        uint32_t getSubresourceIndex(uint32_t mipLevel, uint32_t arrayLayer) const;

        ~Texture();
        const TextureDesc& getDesc() const noexcept override { return desc; }
        bool queryMemoryRequirements(MemoryRequirements&) noexcept override { utils::NotSupported(); return false; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;
        NativeObject getNativeView(ObjectType objectType, Format format, const TextureSubresourceSet& subresources, TextureDimension dimension, bool isReadOnlyDSV = false,
            _In_opt_ const ComponentMapping* overrideComponentMapping = nullptr) noexcept override;

    private:
        const VulkanContext& m_Context;
        VulkanAllocator& m_Allocator;
        std::mutex m_Mutex;
    };

    /* ----------------------------------------------------------------------------

    The volatile buffer implementation needs some explanation, might as well be here.

    The implementation is designed around a few constraints and assumptions:

    1.  Need to efficiently represent them with core Vulkan API with minimal overhead.
        This rules out a few options:

        - Can't use regular descriptors and update the references to each volatile CB
          in every descriptor set. That would require versioning of the descriptor
          sets and tracking of every use of volatile CBs.
        - Can't use push descriptors (vkCmdPushDescriptorSetKHR) because they are not
          in core Vulkan and are not supported by e.g. AMD drivers at this time. This
          rules out the DX12 style approach where an upload manager is assigned to a
          command list and creates buffers as needed - because then one volatile CB
          might be using different buffer objects for different versions.
        - Any other options that I missed?...

        The only option left is dynamic descriptors. You create a UBO descriptor that
        points to a buffer and then bind it with different offsets within that buffer.
        So all the versions of a volatile CB must live in the same buffer because the
        descriptor may be baked into multiple descriptor sets.

    2.  A volatile buffer may be written into from different command lists, potentially
        those which are recorded concurrently or out of order, and then executed on
        different queues.

        This requirement makes it impossible to put different versions of a CB into a
        single buffer in a round-robin fashion and track their completion with chunks.
        Tracking must be more fine-grained.

    3.  The version tracking implementation should be efficient, which means we shouldn't
        do things like allocating tracking objects for each version or pooling them
        for reuse, and keep iterating over many buffers or versions to a minimum.

    The system designed with these characteristics in mind is following.

    Every volatile buffer has a fixed maximum number of versions specified at creation,
    see BufferDesc::maxVersions. For a typical once-per-frame render pass, something
    like 3-4 versions should be sufficient. Iterative passes may need more, or should
    avoid using volatile CBs in that fashion and switch to push constants or maybe
    structured buffers.

    For each version of a buffer, a tracking object is stored in the Buffer::versionTracking
    array. The object is just a 64-bit word, which contains a bitfield: 

        - c_VersionSubmittedFlag means that the version is used in a submitted 
            command list;

        - (queue & c_VersionQueueMask << c_VersionQueueShift) is the queue index, 
            see nvrhi::CommandQueue for values;

        - (id & c_VersionIDMask) is the instance ID of the command list, either 
            pending or submitted. If pending, it matches the recordingID field of 
            TrackedCommandBuffer, otherwise the submissionID.

    When a buffer version is allocated, it is transitioned into the pending state.
    When the command list containing such pending versions is submitted, all the
    pending versions are transitioned to the submitted state. In the submitted 
    state, they may be reused later if that submitted instance of the command list
    has finished executing, which is determined based on the queue's semaphore.
    Pending versions cannot be reused. Also, pending versions might be transitioned
    to the available state (tracking word == 0) if their command list is abandoned,
    but that is currently not implemented.

    See also:
        - CommandList::writeVolatileBuffer
        - CommandList::flushVolatileBufferWrites
        - CommandList::submitVolatileBuffers

    -----------------------------------------------------------------------------*/

    struct VolatileBufferState
    {
        int latestVersion = 0;
        int minVersion = 0;
        int maxVersion = 0;
        bool initialized = false;
    };
    
    // A copyable version of std::atomic to be used in an std::vector
    class BufferVersionItem : public std::atomic<uint64_t>  // NOLINT(cppcoreguidelines-special-member-functions)
    {
    public:
        BufferVersionItem()
            : std::atomic<uint64_t>()
        { }

        BufferVersionItem(const BufferVersionItem& other)
        {
            store(other);
        }

        BufferVersionItem& operator=(const uint64_t a)
        {
            store(a);
            return *this;
        }
    };

    NVRHI_CLASS_CLSID(Buffer, "bb3801b4-15a7-4609-894c-979502c60111")
    class Buffer : public MemoryResource, public ObjectImpl<IBuffer>, public BufferStateExtension
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Buffer)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Buffer)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IBuffer)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IResource)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Buffer)
        NVRHI_END_INTERFACE_TABLE()
        FRESULT queryHeapBinding(HeapBinding& binding) const noexcept override;


        BufferDesc desc;

        vk::Buffer buffer;
        vk::DeviceAddress deviceAddress = 0;

        HeapHandle heap;
        uint64_t heapOffset = 0;    // set by bind*Memory, for queryHeapBinding
        uint64_t heapSize = 0;
        
        std::unordered_map<uint64_t, vk::BufferView> viewCache;

        std::vector<BufferVersionItem> versionTracking;
        void* mappedMemory = nullptr;
        void* sharedHandle = nullptr;
        uint32_t versionSearchStart = 0;

        // For staging buffers only
        CommandQueue lastUseQueue = CommandQueue::Graphics;
        uint64_t lastUseCommandListID = 0;

        Buffer(const VulkanContext& context, VulkanAllocator& allocator)
            : BufferStateExtension(desc)
            , m_Context(context)
            , m_Allocator(allocator)
        { }

        ~Buffer();
        const BufferDesc& getDesc() const noexcept override { return desc; }
        GpuVirtualAddress getGpuVirtualAddress() const noexcept override { return deviceAddress; }
        bool queryMemoryRequirements(MemoryRequirements& outRequirements) noexcept override;
        MemoryRequirements getMemoryRequirements() const;
        NativeObject getNativeObject(ObjectType type) noexcept override;

    private:
        const VulkanContext& m_Context;
        VulkanAllocator& m_Allocator;
    };
    
    struct PlacedSubresourceFootprint
    {
        // offset, size in bytes
        size_t offset;
        size_t totalBytes;
        uint32_t rowSizeInBytes;
        uint32_t numRows;
        Format format;
        uint32_t width;
        uint32_t height;
        uint32_t depth;
        uint32_t rowPitch;
    };

    NVRHI_CLASS_CLSID(StagingTexture, "4c5f6166-ef12-4c87-96a0-7b43c285fe20")
    class StagingTexture : public ObjectImpl<IStagingTexture>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(StagingTexture)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(StagingTexture)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IStagingTexture)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IResource)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(StagingTexture)
        NVRHI_END_INTERFACE_TABLE()
        FRESULT queryHeapBinding(HeapBinding&) const noexcept override { return FE_NOT_FOUND; }


        TextureDesc desc;
        // backing store for staging texture is a buffer
        AutoPtr<Buffer> buffer;
        // Per-mip, per-slice regions: index = mipLevel * arraySize + arraySlice
        std::vector<PlacedSubresourceFootprint> placedFootprints;

        size_t computeCopyableFootprints();
        const PlacedSubresourceFootprint* getCopyableFootprint(MipLevel mipLevel, ArraySlice arraySlice);
        
        const TextureDesc& getDesc() const noexcept override { return desc; }
    };

    NVRHI_CLASS_CLSID(Sampler, "8233239c-be03-4241-8a53-447ce2b60358")
    class Sampler : public ObjectImpl<ISampler>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Sampler)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Sampler)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ISampler)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Sampler)
        NVRHI_END_INTERFACE_TABLE()

        SamplerDesc desc;

        vk::SamplerCreateInfo samplerInfo;
        vk::Sampler sampler;

        explicit Sampler(const VulkanContext& context)
            : m_Context(context)
        { }

        ~Sampler();
        const SamplerDesc& getDesc() const noexcept override { return desc; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(Shader, "4436a730-5d0f-45ff-a8bd-32ac5692767f")
    class Shader : public ObjectImpl<IShader>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Shader)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Shader)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IShader)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Shader)
        NVRHI_END_INTERFACE_TABLE()

        ShaderDesc desc;
        
        vk::ShaderModule shaderModule;
        vk::ShaderStageFlagBits stageFlagBits{};

        // Shader specializations are just references to the original shader module
        // plus the specialization constant array.
        RHIObjectHandle baseShader; // Could be a Shader or ShaderLibrary
        std::vector<ShaderSpecialization> specializationConstants;

        // Reflection, when the shader comes from an NVRHI shader container (ADR 0012): owned by this shader, or by
        // baseShader for specializations and library entries.
        MonoPtr<ShaderLibraryReflection> reflection;
        const ShaderLibraryReflection* libraryReflection = nullptr;
        const ShaderEntryPointReflection* entryPoint = nullptr;

        explicit Shader(const VulkanContext& context)
            : m_Context(context)
        { }

        ~Shader();
        const ShaderDesc& getDesc() const noexcept override { return desc; }
        void getBytecode(const void** ppBytecode, size_t* pSize) const noexcept override;
        const ShaderEntryPointReflection* getReflection() const noexcept override { return entryPoint; }
        const ShaderLibraryReflection* getLibraryReflection() const noexcept override { return libraryReflection; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(ShaderLibrary, "6bd7ae94-407a-4df7-944e-03b03293716e")
    class ShaderLibrary : public ObjectImpl<IShaderLibrary>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(ShaderLibrary)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(ShaderLibrary)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IShaderLibrary)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(ShaderLibrary)
        NVRHI_END_INTERFACE_TABLE()

        vk::ShaderModule shaderModule;
        MonoPtr<ShaderLibraryReflection> reflection;    // from an NVRHI shader container (ADR 0012)

        explicit ShaderLibrary(const VulkanContext& context)
            : m_Context(context)
        { }

        ~ShaderLibrary();
        void getBytecode(const void** ppBytecode, size_t* pSize) const noexcept override;
        const ShaderLibraryReflection* getReflection() const noexcept override { return reflection.Get(); }
        ShaderHandle getShader(const char* entryName, ShaderType shaderType);
        FRESULT getShader(const char* entryName, ShaderType shaderType, IShader** ppShader) noexcept override { return utils::ReturnObject(ppShader, [&] { return getShader(entryName, shaderType); }); }
    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(InputLayout, "decfc6c4-a0e0-430c-97b2-1bc0afedeb5e")
    class InputLayout : public ObjectImpl<IInputLayout>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(InputLayout)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(InputLayout)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IInputLayout)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(InputLayout)
        NVRHI_END_INTERFACE_TABLE()

        std::vector<VertexAttributeDesc> inputDesc;

        std::vector<vk::VertexInputBindingDescription> bindingDesc;
        std::vector<vk::VertexInputAttributeDescription> attributeDesc;
        
        uint32_t getNumAttributes() const noexcept override;
        const VertexAttributeDesc* getAttributeDesc(uint32_t index) const noexcept override;
    };

    NVRHI_CLASS_CLSID(EventQuery, "3d943abe-a8ad-4b7c-b2c5-d27893952429")
    class EventQuery : public ObjectImpl<IEventQuery>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(EventQuery)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(EventQuery)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IEventQuery)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(EventQuery)
        NVRHI_END_INTERFACE_TABLE()

        CommandQueue queue = CommandQueue::Graphics;
        uint64_t commandListID = 0;
    };
    
    NVRHI_CLASS_CLSID(TimerQuery, "48a7c1f4-5445-431b-a3ce-abf11e8c7f58")
    class TimerQuery : public ObjectImpl<ITimerQuery>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(TimerQuery)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(TimerQuery)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ITimerQuery)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(TimerQuery)
        NVRHI_END_INTERFACE_TABLE()

        int beginQueryIndex = -1;
        int endQueryIndex = -1;

        bool started = false;
        bool resolved = false;
        float time = 0.f;

        explicit TimerQuery(utils::BitSetAllocator& allocator)
            : m_QueryAllocator(allocator)
        { }

        ~TimerQuery();

    private:
        utils::BitSetAllocator& m_QueryAllocator;
    };

    NVRHI_CLASS_CLSID(Framebuffer, "6d582262-1aac-4cc8-8f06-50f564887f03")
    class Framebuffer : public ObjectImpl<IFramebuffer>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Framebuffer)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Framebuffer)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IFramebuffer)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Framebuffer)
        NVRHI_END_INTERFACE_TABLE()

        FramebufferDesc desc;
        FramebufferInfoEx framebufferInfo;
        
        static_vector<vk::RenderingAttachmentInfo, c_MaxRenderTargets> colorAttachments;
        vk::RenderingAttachmentInfo depthAttachment{};
        vk::RenderingAttachmentInfo stencilAttachment{};
        vk::RenderingFragmentShadingRateAttachmentInfoKHR shadingRateAttachment{};

        std::vector<RHIObjectHandle> resources;

        bool managed = true;

        const FramebufferDesc& getDesc() const noexcept override { return desc; }
        const FramebufferInfoEx& getFramebufferInfo() const noexcept override { return framebufferInfo; }
    };

    NVRHI_CLASS_CLSID(BindingLayout, "9141a5a5-91cd-4be3-9096-19766f06c3fe")
    class BindingLayout : public ObjectImpl<IBindingLayout>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(BindingLayout)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(BindingLayout)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IBindingLayout)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(BindingLayout)
        NVRHI_END_INTERFACE_TABLE()

        BindingLayoutDesc desc;
        BindlessLayoutDesc bindlessDesc;
        bool isBindless;

        std::vector<vk::DescriptorSetLayoutBinding> vulkanLayoutBindings;

        vk::DescriptorSetLayout descriptorSetLayout;

        // descriptor pool size information per binding set
        std::vector<vk::DescriptorPoolSize> descriptorPoolSizeInfo;

        BindingLayout(const VulkanContext& context, const BindingLayoutDesc& desc);
        BindingLayout(const VulkanContext& context, const BindlessLayoutDesc& desc);
        ~BindingLayout();
        const BindingLayoutDesc* getDesc() const noexcept override { return isBindless ? nullptr : &desc; }
        const BindlessLayoutDesc* getBindlessDesc() const noexcept override { return isBindless ? &bindlessDesc : nullptr; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

        // generate the descriptor set layout
        vk::Result bake();

    private:
        const VulkanContext& m_Context;
    };

    // contains a vk::DescriptorSet
    NVRHI_CLASS_CLSID(BindingSet, "33d253d4-00df-4c1d-894c-b860835fe09e")
    class BindingSet : public ObjectImpl<IBindingSet>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(BindingSet)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(BindingSet)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IBindingSet)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(BindingSet)
        NVRHI_END_INTERFACE_TABLE()

        BindingSetDesc desc;
        BindingLayoutHandle layout;

        // TODO: move pool to the context instead
        vk::DescriptorPool descriptorPool;
        vk::DescriptorSet descriptorSet;

        std::vector<RHIObjectHandle> resources;
        static_vector<Buffer*, c_MaxVolatileConstantBuffersPerLayout> volatileConstantBuffers;

        std::vector<uint16_t> bindingsThatNeedTransitions;
        bool hasUavBindings = false;

        explicit BindingSet(const VulkanContext& context)
            : m_Context(context)
        { }

        ~BindingSet();
        const BindingSetDesc* getDesc() const noexcept override { return &desc; }
        IBindingLayout* getLayout() const noexcept override { return layout; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(DescriptorTable, "25f6a725-2bd9-4793-ac80-04053ef13912")
    class DescriptorTable : public ObjectImpl<IDescriptorTable>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(DescriptorTable)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(DescriptorTable)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IDescriptorTable)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IBindingSet)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(DescriptorTable)
        NVRHI_END_INTERFACE_TABLE()

        BindingLayoutHandle layout;
        uint32_t capacity = 0;

        vk::DescriptorPool descriptorPool;
        vk::DescriptorSet descriptorSet;

        explicit DescriptorTable(const VulkanContext& context)
            : m_Context(context)
        { }

        ~DescriptorTable();
        const BindingSetDesc* getDesc() const noexcept override { return nullptr; }
        IBindingLayout* getLayout() const noexcept override { return layout; }
        uint32_t getCapacity() const noexcept override { return capacity; }

        // Vulkan doesn't have a concept of the first descriptor in the heap
        uint32_t getFirstDescriptorIndexInHeap() const noexcept override { return 0; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    template <typename T>
    using BindingVector = static_vector<T, c_MaxBindingLayouts>;

    // common code when creating shader pipelines to build binding set layouts
    vk::Result createPipelineLayout(
        vk::PipelineLayout& outPipelineLayout,
        BindingVector<AutoPtr<BindingLayout>>& outBindingLayouts,
        vk::ShaderStageFlags& outPushConstantVisibility,
        BindingVector<uint32_t>& outStateBindingIdxToPipelineBindingIdx,
        VulkanContext const& context,
        BindingLayoutVector const& inBindingLayouts);

    NVRHI_CLASS_CLSID(GraphicsPipeline, "78ac3c98-a55c-4946-b676-7c6411bbe48e")
    class GraphicsPipeline : public ObjectImpl<IGraphicsPipeline>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(GraphicsPipeline)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(GraphicsPipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IGraphicsPipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(GraphicsPipeline)
        NVRHI_END_INTERFACE_TABLE()

        GraphicsPipelineDesc desc;
        FramebufferInfo framebufferInfo;
        ShaderType shaderMask = ShaderType::None;
        BindingVector<AutoPtr<BindingLayout>> pipelineBindingLayouts;
        BindingVector<uint32_t> descriptorSetIdxToBindingIdx;
        vk::PipelineLayout pipelineLayout;
        vk::Pipeline pipeline;
        vk::ShaderStageFlags pushConstantVisibility;
        bool usesBlendConstants = false;

        explicit GraphicsPipeline(const VulkanContext& context)
            : m_Context(context)
        { }

        ~GraphicsPipeline();
        const GraphicsPipelineDesc& getDesc() const noexcept override { return desc; }
        const FramebufferInfo& getFramebufferInfo() const noexcept override { return framebufferInfo; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(ComputePipeline, "66f2a4b1-a9e1-4e6c-af53-c0ecb63b28a0")
    class ComputePipeline : public ObjectImpl<IComputePipeline>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(ComputePipeline)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(ComputePipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IComputePipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(ComputePipeline)
        NVRHI_END_INTERFACE_TABLE()

        ComputePipelineDesc desc;

        BindingVector<AutoPtr<BindingLayout>> pipelineBindingLayouts;
        BindingVector<uint32_t> descriptorSetIdxToBindingIdx;
        vk::PipelineLayout pipelineLayout;
        vk::Pipeline pipeline;
        vk::ShaderStageFlags pushConstantVisibility;

        explicit ComputePipeline(const VulkanContext& context)
            : m_Context(context)
        { }

        ~ComputePipeline();
        const ComputePipelineDesc& getDesc() const noexcept override { return desc; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(MeshletPipeline, "9038b097-98f0-4081-a03e-3f23af8079b9")
    class MeshletPipeline : public ObjectImpl<IMeshletPipeline>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(MeshletPipeline)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(MeshletPipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IMeshletPipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(MeshletPipeline)
        NVRHI_END_INTERFACE_TABLE()

        MeshletPipelineDesc desc;
        FramebufferInfo framebufferInfo;
        ShaderType shaderMask = ShaderType::None;
        BindingVector<AutoPtr<BindingLayout>> pipelineBindingLayouts;
        BindingVector<uint32_t> descriptorSetIdxToBindingIdx;
        vk::PipelineLayout pipelineLayout;
        vk::Pipeline pipeline;
        vk::ShaderStageFlags pushConstantVisibility;
        bool usesBlendConstants = false;

        explicit MeshletPipeline(const VulkanContext& context)
            : m_Context(context)
        { }

        ~MeshletPipeline();
        const MeshletPipelineDesc& getDesc() const noexcept override { return desc; }
        const FramebufferInfo& getFramebufferInfo() const noexcept override { return framebufferInfo; }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(RayTracingPipeline, "c519ea9c-8cf9-463b-87df-18a64d959794")
    class RayTracingPipeline : public ObjectImpl<rt::IPipeline>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(RayTracingPipeline)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(RayTracingPipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::rt::IPipeline)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(RayTracingPipeline)
        NVRHI_END_INTERFACE_TABLE()

        rt::PipelineDesc desc;
        BindingVector<AutoPtr<BindingLayout>> pipelineBindingLayouts;
        BindingVector<uint32_t> descriptorSetIdxToBindingIdx;
        vk::PipelineLayout pipelineLayout;
        vk::Pipeline pipeline;
        vk::ShaderStageFlags pushConstantVisibility;

        std::unordered_map<std::string, uint32_t> shaderGroups; // name -> index
        std::vector<uint8_t> shaderGroupHandles;

        explicit RayTracingPipeline(const VulkanContext& context, Device* device)
            : m_Context(context)
            , m_Device(device)
        { }

        ~RayTracingPipeline();
        const rt::PipelineDesc& getDesc() const noexcept override { return desc; }
        rt::ShaderTableHandle createShaderTable(rt::ShaderTableDesc const& stDesc);
        FRESULT createShaderTable(rt::ShaderTableDesc const& stDesc, rt::IShaderTable** ppShaderTable) noexcept override { return utils::ReturnObject(ppShaderTable, [&] { return createShaderTable(stDesc); }); }
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

        int findShaderGroup(const std::string& name); // returns -1 if not found
        uint32_t getShaderTableEntrySize() const { return m_Context.rayTracingPipelineProperties.shaderGroupBaseAlignment; }

    private:
        const VulkanContext& m_Context;
        Device* m_Device;
    };

    struct ShaderTableState
    {
        uint32_t version = 0;
        vk::StridedDeviceAddressRegionKHR rayGen;
        vk::StridedDeviceAddressRegionKHR miss;
        vk::StridedDeviceAddressRegionKHR hitGroups;
        vk::StridedDeviceAddressRegionKHR callable;
    };

    NVRHI_CLASS_CLSID(ShaderTable, "5d9ea92c-ab9e-484a-89ac-645084def309")
    class ShaderTable : public ObjectImpl<rt::IShaderTable>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(ShaderTable)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(ShaderTable)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::rt::IShaderTable)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(ShaderTable)
        NVRHI_END_INTERFACE_TABLE()

        AutoPtr<RayTracingPipeline> pipeline;

        int rayGenerationShader = -1;
        std::vector<uint32_t> missShaders;
        std::vector<uint32_t> callableShaders;
        std::vector<uint32_t> hitGroups;

        uint32_t version = 0;

        BufferHandle cache;
        ShaderTableState cacheState;

        ShaderTable(const VulkanContext& context, RayTracingPipeline* _pipeline, rt::ShaderTableDesc const& desc)
            : pipeline(_pipeline)
            , m_Context(context)
            , m_Desc(desc)
        { }
        
        size_t getUploadSize() const { return pipeline->getShaderTableEntrySize() * size_t(getNumEntries()); }
        void bake(uint8_t* cpuVA, vk::DeviceAddress gpuVA, ShaderTableState& state);

        rt::ShaderTableDesc const& getDesc() const noexcept override { return m_Desc; }
        uint32_t getNumEntries() const noexcept override;
        rt::IPipeline* getPipeline() const noexcept override { return pipeline; }
        void setRayGenerationShader(const char* exportName, IBindingSet* bindings = nullptr) noexcept override;
        int addMissShader(const char* exportName, IBindingSet* bindings = nullptr) noexcept override;
        int addHitGroup(const char* exportName, IBindingSet* bindings = nullptr) noexcept override;
        int addCallableShader(const char* exportName, IBindingSet* bindings = nullptr) noexcept override;
        void clearMissShaders() noexcept override;
        void clearHitShaders() noexcept override;
        void clearCallableShaders() noexcept override;

    private:
        const VulkanContext& m_Context;
        rt::ShaderTableDesc const m_Desc;

        bool verifyShaderGroupExists(const char* exportName, int shaderGroupIndex) const;
    };

    // Upload / scratch buffer chunk, shared between UploadManager's pool and its current chunk.
    // Reference counted: create with MAKE_RC_OBJ / MAKE_RC_OBJ_PTR only.
    struct BufferChunk;
    NVRHI_SCLSID(BufferChunk, "bb4c38c3-5204-43c6-90c9-e82258669ce8")
    struct BufferChunk final : public ObjectImpl<IObject>
    {
        NVRHI_DECLARE_UUID_TRAITS(BufferChunk)

        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(BufferChunk)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IObject)
        NVRHI_IMPLEMENTS_CLASS(BufferChunk)
        NVRHI_END_INTERFACE_TABLE()

        BufferHandle buffer;
        uint64_t version = 0;
        uint64_t bufferSize = 0;
        uint64_t writePointer = 0;
        void* mappedMemory = nullptr;

        static constexpr uint64_t c_sizeAlignment = 4096; // GPU page size
    };

    class UploadManager
    {
    public:
        UploadManager(Device* pParent, uint64_t defaultChunkSize, uint64_t memoryLimit, bool isScratchBuffer)
            : m_Device(pParent)
            , m_DefaultChunkSize(defaultChunkSize)
            , m_MemoryLimit(memoryLimit)
            , m_IsScratchBuffer(isScratchBuffer)
        { }

        AutoPtr<BufferChunk> CreateChunk(uint64_t size);

        bool suballocateBuffer(uint64_t size, Buffer** pBuffer, uint64_t* pOffset, void** pCpuVA, uint64_t currentVersion, uint32_t alignment = 256);
        void submitChunks(uint64_t currentVersion, uint64_t submittedVersion);

    private:
        Device* m_Device;
        uint64_t m_DefaultChunkSize = 0;
        uint64_t m_MemoryLimit = 0;
        uint64_t m_AllocatedMemory = 0;
        bool m_IsScratchBuffer = false;

        std::list<AutoPtr<BufferChunk>> m_ChunkPool;
        AutoPtr<BufferChunk> m_CurrentChunk;
    };

    NVRHI_CLASS_CLSID(AccelStruct, "aaa7ee15-8f24-40ba-9dbc-f622025fed26")
    class AccelStruct : public ObjectImpl<rt::IAccelStruct>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(AccelStruct)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(AccelStruct)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::rt::IAccelStruct)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IResource)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(AccelStruct)
        NVRHI_END_INTERFACE_TABLE()
        FRESULT queryHeapBinding(HeapBinding& binding) const noexcept override { return dataBuffer ? dataBuffer->queryHeapBinding(binding) : FE_NOT_FOUND; }


        BufferHandle dataBuffer;
        std::vector<vk::AccelerationStructureInstanceKHR> instances;
        vk::AccelerationStructureKHR accelStruct;
        vk::DeviceAddress accelStructDeviceAddress = 0;
        rt::AccelStructDesc desc;
        bool allowUpdate = false;
        bool compacted = false;
        size_t rtxmuId = ~0ull;
        vk::Buffer rtxmuBuffer;


        explicit AccelStruct(const VulkanContext& context)
            : m_Context(context)
        { }

        ~AccelStruct();

        NativeObject getNativeObject(ObjectType objectType) noexcept override;
        const rt::AccelStructDesc& getDesc() const noexcept override { return desc; }
        bool queryMemoryRequirements(MemoryRequirements& outRequirements) noexcept override;
        bool isCompacted() const noexcept override { return compacted; }
        uint64_t getDeviceAddress() const noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    NVRHI_CLASS_CLSID(OpacityMicromap, "f2360b30-1fbd-4e40-90a7-04d1cef763f9")
    class OpacityMicromap : public ObjectImpl<rt::IOpacityMicromap>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(OpacityMicromap)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(OpacityMicromap)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::rt::IOpacityMicromap)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IResource)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(OpacityMicromap)
        NVRHI_END_INTERFACE_TABLE()
        FRESULT queryHeapBinding(HeapBinding& binding) const noexcept override { return dataBuffer ? dataBuffer->queryHeapBinding(binding) : FE_NOT_FOUND; }


        BufferHandle dataBuffer;
        vk::UniqueMicromapEXT opacityMicromap;
        rt::OpacityMicromapDesc desc;
        bool allowUpdate = false;
        bool compacted = false;

        explicit OpacityMicromap()
        { }

        ~OpacityMicromap();

        NativeObject getNativeObject(ObjectType objectType) noexcept override;
        const rt::OpacityMicromapDesc& getDesc() const noexcept override { return desc; }
        bool queryMemoryRequirements(MemoryRequirements& outRequirements) noexcept override;
        bool isCompacted() const noexcept override { return compacted; }
        uint64_t getDeviceAddress() const noexcept override;
    };

    NVRHI_CLASS_CLSID(Device, "2bb8f4b1-3443-4dea-b7cd-b2f90490f929")
    // What the graphics factory hands over with a device that it created (createDeviceOnAdapter, ADR 0014). A device
    // that wraps the caller's native objects (createDevice) gets none.
    struct NativeDeviceOwnership
    {
        // Kept alive by the device: the factory, which owns the VkInstance.
        IObject* owner = nullptr;
        // The device destroys the VkDevice when it is destroyed.
        bool ownsDevice = false;
        // The present queue of the swap chains, and its family.
        VkQueue presentQueue = VK_NULL_HANDLE;
        int presentQueueFamily = -1;
    };

    // A timeline fence (ADR 0015): a timeline VkSemaphore.
    NVRHI_CLASS_CLSID(Fence, "5e38c288-82de-48ce-96ec-07333c92afa9")
    class Fence final : public ObjectImpl<IFence>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Fence)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Fence)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IFence)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Fence)
        NVRHI_END_INTERFACE_TABLE()

        FenceDesc desc;
        vk::Semaphore semaphore;

        explicit Fence(const VulkanContext& context) : m_Context(context) { }
        ~Fence();

        const FenceDesc& getDesc() const noexcept override { return desc; }
        uint64_t getCompletedValue() noexcept override;
        FRESULT wait(uint64_t value, uint64_t timeoutNs) noexcept override;
        FRESULT signal(uint64_t value) noexcept override;
        NativeObject getNativeObject(ObjectType objectType) noexcept override;

    private:
        const VulkanContext& m_Context;
    };

    class Device : public ObjectImpl<nvrhi::vulkan::IDevice>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(Device)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(Device)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::vulkan::IDevice)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IDevice)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(Device)
        NVRHI_END_INTERFACE_TABLE()

        // Internal backend methods

        Device(const DeviceDesc& desc, const NativeDeviceOwnership* ownership);
        ~Device();

        Queue* getQueue(CommandQueue queue) const { return m_Queues[int(queue)].Get(); }
        const VulkanContext& getContext() const { return m_Context; }
        vk::Queue getPresentQueue() const { return m_PresentQueue; }
        int getPresentQueueFamily() const { return m_PresentQueueFamily; }
        bool isDeviceExtensionEnabled(const char* name) const;
        vk::QueryPool getTimerQueryPool() const { return m_TimerQueryPool; }

        // IRHIObject implementation

        NativeObject getNativeObject(ObjectType objectType) noexcept override;


        // IDevice implementation
        // A method that returns an object is a non-virtual helper that returns a handle (nullptr on failure),
        // which the backend also calls itself, followed by the noexcept IDevice override that returns the object
        // through the COM protocol (utils::ReturnObject). Struct results work the same way, through retVal.


        HeapHandle createHeap(const HeapDesc& d);
        FRESULT createHeap(const HeapDesc& d, IHeap** ppHeap) noexcept override { return utils::ReturnObject(ppHeap, [&] { return createHeap(d); }); }

        TextureHandle createTexture(const TextureDesc& d);
        FRESULT createTexture(const TextureDesc& d, ITexture** ppTexture) noexcept override { return utils::ReturnObject(ppTexture, [&] { return createTexture(d); }); }
        MemoryRequirements getTextureMemoryRequirements(ITexture* texture);
        MemoryRequirements& getTextureMemoryRequirements(MemoryRequirements& retVal, ITexture* texture) noexcept override { retVal = getTextureMemoryRequirements(texture); return retVal; }
        bool bindTextureMemory(ITexture* texture, IHeap* heap, uint64_t offset) noexcept override;

        TextureHandle createHandleForNativeTexture(ObjectType objectType, NativeObject texture, const TextureDesc& desc);
        FRESULT createHandleForNativeTexture(ObjectType objectType, NativeObject texture, const TextureDesc& desc, ITexture** ppTexture) noexcept override { return utils::ReturnObject(ppTexture, [&] { return createHandleForNativeTexture(objectType, texture, desc); }); }

        StagingTextureHandle createStagingTexture(const TextureDesc& d, CpuAccessMode cpuAccess);
        FRESULT createStagingTexture(const TextureDesc& d, CpuAccessMode cpuAccess, IStagingTexture** ppStagingTexture) noexcept override { return utils::ReturnObject(ppStagingTexture, [&] { return createStagingTexture(d, cpuAccess); }); }
        void *mapStagingTexture(IStagingTexture* tex, const TextureSlice& slice, CpuAccessMode cpuAccess, size_t& outRowPitch) noexcept override;
        void unmapStagingTexture(IStagingTexture* tex) noexcept override;

        void getTextureTiling(ITexture* texture, uint32_t* numTiles, PackedMipDesc* desc, TileShape* tileShape, uint32_t* subresourceTilingsNum, SubresourceTiling* subresourceTilings) noexcept override;
        void updateTextureTileMappings(ITexture* texture, const TextureTilesMapping* tileMappings, uint32_t numTileMappings, CommandQueue executionQueue = CommandQueue::Graphics) noexcept override;

        SamplerFeedbackTextureHandle createSamplerFeedbackTexture(ITexture* pairedTexture, const SamplerFeedbackTextureDesc& desc);
        FRESULT createSamplerFeedbackTexture(ITexture* pairedTexture, const SamplerFeedbackTextureDesc& desc, ISamplerFeedbackTexture** ppTexture) noexcept override { return utils::ReturnObject(ppTexture, [&] { return createSamplerFeedbackTexture(pairedTexture, desc); }); }
        SamplerFeedbackTextureHandle createSamplerFeedbackForNativeTexture(ObjectType objectType, NativeObject texture, ITexture* pairedTexture);
        FRESULT createSamplerFeedbackForNativeTexture(ObjectType objectType, NativeObject texture, ITexture* pairedTexture, ISamplerFeedbackTexture** ppTexture) noexcept override { return utils::ReturnObject(ppTexture, [&] { return createSamplerFeedbackForNativeTexture(objectType, texture, pairedTexture); }); }

        BufferHandle createBuffer(const BufferDesc& d);
        FRESULT createBuffer(const BufferDesc& d, IBuffer** ppBuffer) noexcept override { return utils::ReturnObject(ppBuffer, [&] { return createBuffer(d); }); }
        void *mapBuffer(IBuffer* b, CpuAccessMode mapFlags) noexcept override;
        void unmapBuffer(IBuffer* b) noexcept override;
        MemoryRequirements getBufferMemoryRequirements(IBuffer* buffer);
        MemoryRequirements& getBufferMemoryRequirements(MemoryRequirements& retVal, IBuffer* buffer) noexcept override { retVal = getBufferMemoryRequirements(buffer); return retVal; }
        bool queryTopLevelAccelStructPrebuildInfo(const rt::AccelStructDesc& desc,
            uint32_t instanceCount, rt::AccelStructPrebuildInfo& outInfo) noexcept override;
        bool bindBufferMemory(IBuffer* buffer, IHeap* heap, uint64_t offset) noexcept override;

        BufferHandle createHandleForNativeBuffer(ObjectType objectType, NativeObject buffer, const BufferDesc& desc);
        FRESULT createHandleForNativeBuffer(ObjectType objectType, NativeObject buffer, const BufferDesc& desc, IBuffer** ppBuffer) noexcept override { return utils::ReturnObject(ppBuffer, [&] { return createHandleForNativeBuffer(objectType, buffer, desc); }); }

        ShaderHandle createShader(const ShaderDesc& d, const void* binary, size_t binarySize);
        FRESULT createShader(const ShaderDesc& d, const void* binary, size_t binarySize, IShader** ppShader) noexcept override { return utils::ReturnObject(ppShader, [&] { return createShader(d, binary, binarySize); }); }
        ShaderHandle createShaderSpecialization(IShader* baseShader, const ShaderSpecialization* constants, uint32_t numConstants);
        FRESULT createShaderSpecialization(IShader* baseShader, const ShaderSpecialization* constants, uint32_t numConstants, IShader** ppShader) noexcept override { return utils::ReturnObject(ppShader, [&] { return createShaderSpecialization(baseShader, constants, numConstants); }); }
        ShaderLibraryHandle createShaderLibrary(const void* binary, size_t binarySize);
        FRESULT createShaderLibrary(const void* binary, size_t binarySize, IShaderLibrary** ppShaderLibrary) noexcept override { return utils::ReturnObject(ppShaderLibrary, [&] { return createShaderLibrary(binary, binarySize); }); }

        SamplerHandle createSampler(const SamplerDesc& d);
        FRESULT createSampler(const SamplerDesc& d, ISampler** ppSampler) noexcept override { return utils::ReturnObject(ppSampler, [&] { return createSampler(d); }); }

        InputLayoutHandle createInputLayout(const VertexAttributeDesc* d, uint32_t attributeCount, IShader* vertexShader);
        FRESULT createInputLayout(const VertexAttributeDesc* d, uint32_t attributeCount, IShader* vertexShader, IInputLayout** ppInputLayout) noexcept override { return utils::ReturnObject(ppInputLayout, [&] { return createInputLayout(d, attributeCount, vertexShader); }); }

        // event queries
        EventQueryHandle createEventQuery();
        FRESULT createEventQuery(IEventQuery** ppQuery) noexcept override { return utils::ReturnObject(ppQuery, [&] { return createEventQuery(); }); }
        void setEventQuery(IEventQuery* query, CommandQueue queue) noexcept override;
        bool pollEventQuery(IEventQuery* query) noexcept override;
        void waitEventQuery(IEventQuery* query) noexcept override;
        void resetEventQuery(IEventQuery* query) noexcept override;

        // timer queries
        TimerQueryHandle createTimerQuery();
        FRESULT createTimerQuery(ITimerQuery** ppQuery) noexcept override { return utils::ReturnObject(ppQuery, [&] { return createTimerQuery(); }); }
        bool pollTimerQuery(ITimerQuery* query) noexcept override;
        float getTimerQueryTime(ITimerQuery* query) noexcept override;
        void resetTimerQuery(ITimerQuery* query) noexcept override;

        GraphicsAPI getGraphicsAPI() noexcept override;

        FramebufferHandle createFramebuffer(const FramebufferDesc& desc);
        FRESULT createFramebuffer(const FramebufferDesc& desc, IFramebuffer** ppFramebuffer) noexcept override { return utils::ReturnObject(ppFramebuffer, [&] { return createFramebuffer(desc); }); }

        GraphicsPipelineHandle createGraphicsPipeline(const GraphicsPipelineDesc& desc, FramebufferInfo const& fbinfo);
        FRESULT createGraphicsPipeline1(const GraphicsPipelineDesc& desc, FramebufferInfo const& fbinfo, IGraphicsPipeline** ppPipeline) noexcept override { return utils::ReturnObject(ppPipeline, [&] { return createGraphicsPipeline(desc, fbinfo); }); }

        GraphicsPipelineHandle createGraphicsPipeline(const GraphicsPipelineDesc& desc, IFramebuffer* fb);
        FRESULT createGraphicsPipeline2(const GraphicsPipelineDesc& desc, IFramebuffer* fb, IGraphicsPipeline** ppPipeline) noexcept override { return utils::ReturnObject(ppPipeline, [&] { return createGraphicsPipeline(desc, fb); }); }

        ComputePipelineHandle createComputePipeline(const ComputePipelineDesc& desc);
        FRESULT createComputePipeline(const ComputePipelineDesc& desc, IComputePipeline** ppPipeline) noexcept override { return utils::ReturnObject(ppPipeline, [&] { return createComputePipeline(desc); }); }

        MeshletPipelineHandle createMeshletPipeline(const MeshletPipelineDesc& desc, FramebufferInfo const& fbinfo);
        FRESULT createMeshletPipeline1(const MeshletPipelineDesc& desc, FramebufferInfo const& fbinfo, IMeshletPipeline** ppPipeline) noexcept override { return utils::ReturnObject(ppPipeline, [&] { return createMeshletPipeline(desc, fbinfo); }); }

        MeshletPipelineHandle createMeshletPipeline(const MeshletPipelineDesc& desc, IFramebuffer* fb);
        FRESULT createMeshletPipeline2(const MeshletPipelineDesc& desc, IFramebuffer* fb, IMeshletPipeline** ppPipeline) noexcept override { return utils::ReturnObject(ppPipeline, [&] { return createMeshletPipeline(desc, fb); }); }

        rt::PipelineHandle createRayTracingPipeline(const rt::PipelineDesc& desc);
        FRESULT createRayTracingPipeline(const rt::PipelineDesc& desc, rt::IPipeline** ppPipeline) noexcept override { return utils::ReturnObject(ppPipeline, [&] { return createRayTracingPipeline(desc); }); }

        BindingLayoutHandle createBindingLayout(const BindingLayoutDesc& desc);
        FRESULT createBindingLayout(const BindingLayoutDesc& desc, IBindingLayout** ppLayout) noexcept override { return utils::ReturnObject(ppLayout, [&] { return createBindingLayout(desc); }); }
        BindingLayoutHandle createBindlessLayout(const BindlessLayoutDesc& desc);
        FRESULT createBindlessLayout(const BindlessLayoutDesc& desc, IBindingLayout** ppLayout) noexcept override { return utils::ReturnObject(ppLayout, [&] { return createBindlessLayout(desc); }); }

        BindingSetHandle createBindingSet(const BindingSetDesc& desc, IBindingLayout* layout);
        FRESULT createBindingSet(const BindingSetDesc& desc, IBindingLayout* layout, IBindingSet** ppBindingSet) noexcept override { return utils::ReturnObject(ppBindingSet, [&] { return createBindingSet(desc, layout); }); }
        DescriptorTableHandle createDescriptorTable(IBindingLayout* layout);
        FRESULT createDescriptorTable(IBindingLayout* layout, IDescriptorTable** ppDescriptorTable) noexcept override { return utils::ReturnObject(ppDescriptorTable, [&] { return createDescriptorTable(layout); }); }

        void resizeDescriptorTable(IDescriptorTable* descriptorTable, uint32_t newSize, bool keepContents = true) noexcept override;
        bool writeDescriptorTable(IDescriptorTable* descriptorTable, const BindingSetItem& item) noexcept override;
        
        rt::OpacityMicromapHandle createOpacityMicromap(const rt::OpacityMicromapDesc& desc);
        FRESULT createOpacityMicromap(const rt::OpacityMicromapDesc& desc, rt::IOpacityMicromap** ppOpacityMicromap) noexcept override { return utils::ReturnObject(ppOpacityMicromap, [&] { return createOpacityMicromap(desc); }); }
        rt::AccelStructHandle createAccelStruct(const rt::AccelStructDesc& desc);
        FRESULT createAccelStruct(const rt::AccelStructDesc& desc, rt::IAccelStruct** ppAccelStruct) noexcept override { return utils::ReturnObject(ppAccelStruct, [&] { return createAccelStruct(desc); }); }
        MemoryRequirements getAccelStructMemoryRequirements(rt::IAccelStruct* as);
        MemoryRequirements& getAccelStructMemoryRequirements(MemoryRequirements& retVal, rt::IAccelStruct* as) noexcept override { retVal = getAccelStructMemoryRequirements(as); return retVal; }
        rt::cluster::OperationSizeInfo getClusterOperationSizeInfo(const rt::cluster::OperationParams& params);
        rt::cluster::OperationSizeInfo& getClusterOperationSizeInfo(rt::cluster::OperationSizeInfo& retVal, const rt::cluster::OperationParams& params) noexcept override { retVal = getClusterOperationSizeInfo(params); return retVal; }
        bool bindAccelStructMemory(rt::IAccelStruct* as, IHeap* heap, uint64_t offset) noexcept override;

        CommandListHandle createCommandList(const CommandListParameters& params = CommandListParameters());
        FRESULT createCommandList(const CommandListParameters& params, nvrhi::ICommandList** ppCommandList) noexcept override { return utils::ReturnObject(ppCommandList, [&] { return createCommandList(params); }); }
        uint64_t executeCommandLists(ICommandList* const* pCommandLists, size_t numCommandLists, CommandQueue executionQueue = CommandQueue::Graphics) noexcept override;
        void queueWaitForCommandList(CommandQueue waitQueue, CommandQueue executionQueue, uint64_t instance) noexcept override;
        bool waitForIdle() noexcept override;
        CommandListLifetimeTrackerHandle createCommandListLifetimeTracker(CommandQueue executionQueue);
        FRESULT createCommandListLifetimeTracker(CommandQueue executionQueue, ICommandListLifetimeTracker** ppTracker) noexcept override { return utils::ReturnObject(ppTracker, [&] { return createCommandListLifetimeTracker(executionQueue); }); }
        void runGarbageCollection() noexcept override;
        bool queryFeatureSupport(Feature feature, void* pInfo = nullptr, size_t infoSize = 0) noexcept override;
        FormatSupport queryFormatSupport(Format format) noexcept override;
        coopvec::DeviceFeatures queryCoopVecFeatures();
        coopvec::DeviceFeatures& queryCoopVecFeatures(coopvec::DeviceFeatures& retVal) noexcept override { retVal = queryCoopVecFeatures(); return retVal; }
        coopvec::MatMulFormatSupport queryCoopVecMatMulFormatSupport(const coopvec::MatMulFormatCombo& combination);
        coopvec::MatMulFormatSupport& queryCoopVecMatMulFormatSupport(coopvec::MatMulFormatSupport& retVal, const coopvec::MatMulFormatCombo& combination) noexcept override { retVal = queryCoopVecMatMulFormatSupport(combination); return retVal; }
        coopvec::TrainingFormatSupport queryCoopVecTrainingFormatSupport(coopvec::DataType componentType);
        coopvec::TrainingFormatSupport& queryCoopVecTrainingFormatSupport(coopvec::TrainingFormatSupport& retVal, coopvec::DataType componentType) noexcept override { retVal = queryCoopVecTrainingFormatSupport(componentType); return retVal; }
        size_t getCoopVecMatrixSize(coopvec::DataType type, coopvec::MatrixLayout layout, int rows, int columns) noexcept override;
        NativeObject getNativeQueue(ObjectType objectType, CommandQueue queue) noexcept override;
        uint32_t getCommandQueueCount(CommandQueue type) noexcept override;
        FRESULT getCommandQueue(CommandQueue type, uint32_t index, ICommandQueue** ppQueue) noexcept override;
        IMessageCallback* getMessageCallback() noexcept override { return m_Context.messageCallback; }
        bool isAftermathEnabled() noexcept override { return m_AftermathEnabled; }
        IAftermathCrashDumpHelper* getAftermathCrashDumpHelper() noexcept override { return m_AftermathEnabled ? m_AftermathCrashDumpHelper.Get() : nullptr; }
        // The concrete helper, for the command lists' marker trackers.
        AftermathCrashDumpHelper& getAftermathCrashDumpHelperImpl() { return *m_AftermathCrashDumpHelper; }

        // vulkan::IDevice implementation
        VkSemaphore getQueueSemaphore(CommandQueue queue) noexcept override;
        void queueWaitForSemaphore(CommandQueue waitQueue, VkSemaphore semaphore, uint64_t value) noexcept override;
        void queueSignalSemaphore(CommandQueue executionQueue, VkSemaphore semaphore, uint64_t value) noexcept override;
        uint64_t queueGetCompletedInstance(CommandQueue queue) noexcept override;

        FenceHandle createFence(const FenceDesc& desc);
        FRESULT createFence(const FenceDesc& desc, IFence** ppFence) noexcept override { return utils::ReturnObject(ppFence, [&] { return createFence(desc); }); }
        uint64_t submit(const SubmitDesc& desc) noexcept override;
        FRESULT queueWaitFence(CommandQueue queue, IFence* fence, uint64_t value) noexcept override;
        FRESULT queueSignalFence(CommandQueue queue, IFence* fence, uint64_t value) noexcept override;
        FRESULT waitFences(const FenceValue* fences, uint32_t count, bool waitAll, uint64_t timeoutNs) noexcept override;
        uint32_t getEnabledExtensions(const char** names, uint32_t capacity) noexcept override;

    private:
        // Destroys the VkDevice when the device owns it (NativeDeviceOwnership), and then releases the factory that
        // owns the VkInstance. Declared first: it is destroyed after every member that uses the VkDevice.
        struct OwnedNativeDevice
        {
            AutoPtr<IObject> owner;
            vk::Device device;
            ~OwnedNativeDevice()
            {
                if (device)
                {
                    // Destruction must remain safe after device loss.
                    (void)VULKAN_HPP_DEFAULT_DISPATCHER.vkDeviceWaitIdle(VkDevice(device));
                    device.destroy();
                }
            }
        };
        OwnedNativeDevice m_OwnedNativeDevice;

        vk::Queue m_PresentQueue;
        int m_PresentQueueFamily = -1;
        std::vector<std::string> m_EnabledExtensionNames;

        // Warning m_AftermathCrashDump helper must be first due to reverse destruction order
        // Queues will destroy CommandLists which will unregister from m_AftermathCrashDumpHelper in their destructors
        bool m_AftermathEnabled = false;
        AutoPtr<AftermathCrashDumpHelper> m_AftermathCrashDumpHelper = MAKE_RC_OBJ_PTR(AftermathCrashDumpHelper);

        VulkanContext m_Context;
        VulkanAllocator m_Allocator;
        
        vk::QueryPool m_TimerQueryPool = nullptr;
        utils::BitSetAllocator m_TimerQueryAllocator;

        std::mutex m_Mutex;

        // array of submission queues
        std::array<MonoPtr<Queue, DelegatingObjectDeleter>, uint32_t(CommandQueue::Count)> m_Queues;

        // Lazily populated on the first call to queryCoopVecMatMulFormatSupport or queryCoopVecFeatures.
        mutable std::vector<vk::CooperativeVectorPropertiesNV> m_CoopVecMatMulProperties;
        mutable bool m_CoopVecMatMulPropertiesPopulated = false;
        void getCoopVecMatMulProperties() const;

        void *mapBuffer(IBuffer* b, CpuAccessMode flags, uint64_t offset, size_t size) const;
    };

    NVRHI_CLASS_CLSID(CommandList, "ee5daf89-6f9d-4d31-86ea-3d87a04c101e")
    class CommandList : public ObjectImpl<ICommandList>
    {
    public:
        NVRHI_DECLARE_UUID_TRAITS(CommandList)
        NVRHI_BEGIN_INTERFACE_TABLE_INLINE(CommandList)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::ICommandList)
        NVRHI_IMPLEMENTS_INTERFACE(nvrhi::IRHIObject)
        NVRHI_IMPLEMENTS_CLASS(CommandList)
        NVRHI_END_INTERFACE_TABLE()

        // Internal backend methods

        CommandList(Device* device, const VulkanContext& context, const CommandListParameters& parameters);
        ~CommandList();

        void executed(Queue& queue, uint64_t submissionID);

        // IRHIObject implementation

        NativeObject getNativeObject(ObjectType objectType) noexcept override;

        // ICommandList implementation

        void open() noexcept override;
        void close() noexcept override;
        void clearState() noexcept override;

        void clearTextureFloat(ITexture* texture, const TextureSubresourceSet& subresources, const Color& clearColor) noexcept override;
        void clearDepthStencilTexture(ITexture* texture, const TextureSubresourceSet& subresources, bool clearDepth, float depth, bool clearStencil, uint8_t stencil) noexcept override;
        void clearTextureUInt(ITexture* texture, const TextureSubresourceSet& subresources, uint32_t clearColor) noexcept override;
        void clearSamplerFeedbackTexture(ISamplerFeedbackTexture* texture) noexcept override;
        void decodeSamplerFeedbackTexture(IBuffer* buffer, ISamplerFeedbackTexture* texture, Format format) noexcept override;
        void setSamplerFeedbackTextureState(ISamplerFeedbackTexture* texture, ResourceStates stateBits) noexcept override;

        void copyTexture1(ITexture* dest, const TextureSlice& destSlice, ITexture* src, const TextureSlice& srcSlice) noexcept override;
        void copyTexture2(IStagingTexture* dest, const TextureSlice& dstSlice, ITexture* src, const TextureSlice& srcSlice) noexcept override;
        void copyTexture3(ITexture* dest, const TextureSlice& dstSlice, IStagingTexture* src, const TextureSlice& srcSlice) noexcept override;
        void writeTexture(ITexture* dest, uint32_t arraySlice, uint32_t mipLevel, const void* data, size_t rowPitch, size_t depthPitch) noexcept override;
        void resolveTexture(ITexture* dest, const TextureSubresourceSet& dstSubresources, ITexture* src, const TextureSubresourceSet& srcSubresources) noexcept override;

        void writeBuffer(IBuffer* b, const void* data, size_t dataSize, uint64_t destOffsetBytes = 0) noexcept override;
        void clearBufferUInt(IBuffer* b, uint32_t clearValue) noexcept override;
        void copyBuffer(IBuffer* dest, uint64_t destOffsetBytes, IBuffer* src, uint64_t srcOffsetBytes, uint64_t dataSizeBytes) noexcept override;

        void setPushConstants(const void* data, size_t byteSize) noexcept override;

        void setGraphicsState(const GraphicsState& state) noexcept override;
        void draw(const DrawArguments& args) noexcept override;
        void drawIndexed(const DrawArguments& args) noexcept override;
        void drawIndirect(uint32_t offsetBytes, uint32_t drawCount) noexcept override;
        void drawIndexedIndirect(uint32_t offsetBytes, uint32_t drawCount) noexcept override;
        void drawIndexedIndirectCount(uint32_t paramOffsetBytes, uint32_t countOffsetBytes, uint32_t maxDrawCount) noexcept override;

        void setComputeState(const ComputeState& state) noexcept override;
        void dispatch(uint32_t groupsX, uint32_t groupsY = 1, uint32_t groupsZ = 1) noexcept override;
        void dispatchIndirect(uint32_t offsetBytes)  noexcept override;

        void setMeshletState(const MeshletState& state) noexcept override;
        void dispatchMesh(uint32_t groupsX, uint32_t groupsY = 1, uint32_t groupsZ = 1) noexcept override;
        void dispatchMeshIndirect(uint32_t offsetBytes, uint32_t maxDrawCount) noexcept override;
        void dispatchMeshIndirectCount(uint32_t paramOffsetBytes, uint32_t countOffsetBytes, uint32_t maxDrawCount) noexcept override;

        void setRayTracingState(const rt::State& state) noexcept override;
        void dispatchRays(const rt::DispatchRaysArguments& args) noexcept override;
        
        void buildOpacityMicromap(rt::IOpacityMicromap* omm, const rt::OpacityMicromapDesc& desc) noexcept override;
        void buildBottomLevelAccelStruct(rt::IAccelStruct* as, const rt::GeometryDesc* pGeometries, size_t numGeometries, rt::AccelStructBuildFlags buildFlags) noexcept override;
        void compactBottomLevelAccelStructs() noexcept override;
        void copyRaytracingAccelerationStructure(rt::IAccelStruct* destination, rt::IAccelStruct* source) noexcept override;
        void buildTopLevelAccelStruct(rt::IAccelStruct* as, const rt::InstanceDesc* pInstances, size_t numInstances, rt::AccelStructBuildFlags buildFlags) noexcept override;
        void buildTopLevelAccelStructFromBuffer(rt::IAccelStruct* as, nvrhi::IBuffer* instanceBuffer, uint64_t instanceBufferOffset, size_t numInstances,
            rt::AccelStructBuildFlags buildFlags = rt::AccelStructBuildFlags::None) noexcept override;
        void executeMultiIndirectClusterOperation(const rt::cluster::OperationDesc& desc) noexcept override;

        void convertCoopVecMatrices(coopvec::ConvertMatrixLayoutDesc const* convertDescs, size_t numDescs) noexcept override;

        void beginTimerQuery(ITimerQuery* query) noexcept override;
        void endTimerQuery(ITimerQuery* query) noexcept override;

        void beginMarker(const char* name) noexcept override;
        void endMarker() noexcept override;

        void setEnableAutomaticBarriers(bool enable) noexcept override;
        void setResourceStatesForBindingSet(IBindingSet* bindingSet) noexcept override;

        void setEnableUavBarriersForTexture(ITexture* texture, bool enableBarriers) noexcept override;
        void setEnableUavBarriersForBuffer(IBuffer* buffer, bool enableBarriers) noexcept override;
        
        void beginTrackingTextureState(ITexture* texture, const TextureSubresourceSet& subresources, ResourceStates stateBits) noexcept override;
        void beginTrackingBufferState(IBuffer* buffer, ResourceStates stateBits) noexcept override;

        void setTextureState(ITexture* texture, const TextureSubresourceSet& subresources, ResourceStates stateBits) noexcept override;
        void setBufferState(IBuffer* buffer, ResourceStates stateBits) noexcept override;
        void setAccelStructState(rt::IAccelStruct* _as, ResourceStates stateBits) noexcept override;

        void setPermanentTextureState(ITexture* texture, ResourceStates stateBits) noexcept override;
        void setPermanentBufferState(IBuffer* buffer, ResourceStates stateBits) noexcept override;

        void commitBarriers() noexcept override;

        ResourceStates getTextureSubresourceState(ITexture* texture, ArraySlice arraySlice, MipLevel mipLevel) noexcept override;
        ResourceStates getBufferState(IBuffer* buffer) noexcept override;

        IDevice* getDevice() noexcept override { return m_Device; }
        const CommandListParameters& getDesc() noexcept override { return m_CommandListParameters; }
        ICommandQueue* getCommandQueue() noexcept override;

        FRESULT barriers(const ResourceBarrier* barriers, uint32_t count) noexcept override;
        void setExplicitBarrierScope(const char* owner) noexcept override { (void)owner; }

        TrackedCommandBufferPtr getCurrentCmdBuf() const { return m_CurrentCmdBuf; }

    private:
        Device* m_Device;
        const VulkanContext& m_Context;

        CommandListParameters m_CommandListParameters;

        CommandListResourceStateTracker m_StateTracker;
        bool m_EnableAutomaticBarriers = true;

        // current internal command buffer
        TrackedCommandBufferPtr m_CurrentCmdBuf = nullptr;

#if NVRHI_WITH_AFTERMATH
        AftermathMarkerTracker m_AftermathTracker;
#endif

        vk::PipelineLayout m_CurrentPipelineLayout;
        vk::ShaderStageFlags m_CurrentPushConstantsVisibility;
        GraphicsState m_CurrentGraphicsState{};
        ComputeState m_CurrentComputeState{};
        MeshletState m_CurrentMeshletState{};
        rt::State m_CurrentRayTracingState;
        bool m_AnyVolatileBufferWrites = false;
        bool m_BindingStatesDirty = false;

        std::unordered_map<rt::IShaderTable*, MonoPtr<ShaderTableState>> m_UncachedShaderTableStates;
        ShaderTableState& getShaderTableState(rt::IShaderTable* shaderTable);

        std::unordered_map<Buffer*, VolatileBufferState> m_VolatileBufferStates;

        MonoPtr<UploadManager> m_UploadManager;
        MonoPtr<UploadManager> m_ScratchManager;
        
        void clearTexture(ITexture* texture, TextureSubresourceSet subresources, const vk::ClearColorValue& clearValue);

        void bindBindingSets(vk::PipelineBindPoint bindPoint, vk::PipelineLayout pipelineLayout, const BindingSetVector& bindings, BindingVector<uint32_t> const& descriptorSetIdxToBindingIdx);

        void beginRenderPass(nvrhi::IFramebuffer* framebuffer);
        void endRenderPass();

        void insertGraphicsResourceBarriers(const GraphicsState& state);
        void insertComputeResourceBarriers(const ComputeState& state);
        void insertMeshletResourceBarriers(const MeshletState& state);
        void insertRayTracingResourceBarriers(const rt::State& state);
        // Returns true when the resource states of any binding set were (re)applied.
        bool insertResourceBarriersForBindingSets(const BindingSetVector& newBindings, const BindingSetVector& oldBindings);
        
        void writeVolatileBuffer(Buffer* buffer, const void* data, size_t dataSize);
        void flushVolatileBufferWrites();
        void submitVolatileBuffers(uint64_t recordingID, uint64_t submittedID);

        void updateGraphicsVolatileBuffers();
        void updateComputeVolatileBuffers();
        void updateMeshletVolatileBuffers();
        void updateRayTracingVolatileBuffers();

        void requireTextureState(ITexture* texture, TextureSubresourceSet subresources, ResourceStates state);
        void requireBufferState(IBuffer* buffer, ResourceStates state);
        bool anyBarriers() const;

        void buildTopLevelAccelStructInternal(AccelStruct* as, VkDeviceAddress instanceData, size_t numInstances, rt::AccelStructBuildFlags buildFlags, uint64_t currentVersion);

        void commitBarriersInternal();

        // ICommandList::barriers (ADR 0015). The vectors are members to avoid re-allocations.
        std::vector<vk::ImageMemoryBarrier2> m_ExplicitImageBarriers;
        std::vector<vk::BufferMemoryBarrier2> m_ExplicitBufferBarriers;
        std::vector<vk::MemoryBarrier2> m_ExplicitMemoryBarriers;
        // The open split barriers of the current recording: the resource and region of each SplitBegin, and its event.
        struct OpenSplit { IResource* resource; SubresourceRegion region; vk::Event event; };
        std::vector<OpenSplit> m_OpenSplits;
    };

} // namespace nvrhi::vulkan
