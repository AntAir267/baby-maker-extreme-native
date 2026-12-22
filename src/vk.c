// Vulkan sprite renderer (see vk.h), adapted from our other XNA port's src/vk.c (7c8c0dd). One
// pipeline: textured, vertex-coloured quads with XNA 3.1's alpha blending (src alpha, 1 - src
// alpha) and linear, clamped sampling. Textures stay in their .xnb formats (DXT1/3/5 as BC1/2/3,
// Color as B8G8R8A8) when the device samples them. This game's additions: the batch transform
// (SceneRenderer's camera zoom), applied to each sprite's corners as SpriteBatch does, and textures
// found by their XnbTexture (uploaded on first draw).
#include "vk.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#include "assets.h"
#include "sprite_vert.h"   // build/shaders: glslangValidator --vn output
#include "sprite_frag.h"
#include "avatar_vert.h"
#include "avatar_frag.h"
#include "antavatar/antavatar.h"

enum { FRAMES = 2, MAX_QUADS = 32768, MAX_BATCHES = 8192, MAX_SETS = 1024, MAX_SWAP = 8, TEX_SLOTS = 2048,
	AVATAR_DRAWS = 4 };   // avatar draws a frame (the game makes one)

typedef struct { float x, y, u, v; uint32_t rgba; } Vertex;

typedef struct {
	VkImage image;
	VkDeviceMemory mem;
	VkImageView view;
	VkDescriptorSet set;
	int w, h;
} GpuTex;

typedef struct GpuTexLink { GpuTex *tex; struct GpuTexLink *next; } GpuTexLink;

typedef struct { GpuTex *tex; uint32_t first, count; } Batch;

static struct {
	SDL_Window *win;
	bool headless, vsync;
	VkInstance inst;
	VkPhysicalDevice phys;
	VkDevice dev;
	uint32_t qfam;
	VkQueue queue;
	VkSurfaceKHR surface;
	VkSwapchainKHR swap;
	VkFormat swap_fmt;
	VkExtent2D swap_ext;
	uint32_t swap_count;
	VkImage swap_img[MAX_SWAP];
	VkSemaphore render_done[MAX_SWAP];
	bool swap_stale;
	VkCommandPool pool;
	VkDescriptorPool dpool;
	VkDescriptorSetLayout dsl;
	VkPipelineLayout layout;
	VkPipeline pipe, avatar_pipe;
	VkRenderPass rpass;
	VkSampler sampler, repeat;
	VkImage target, depth;
	VkDeviceMemory target_mem, depth_mem;
	VkImageView target_view, depth_view;
	VkFramebuffer fb;
	VkBuffer index_buf;
	VkDeviceMemory index_mem;
	bool bc_ok;
	char device_name[256];
	struct {
		VkCommandBuffer cmd;
		VkFence fence;
		VkSemaphore acquired;
		VkBuffer vbuf;
		VkDeviceMemory vmem;
		Vertex *verts;
		VkBuffer abuf;       // the avatar's vertices
		VkDeviceMemory amem;
		ab_vertex *averts;
	} f[FRAMES];
	ab_avatar *avatar;
	ab_vertex *avatar_cpu;
	size_t avatar_max;   // vertices a draw needs
	GpuTex **avatar_tex, *white, *snap;
	int avatar_ntex, avatar_draws;
	int cur;
	bool in_frame;
	uint32_t quads;
	Batch batch[MAX_BATCHES];
	int nbatch;
	GpuTexLink *all;   // every texture, for shutdown
	struct { const XnbTexture *key; GpuTex *tex; } map[TEX_SLOTS];   // open addressing by pointer
	float m[16];       // the current batch transform
} V;

static void track(GpuTex *g)
{
	GpuTexLink *l = malloc(sizeof *l);
	l->tex = g;
	l->next = V.all;
	V.all = l;
}

static void gpu_tex_free(GpuTex *g)   // the device must be idle
{
	if (!g) return;
	for (GpuTexLink **l = &V.all; *l; l = &(*l)->next)
		if ((*l)->tex == g) { GpuTexLink *n = (*l)->next; free(*l); *l = n; break; }
	if (g->set) vkFreeDescriptorSets(V.dev, V.dpool, 1, &g->set);
	vkDestroyImageView(V.dev, g->view, NULL);
	vkDestroyImage(V.dev, g->image, NULL);
	vkFreeMemory(V.dev, g->mem, NULL);
	free(g);
}

#define CHECK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { fprintf(stderr, "vulkan: %s failed (%d)\n", #x, r_); return -1; } } while (0)

static uint32_t mem_type(uint32_t bits, VkMemoryPropertyFlags want)
{
	VkPhysicalDeviceMemoryProperties mp;
	vkGetPhysicalDeviceMemoryProperties(V.phys, &mp);
	for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
		if ((bits >> i & 1) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
	return UINT32_MAX;
}

static int make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer *buf, VkDeviceMemory *mem, void **map)
{
	VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage };
	CHECK(vkCreateBuffer(V.dev, &bi, NULL, buf));
	VkMemoryRequirements mr;
	vkGetBufferMemoryRequirements(V.dev, *buf, &mr);
	VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
		.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) };
	CHECK(vkAllocateMemory(V.dev, &ai, NULL, mem));
	CHECK(vkBindBufferMemory(V.dev, *buf, *mem, 0));
	if (map) CHECK(vkMapMemory(V.dev, *mem, 0, size, 0, map));
	return 0;
}

static int make_image(int w, int h, int levels, VkFormat fmt, VkImageUsageFlags usage, VkImage *img, VkDeviceMemory *mem, VkImageView *view)
{
	VkImageCreateInfo ii = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fmt,
		.extent = { (uint32_t)w, (uint32_t)h, 1 }, .mipLevels = (uint32_t)levels, .arrayLayers = 1,
		.samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED };
	CHECK(vkCreateImage(V.dev, &ii, NULL, img));
	VkMemoryRequirements mr;
	vkGetImageMemoryRequirements(V.dev, *img, &mr);
	VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
		.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
	if (ai.memoryTypeIndex == UINT32_MAX) ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, 0);
	CHECK(vkAllocateMemory(V.dev, &ai, NULL, mem));
	CHECK(vkBindImageMemory(V.dev, *img, *mem, 0));
	VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = *img, .viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = fmt, .subresourceRange = { usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT
			: VK_IMAGE_ASPECT_COLOR_BIT, 0, (uint32_t)levels, 0, 1 } };
	CHECK(vkCreateImageView(V.dev, &vi, NULL, view));
	return 0;
}

static void barrier(VkCommandBuffer cmd, VkImage img, int levels, VkImageLayout from, VkImageLayout to,
	VkAccessFlags src_a, VkAccessFlags dst_a, VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s)
{
	VkImageMemoryBarrier b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = src_a, .dstAccessMask = dst_a,
		.oldLayout = from, .newLayout = to, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img,
		.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, (uint32_t)levels, 0, 1 } };
	vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, NULL, 0, NULL, 1, &b);
}

static VkCommandBuffer one_shot_begin(void)
{
	VkCommandBufferAllocateInfo ai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = V.pool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
	VkCommandBuffer cmd;
	vkAllocateCommandBuffers(V.dev, &ai, &cmd);
	VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
	vkBeginCommandBuffer(cmd, &bi);
	return cmd;
}

static void one_shot_end(VkCommandBuffer cmd)
{
	vkEndCommandBuffer(cmd);
	VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd };
	vkQueueSubmit(V.queue, 1, &si, VK_NULL_HANDLE);
	vkQueueWaitIdle(V.queue);
	vkFreeCommandBuffers(V.dev, V.pool, 1, &cmd);
}

static VkDescriptorSet make_set(VkImageView view, VkSampler sampler)
{
	VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = V.dpool,
		.descriptorSetCount = 1, .pSetLayouts = &V.dsl };
	VkDescriptorSet set;
	if (vkAllocateDescriptorSets(V.dev, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
	VkDescriptorImageInfo ii = { sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkWriteDescriptorSet w = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1,
		.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii };
	vkUpdateDescriptorSets(V.dev, 1, &w, 0, NULL);
	return set;
}

static size_t level_size(int fmt, int w, int h)
{
	if (fmt == XNB_COLOR) return (size_t)w * h * 4;
	size_t bw = (size_t)((w + 3) / 4), bh = (size_t)((h + 3) / 4);
	return bw * bh * (fmt == XNB_DXT1 ? 8 : 16);
}

static GpuTex *upload(const XnbTexture *x, VkSampler sampler)
{
	GpuTex *g = calloc(1, sizeof *g);
	g->w = x->width;
	g->h = x->height;
	VkFormat fmt = x->format == XNB_DXT1 ? VK_FORMAT_BC1_RGBA_UNORM_BLOCK : x->format == XNB_DXT3 ? VK_FORMAT_BC2_UNORM_BLOCK
		: x->format == XNB_DXT5 ? VK_FORMAT_BC3_UNORM_BLOCK : VK_FORMAT_B8G8R8A8_UNORM;
	int levels = x->levels;
	uint8_t *decoded = NULL;
	if (x->format != XNB_COLOR && !V.bc_ok) {
		decoded = xnb_texture_rgba(x);   // no BC sampling: level 0 as RGBA
		fmt = VK_FORMAT_R8G8B8A8_UNORM;
		levels = 1;
	}
	make_image(g->w, g->h, levels, fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, &g->image, &g->mem, &g->view);
	size_t total = 0;
	for (int l = 0; l < levels; l++) total += decoded ? (size_t)g->w * g->h * 4 : x->size[l];
	VkBuffer sb;
	VkDeviceMemory sm;
	void *map;
	make_buffer(total ? total : 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &sb, &sm, &map);
	VkCommandBuffer cmd = one_shot_begin();
	barrier(cmd, g->image, levels, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
		VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
	size_t off = 0;
	for (int l = 0; l < levels; l++) {
		int lw = g->w >> l, lh = g->h >> l;
		if (lw < 1) lw = 1;
		if (lh < 1) lh = 1;
		size_t n = decoded ? (size_t)g->w * g->h * 4 : x->size[l];
		size_t want = decoded ? n : level_size(x->format, lw, lh);
		memcpy((uint8_t *)map + off, decoded ? decoded : x->data[l], n < want ? n : want);
		VkBufferImageCopy c = { .bufferOffset = off, .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)l, 0, 1 },
			.imageExtent = { (uint32_t)lw, (uint32_t)lh, 1 } };
		vkCmdCopyBufferToImage(cmd, sb, g->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
		off += n;
	}
	barrier(cmd, g->image, levels, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
	one_shot_end(cmd);
	vkDestroyBuffer(V.dev, sb, NULL);
	vkFreeMemory(V.dev, sm, NULL);
	free(decoded);
	g->set = make_set(g->view, sampler);
	track(g);
	return g;
}

static GpuTex *gpu_tex(const XnbTexture *x)
{
	if (!V.dev || !x) return NULL;
	uintptr_t h = ((uintptr_t)x >> 4) * 2654435761u;
	for (unsigned i = 0; i < TEX_SLOTS; i++) {
		unsigned k = (unsigned)((h + i) % TEX_SLOTS);
		if (V.map[k].key == x) return V.map[k].tex;
		if (!V.map[k].key) {
			V.map[k].key = x;
			V.map[k].tex = upload(x, V.sampler);
			return V.map[k].tex;
		}
	}
	return NULL;   // more textures than slots: not drawn
}

// --- setup ---

static VkShaderModule shader(const uint32_t *code, size_t size)
{
	VkShaderModuleCreateInfo ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code };
	VkShaderModule m = VK_NULL_HANDLE;
	vkCreateShaderModule(V.dev, &ci, NULL, &m);
	return m;
}

static int make_swapchain(void)
{
	VkSurfaceCapabilitiesKHR caps;
	CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(V.phys, V.surface, &caps));
	uint32_t n = 0;
	vkGetPhysicalDeviceSurfaceFormatsKHR(V.phys, V.surface, &n, NULL);
	VkSurfaceFormatKHR fmts[64];
	if (n > 64) n = 64;
	vkGetPhysicalDeviceSurfaceFormatsKHR(V.phys, V.surface, &n, fmts);
	VkSurfaceFormatKHR pick = fmts[0];
	for (uint32_t i = 0; i < n; i++)   // the game is in gamma space: a UNORM swapchain, no sRGB encode
		if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM || fmts[i].format == VK_FORMAT_R8G8B8A8_UNORM) { pick = fmts[i]; break; }
	VkExtent2D ext = caps.currentExtent;
	if (ext.width == UINT32_MAX) {
		int w, h;
		SDL_GetWindowSizeInPixels(V.win, &w, &h);
		ext.width = (uint32_t)w;
		ext.height = (uint32_t)h;
	}
	if (!ext.width || !ext.height) return 1;   // minimised: try later
	uint32_t count = caps.minImageCount + 1;
	if (caps.maxImageCount && count > caps.maxImageCount) count = caps.maxImageCount;
	VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
	if (!V.vsync) {
		uint32_t pm = 0;
		VkPresentModeKHR modes[16];
		vkGetPhysicalDeviceSurfacePresentModesKHR(V.phys, V.surface, &pm, NULL);
		if (pm > 16) pm = 16;
		vkGetPhysicalDeviceSurfacePresentModesKHR(V.phys, V.surface, &pm, modes);
		for (uint32_t i = 0; i < pm; i++) if (modes[i] == VK_PRESENT_MODE_MAILBOX_KHR) mode = modes[i];
		for (uint32_t i = 0; i < pm && mode == VK_PRESENT_MODE_FIFO_KHR; i++) if (modes[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) mode = modes[i];
	}
	VkSwapchainKHR old = V.swap;
	VkSwapchainCreateInfoKHR ci = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = V.surface, .minImageCount = count,
		.imageFormat = pick.format, .imageColorSpace = pick.colorSpace, .imageExtent = ext, .imageArrayLayers = 1,
		.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
		.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = caps.currentTransform,
		.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, .presentMode = mode, .clipped = VK_TRUE, .oldSwapchain = old };
	CHECK(vkCreateSwapchainKHR(V.dev, &ci, NULL, &V.swap));
	if (old) vkDestroySwapchainKHR(V.dev, old, NULL);
	V.swap_fmt = pick.format;
	V.swap_ext = ext;
	V.swap_count = MAX_SWAP;
	vkGetSwapchainImagesKHR(V.dev, V.swap, &V.swap_count, V.swap_img);
	for (uint32_t i = 0; i < V.swap_count; i++) {
		if (V.render_done[i]) continue;
		VkSemaphoreCreateInfo si = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
		vkCreateSemaphore(V.dev, &si, NULL, &V.render_done[i]);
	}
	V.swap_stale = false;
	return 0;
}

int vk_init(SDL_Window *win, bool vsync, char *err, size_t errlen)
{
	memset(&V, 0, sizeof V);
	V.win = win;
	V.headless = !win;
	V.vsync = vsync;
	const char *exts[16];
	uint32_t next = 0;
	if (win) {
		Uint32 n = 0;
		const char *const *se = SDL_Vulkan_GetInstanceExtensions(&n);
		for (Uint32 i = 0; i < n && next < 16; i++) exts[next++] = se[i];
	}
	VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "Baby Maker Extreme",
		.pEngineName = "babymaker-native", .apiVersion = VK_API_VERSION_1_1 };
	VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
		.enabledExtensionCount = next, .ppEnabledExtensionNames = exts };
	if (vkCreateInstance(&ici, NULL, &V.inst) != VK_SUCCESS) { snprintf(err, errlen, "no Vulkan driver"); return -1; }
	if (win && !SDL_Vulkan_CreateSurface(win, V.inst, NULL, &V.surface)) { snprintf(err, errlen, "no Vulkan surface: %s", SDL_GetError()); return -1; }
	uint32_t np = 0;
	vkEnumeratePhysicalDevices(V.inst, &np, NULL);
	VkPhysicalDevice devs[16];
	if (np > 16) np = 16;
	vkEnumeratePhysicalDevices(V.inst, &np, devs);
	// Prefer a device that can present; among them a discrete GPU, then an integrated one.
	int best = -1, best_score = -1;
	for (uint32_t i = 0; i < np; i++) {
		uint32_t nq = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &nq, NULL);
		VkQueueFamilyProperties qp[16];
		if (nq > 16) nq = 16;
		vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &nq, qp);
		for (uint32_t q = 0; q < nq; q++) {
			if (!(qp[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
			VkBool32 present = VK_TRUE;
			if (V.surface) vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], q, V.surface, &present);
			if (!present) continue;
			VkPhysicalDeviceProperties pr;
			vkGetPhysicalDeviceProperties(devs[i], &pr);
			int score = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
			if (score > best_score) { best_score = score; best = (int)i; V.qfam = q; }
			break;
		}
	}
	if (best < 0) { snprintf(err, errlen, "no Vulkan device can draw here"); return -1; }
	V.phys = devs[best];
	VkPhysicalDeviceProperties pr;
	vkGetPhysicalDeviceProperties(V.phys, &pr);
	snprintf(V.device_name, sizeof V.device_name, "%s", pr.deviceName);
	VkPhysicalDeviceFeatures feat;
	vkGetPhysicalDeviceFeatures(V.phys, &feat);
	V.bc_ok = feat.textureCompressionBC;
	float prio = 1.0f;
	VkDeviceQueueCreateInfo qi = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = V.qfam, .queueCount = 1, .pQueuePriorities = &prio };
	const char *dexts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
	VkPhysicalDeviceFeatures en = { .textureCompressionBC = V.bc_ok };
	VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
		.enabledExtensionCount = V.headless ? 0 : 1, .ppEnabledExtensionNames = dexts, .pEnabledFeatures = &en };
	if (vkCreateDevice(V.phys, &dci, NULL, &V.dev) != VK_SUCCESS) { snprintf(err, errlen, "Vulkan device creation failed"); return -1; }
	vkGetDeviceQueue(V.dev, V.qfam, 0, &V.queue);

	VkCommandPoolCreateInfo pci = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = V.qfam };
	CHECK(vkCreateCommandPool(V.dev, &pci, NULL, &V.pool));
	VkDescriptorPoolSize ps = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_SETS };
	VkDescriptorPoolCreateInfo dpi = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, .maxSets = MAX_SETS, .poolSizeCount = 1, .pPoolSizes = &ps };
	CHECK(vkCreateDescriptorPool(V.dev, &dpi, NULL, &V.dpool));
	VkDescriptorSetLayoutBinding b = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL };
	VkDescriptorSetLayoutCreateInfo dli = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &b };
	CHECK(vkCreateDescriptorSetLayout(V.dev, &dli, NULL, &V.dsl));
	VkPushConstantRange pcr = { VK_SHADER_STAGE_VERTEX_BIT, 0, 8 };
	VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &V.dsl,
		.pushConstantRangeCount = 1, .pPushConstantRanges = &pcr };
	CHECK(vkCreatePipelineLayout(V.dev, &pli, NULL, &V.layout));
	VkSamplerCreateInfo sci = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR, .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.maxLod = VK_LOD_CLAMP_NONE };
	CHECK(vkCreateSampler(V.dev, &sci, NULL, &V.sampler));
	sci.addressModeU = sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;   // glTF's default, for an imported avatar
	CHECK(vkCreateSampler(V.dev, &sci, NULL, &V.repeat));

	// The game's 1280x720 image, the avatar's depth buffer and their render pass.
	VkFormatProperties fp;
	vkGetPhysicalDeviceFormatProperties(V.phys, VK_FORMAT_D32_SFLOAT, &fp);
	VkFormat dfmt = fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_D16_UNORM;
	VkAttachmentDescription att[2] = { { 0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR,
		VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
		VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL },
		{ 0, dfmt, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,   // cleared before each avatar
		VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
		VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL } };
	VkAttachmentReference ref = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, dref = { 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
	VkSubpassDescription sub = { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &ref,
		.pDepthStencilAttachment = &dref };
	const VkPipelineStageFlags dst = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	const VkAccessFlags dw = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	VkSubpassDependency dep = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | dst,
		VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | dst, VK_ACCESS_TRANSFER_READ_BIT | dw,
		VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | dw, 0 };
	VkRenderPassCreateInfo rpi = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 2, .pAttachments = att,
		.subpassCount = 1, .pSubpasses = &sub, .dependencyCount = 1, .pDependencies = &dep };
	CHECK(vkCreateRenderPass(V.dev, &rpi, NULL, &V.rpass));
	if (make_image(VK_GAME_W, VK_GAME_H, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
		&V.target, &V.target_mem, &V.target_view)
		|| make_image(VK_GAME_W, VK_GAME_H, 1, dfmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, &V.depth, &V.depth_mem, &V.depth_view)) { snprintf(err, errlen, "can't make the render target"); return -1; }
	VkImageView views[2] = { V.target_view, V.depth_view };
	VkFramebufferCreateInfo fbi = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = V.rpass, .attachmentCount = 2,
		.pAttachments = views, .width = VK_GAME_W, .height = VK_GAME_H, .layers = 1 };
	CHECK(vkCreateFramebuffer(V.dev, &fbi, NULL, &V.fb));

	// The pipeline.
	VkShaderModule vs = shader(sprite_vert_spv, sizeof sprite_vert_spv), fs = shader(sprite_frag_spv, sizeof sprite_frag_spv);
	VkPipelineShaderStageCreateInfo st[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vs, .pName = "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main" } };
	VkVertexInputBindingDescription vb = { 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX };
	VkVertexInputAttributeDescription va[3] = { { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 8 },
		{ 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16 } };
	VkPipelineVertexInputStateCreateInfo vis = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1,
		.pVertexBindingDescriptions = &vb, .vertexAttributeDescriptionCount = 3, .pVertexAttributeDescriptions = va };
	VkPipelineInputAssemblyStateCreateInfo ias = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
	VkPipelineViewportStateCreateInfo vps = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1 };
	VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_NONE, .lineWidth = 1.0f };
	VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT };
	VkPipelineColorBlendAttachmentState blend = { VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD,
		VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 0xF };
	VkPipelineColorBlendStateCreateInfo cbs = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &blend };
	VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo ds = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = dyn };
	VkPipelineDepthStencilStateCreateInfo dss = { .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };   // sprites: no depth
	VkGraphicsPipelineCreateInfo gpi = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = st,
		.pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps, .pRasterizationState = &rs,
		.pMultisampleState = &ms, .pDepthStencilState = &dss, .pColorBlendState = &cbs, .pDynamicState = &ds, .layout = V.layout, .renderPass = V.rpass };
	CHECK(vkCreateGraphicsPipelines(V.dev, VK_NULL_HANDLE, 1, &gpi, NULL, &V.pipe));
	vkDestroyShaderModule(V.dev, vs, NULL);
	vkDestroyShaderModule(V.dev, fs, NULL);

	// The avatar's: triangles in clip space, depth-tested.
	vs = shader(avatar_vert_spv, sizeof avatar_vert_spv);
	fs = shader(avatar_frag_spv, sizeof avatar_frag_spv);
	st[0].module = vs;
	st[1].module = fs;
	vb.stride = sizeof(ab_vertex);
	va[0] = (VkVertexInputAttributeDescription){ 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ab_vertex, x) };
	va[1] = (VkVertexInputAttributeDescription){ 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ab_vertex, r) };
	va[2] = (VkVertexInputAttributeDescription){ 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(ab_vertex, u) };
	dss.depthTestEnable = dss.depthWriteEnable = VK_TRUE;
	dss.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
	CHECK(vkCreateGraphicsPipelines(V.dev, VK_NULL_HANDLE, 1, &gpi, NULL, &V.avatar_pipe));
	vkDestroyShaderModule(V.dev, vs, NULL);
	vkDestroyShaderModule(V.dev, fs, NULL);

	// Quads share one index buffer; each frame has its own vertex buffer.
	uint32_t *idx;
	if (make_buffer((VkDeviceSize)MAX_QUADS * 6 * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, &V.index_buf, &V.index_mem, (void **)&idx)) return -1;
	for (uint32_t q = 0; q < MAX_QUADS; q++) {
		uint32_t b0 = q * 4;
		uint32_t *o = idx + q * 6;
		o[0] = b0; o[1] = b0 + 1; o[2] = b0 + 2; o[3] = b0 + 1; o[4] = b0 + 3; o[5] = b0 + 2;
	}
	for (int i = 0; i < FRAMES; i++) {
		VkCommandBufferAllocateInfo ai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = V.pool,
			.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
		CHECK(vkAllocateCommandBuffers(V.dev, &ai, &V.f[i].cmd));
		VkFenceCreateInfo fi = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
		CHECK(vkCreateFence(V.dev, &fi, NULL, &V.f[i].fence));
		VkSemaphoreCreateInfo si = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
		CHECK(vkCreateSemaphore(V.dev, &si, NULL, &V.f[i].acquired));
		if (make_buffer((VkDeviceSize)MAX_QUADS * 4 * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &V.f[i].vbuf, &V.f[i].vmem, (void **)&V.f[i].verts)) return -1;
	}
	if (!V.headless && make_swapchain() < 0) { snprintf(err, errlen, "can't make the swapchain"); return -1; }
	return 0;
}

const char *vk_device_name(void) { return V.device_name; }
void vk_window_resized(void) { V.swap_stale = true; }
void vk_set_vsync(bool on) { if (V.vsync != on) { V.vsync = on; V.swap_stale = true; } }

void vk_shutdown(void)
{
	if (!V.dev) return;
	vkDeviceWaitIdle(V.dev);
	VkDevice d = V.dev;
	for (GpuTexLink *l = V.all, *n; l; l = n) {
		GpuTex *g = l->tex;
		vkDestroyImageView(d, g->view, NULL);
		vkDestroyImage(d, g->image, NULL);
		vkFreeMemory(d, g->mem, NULL);
		free(g);
		n = l->next;
		free(l);
	}
	for (int i = 0; i < FRAMES; i++) {
		vkDestroyFence(d, V.f[i].fence, NULL);
		vkDestroySemaphore(d, V.f[i].acquired, NULL);
		vkDestroyBuffer(d, V.f[i].vbuf, NULL);
		vkFreeMemory(d, V.f[i].vmem, NULL);
		vkDestroyBuffer(d, V.f[i].abuf, NULL);
		vkFreeMemory(d, V.f[i].amem, NULL);
	}
	for (uint32_t i = 0; i < MAX_SWAP; i++) if (V.render_done[i]) vkDestroySemaphore(d, V.render_done[i], NULL);
	vkDestroyBuffer(d, V.index_buf, NULL);
	vkFreeMemory(d, V.index_mem, NULL);
	free(V.avatar_cpu);
	free(V.avatar_tex);
	vkDestroyPipeline(d, V.pipe, NULL);
	vkDestroyPipeline(d, V.avatar_pipe, NULL);
	vkDestroyFramebuffer(d, V.fb, NULL);
	vkDestroyImageView(d, V.target_view, NULL);
	vkDestroyImage(d, V.target, NULL);
	vkFreeMemory(d, V.target_mem, NULL);
	vkDestroyImageView(d, V.depth_view, NULL);
	vkDestroyImage(d, V.depth, NULL);
	vkFreeMemory(d, V.depth_mem, NULL);
	vkDestroyRenderPass(d, V.rpass, NULL);
	vkDestroySampler(d, V.sampler, NULL);
	vkDestroySampler(d, V.repeat, NULL);
	vkDestroyPipelineLayout(d, V.layout, NULL);
	vkDestroyDescriptorSetLayout(d, V.dsl, NULL);
	vkDestroyDescriptorPool(d, V.dpool, NULL);   // frees the sets
	vkDestroyCommandPool(d, V.pool, NULL);       // frees the command buffers
	if (V.swap) vkDestroySwapchainKHR(d, V.swap, NULL);
	vkDestroyDevice(d, NULL);
	if (V.surface) SDL_Vulkan_DestroySurface(V.inst, V.surface, NULL);
	vkDestroyInstance(V.inst, NULL);
	memset(&V, 0, sizeof V);
}

// --- frames ---

static void frame_begin(Color clear)
{
	if (V.in_frame) return;
	VkCommandBuffer cmd = V.f[V.cur].cmd;
	vkWaitForFences(V.dev, 1, &V.f[V.cur].fence, VK_TRUE, UINT64_MAX);
	vkResetCommandBuffer(cmd, 0);
	VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
	vkBeginCommandBuffer(cmd, &bi);
	VkClearValue cv = { .color = { { clear.R / 255.0f, clear.G / 255.0f, clear.B / 255.0f, clear.A / 255.0f } } };
	VkRenderPassBeginInfo rbi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = V.rpass, .framebuffer = V.fb,
		.renderArea = { { 0, 0 }, { VK_GAME_W, VK_GAME_H } }, .clearValueCount = 1, .pClearValues = &cv };
	vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
	VkViewport vp = { 0, 0, VK_GAME_W, VK_GAME_H, 0, 1 };
	VkRect2D sc = { { 0, 0 }, { VK_GAME_W, VK_GAME_H } };
	vkCmdSetViewport(cmd, 0, 1, &vp);
	vkCmdSetScissor(cmd, 0, 1, &sc);
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, V.pipe);
	float push[2] = { 2.0f / VK_GAME_W, 2.0f / VK_GAME_H };
	vkCmdPushConstants(cmd, V.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof push, push);
	VkDeviceSize zero = 0;
	vkCmdBindVertexBuffers(cmd, 0, 1, &V.f[V.cur].vbuf, &zero);
	vkCmdBindIndexBuffer(cmd, V.index_buf, 0, VK_INDEX_TYPE_UINT32);
	V.quads = 0;
	V.nbatch = 0;
	V.avatar_draws = 0;
	V.in_frame = true;
}

static void flush(void)
{
	VkCommandBuffer cmd = V.f[V.cur].cmd;
	for (int i = 0; i < V.nbatch; i++) {
		Batch *b = &V.batch[i];
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, V.layout, 0, 1, &b->tex->set, 0, NULL);
		vkCmdDrawIndexed(cmd, b->count * 6, 1, b->first * 6, 0, 0);
	}
	V.nbatch = 0;
}

static uint32_t pack(Color c) { return (uint32_t)c.R | (uint32_t)c.G << 8 | (uint32_t)c.B << 16 | (uint32_t)c.A << 24; }

// One sprite as FNA's SpriteBatch.PushSprite/GenerateVertexInfo builds it: source in texture
// space (0..1), destination size in pixels, origin normalised to the source, the flip applied to
// the texture corners only; then the batch transform (SpriteBatch puts it in the vertex shader;
// here it is applied to the four corners, the same sums in single precision).
static void quad(GpuTex *g, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh, Color c,
	float ox, float oy, float sn, float cs, int fx)
{
	if (!V.in_frame) frame_begin((Color){ 0, 0, 0, 255 });
	if (!g || V.quads >= MAX_QUADS) return;
	if (V.nbatch == MAX_BATCHES) flush();
	Batch *last = V.nbatch ? &V.batch[V.nbatch - 1] : NULL;
	if (last && last->tex == g && last->first + last->count == V.quads) last->count++;
	else V.batch[V.nbatch++] = (Batch){ g, V.quads, 1 };
	static const float cx_[4] = { 0, 1, 0, 1 }, cy_[4] = { 0, 0, 1, 1 };
	Vertex *v = V.f[V.cur].verts + V.quads * 4;
	uint32_t col = pack(c);
	const float *m = V.m;
	for (int k = 0; k < 4; k++) {
		float cornerX = (cx_[k] - ox) * dw, cornerY = (cy_[k] - oy) * dh;
		float px = (-sn * cornerY) + (cs * cornerX) + dx;
		float py = (cs * cornerY) + (sn * cornerX) + dy;
		v[k].x = px * m[0] + py * m[4] + m[12];
		v[k].y = px * m[1] + py * m[5] + m[13];
		v[k].u = cx_[k ^ (fx & 1)] * sw + sx;
		v[k].v = cy_[k ^ (fx & 2)] * sh + sy;
		v[k].rgba = col;
	}
	V.quads++;
}

void vk_clear(Color c)
{
	if (!V.in_frame) { frame_begin(c); return; }
	flush();
	VkClearAttachment ca = { VK_IMAGE_ASPECT_COLOR_BIT, 0, { .color = { { c.R / 255.0f, c.G / 255.0f, c.B / 255.0f, c.A / 255.0f } } } };
	VkClearRect cr = { { { 0, 0 }, { VK_GAME_W, VK_GAME_H } }, 0, 1 };
	vkCmdClearAttachments(V.f[V.cur].cmd, 1, &ca, 1, &cr);
}

void vk_begin(const float m[16]) { memcpy(V.m, m, sizeof V.m); }
void vk_end(void) {}   // Deferred: the sprites draw in the order given, which they already do

static float sin_f(float r) { return r != 0.0f ? (float)sin((double)r) : 0.0f; }
static float cos_f(float r) { return r != 0.0f ? (float)cos((double)r) : 1.0f; }

// SpriteBatch.Draw(texture, position, source, color, rotation, origin, Vector2 scale, effects, depth)
void vk_sprite(const XnbTexture *t, Vector2 pos, const Rectangle *src, Color c, float rot, Vector2 origin, Vector2 scale, int fx)
{
	GpuTex *g = gpu_tex(t);
	if (!g) return;
	float tw = (float)t->width, th = (float)t->height;
	float sx = 0, sy = 0, sw = 1, sh = 1, dw = scale.X, dh = scale.Y;
	if (src) {
		sx = (float)src->X / tw;
		sy = (float)src->Y / th;
		float w = fabsf((float)src->Width) > 1.1920929e-07f ? fabsf((float)src->Width) : 1.1920929e-07f;
		float h = fabsf((float)src->Height) > 1.1920929e-07f ? fabsf((float)src->Height) : 1.1920929e-07f;
		sw = (src->Width < 0 ? -w : w) / tw;
		sh = (src->Height < 0 ? -h : h) / th;
		dw *= (float)src->Width;
		dh *= (float)src->Height;
	} else {
		dw *= tw;
		dh *= th;
	}
	quad(g, sx, sy, sw, sh, pos.X, pos.Y, dw, dh, c, origin.X / sw / tw, origin.Y / sh / th, sin_f(rot), cos_f(rot), fx & 3);
}

// DrawString as FNA lays it out: each glyph a sprite from the font sheet, its origin moved back by
// the pen position plus the glyph's cropping offset. The game's strings are ASCII.
void vk_text(const XnbFont *f, const char *text, Vector2 pos, Color c, float rot, Vector2 origin, Vector2 scale, int fx)
{
	GpuTex *g = gpu_tex(&f->tex);
	if (!g || !text) return;
	float tw = (float)f->tex.width, th = (float)f->tex.height;
	float pen_x = 0.0f, pen_y = 0.0f, sn = sin_f(rot), cs = cos_f(rot);
	bool first = true;
	for (const unsigned char *s = (const unsigned char *)text; *s; s++) {
		if (*s == '\r') continue;
		if (*s == '\n') { pen_x = 0.0f; pen_y += (float)f->line_spacing; first = true; continue; }
		int i = assets_glyph(f, *s);
		if (i < 0) continue;
		const float *k = f->kern[i];
		if (first) { pen_x += fabsf(k[0]); first = false; }
		else pen_x += f->spacing + k[0];
		XnbRect gl = f->glyph[i], cr = f->crop[i];
		float ox = origin.X - (pen_x + (float)cr.x), oy = origin.Y - (pen_y + (float)cr.y);
		if (gl.w && gl.h) {
			float sw = (float)gl.w / tw, sh = (float)gl.h / th;
			quad(g, (float)gl.x / tw, (float)gl.y / th, sw, sh, pos.X, pos.Y, (float)gl.w * scale.X, (float)gl.h * scale.Y, c,
				ox / sw / tw, oy / sh / th, sn, cs, fx & 3);
		}
		pen_x += k[1] + k[2];
	}
}

// --- the avatar ---

// RGBA8 -> a texture with its smaller levels (box filter).
static GpuTex *rgba_tex(const uint8_t *rgba, int w, int h)
{
	enum { LEVELS = sizeof ((XnbTexture *)0)->data / sizeof ((XnbTexture *)0)->data[0] };
	XnbTexture x = { .width = w, .height = h, .format = XNB_COLOR };
	uint8_t *lv[LEVELS] = { 0 };
	for (int l = 0; l < LEVELS; l++) {
		int lw = w >> l > 1 ? w >> l : 1, lh = h >> l > 1 ? h >> l : 1;
		lv[l] = malloc((size_t)lw * lh * 4);
		if (!lv[l]) break;
		if (!l) for (size_t i = 0; i < (size_t)w * h; i++) {   // Color is B, G, R, A
			lv[0][i * 4] = rgba[i * 4 + 2]; lv[0][i * 4 + 1] = rgba[i * 4 + 1]; lv[0][i * 4 + 2] = rgba[i * 4]; lv[0][i * 4 + 3] = rgba[i * 4 + 3];
		} else {
			int pw = w >> (l - 1) > 1 ? w >> (l - 1) : 1, ph = h >> (l - 1) > 1 ? h >> (l - 1) : 1;
			for (int y = 0; y < lh; y++) for (int i = 0; i < lw; i++) for (int c = 0; c < 4; c++) {
				int x0 = i * 2 < pw ? i * 2 : pw - 1, x1 = x0 + 1 < pw ? x0 + 1 : x0, y0 = y * 2 < ph ? y * 2 : ph - 1, y1 = y0 + 1 < ph ? y0 + 1 : y0;
				const uint8_t *p = lv[l - 1];
				lv[l][(y * lw + i) * 4 + c] = (uint8_t)((p[(y0 * pw + x0) * 4 + c] + p[(y0 * pw + x1) * 4 + c] + p[(y1 * pw + x0) * 4 + c] + p[(y1 * pw + x1) * 4 + c] + 2) / 4);
			}
		}
		x.data[l] = lv[l];
		x.size[l] = (uint32_t)lw * (uint32_t)lh * 4;
		x.levels = l + 1;
		if (lw == 1 && lh == 1) break;
	}
	GpuTex *g = x.levels ? upload(&x, V.repeat) : NULL;
	for (int l = 0; l < LEVELS; l++) free(lv[l]);
	return g;
}

int vk_avatar_load(ab_avatar *a)
{
	V.avatar = NULL;
	if (V.avatar_tex || V.avatar_cpu) vkDeviceWaitIdle(V.dev);
	for (int i = 0; V.avatar_tex && i < V.avatar_ntex; i++) gpu_tex_free(V.avatar_tex[i]);
	free(V.avatar_tex);
	free(V.avatar_cpu);
	V.avatar_tex = NULL;
	V.avatar_cpu = NULL;
	for (int i = 0; i < FRAMES; i++) {
		vkDestroyBuffer(V.dev, V.f[i].abuf, NULL);
		vkFreeMemory(V.dev, V.f[i].amem, NULL);
		V.f[i].abuf = VK_NULL_HANDLE;
		V.f[i].amem = VK_NULL_HANDLE;
	}
	if (!a) return 0;
	static const uint8_t white[4] = { 255, 255, 255, 255 };
	if (!V.white) V.white = rgba_tex(white, 1, 1);
	V.avatar_ntex = ab_avatar_texture_count(a);
	V.avatar_tex = calloc((size_t)V.avatar_ntex + 1, sizeof *V.avatar_tex);
	V.avatar_max = ab_avatar_draw(a, NULL, NULL, NULL, NULL, NULL, 0);
	V.avatar_cpu = malloc(V.avatar_max * sizeof(ab_vertex));
	if (!V.white || !V.avatar_tex || !V.avatar_cpu) return -1;
	VkPhysicalDeviceProperties pr;
	vkGetPhysicalDeviceProperties(V.phys, &pr);
	for (int i = 0; i < V.avatar_ntex; i++) {
		int w, h;
		const uint8_t *px = ab_avatar_texture(a, i, &w, &h);
		if (px && (uint32_t)w <= pr.limits.maxImageDimension2D && (uint32_t)h <= pr.limits.maxImageDimension2D) V.avatar_tex[i] = rgba_tex(px, w, h);
	}
	for (int i = 0; i < FRAMES; i++)
		if (make_buffer((VkDeviceSize)V.avatar_max * AVATAR_DRAWS * sizeof(ab_vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, &V.f[i].abuf,
			&V.f[i].amem, (void **)&V.f[i].averts)) return -1;
	V.avatar = a;
	return 0;
}

void vk_avatar(const AvatarHandler *h)
{
	if (!V.avatar || V.avatar_draws == AVATAR_DRAWS) return;
	if (!V.in_frame) frame_begin((Color){ 0, 0, 0, 255 });
	flush();   // the sprites so far go under it
	size_t n = ab_avatar_draw(V.avatar, (const float *)h->bones, (const float *)&h->world, (const float *)&h->view,
		(const float *)&h->projection, V.avatar_cpu, V.avatar_max);
	uint32_t base = (uint32_t)(V.avatar_max * (size_t)V.avatar_draws++);
	memcpy(V.f[V.cur].averts + base, V.avatar_cpu, n * sizeof(ab_vertex));
	VkCommandBuffer cmd = V.f[V.cur].cmd;
	VkClearAttachment ca = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, { .depthStencil = { 1.0f, 0 } } };
	VkClearRect cr = { { { 0, 0 }, { VK_GAME_W, VK_GAME_H } }, 0, 1 };
	vkCmdClearAttachments(cmd, 1, &ca, 1, &cr);
	VkDeviceSize zero = 0;
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, V.avatar_pipe);
	vkCmdBindVertexBuffers(cmd, 0, 1, &V.f[V.cur].abuf, &zero);
	for (size_t i = 0, e; i < n; i = e) {
		int t = V.avatar_cpu[i].texture;
		for (e = i + 3; e < n && V.avatar_cpu[e].texture == t; e += 3) {}
		GpuTex *g = t >= 0 && t < V.avatar_ntex && V.avatar_tex[t] ? V.avatar_tex[t] : V.white;
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, V.layout, 0, 1, &g->set, 0, NULL);
		vkCmdDraw(cmd, (uint32_t)((e < n ? e : n) - i), 1, base + (uint32_t)i, 0);
	}
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, V.pipe);
	vkCmdBindVertexBuffers(cmd, 0, 1, &V.f[V.cur].vbuf, &zero);
}

void vk_frame_end(void)
{
	if (!V.in_frame) frame_begin((Color){ 0, 0, 0, 255 });
	flush();
	VkCommandBuffer cmd = V.f[V.cur].cmd;
	vkCmdEndRenderPass(cmd);   // the target is now TRANSFER_SRC
	uint32_t img = UINT32_MAX;
	VkSemaphore wait = VK_NULL_HANDLE;
	if (!V.headless) {
		if (V.swap_stale) { vkDeviceWaitIdle(V.dev); make_swapchain(); }
		VkResult r = V.swap_stale ? VK_ERROR_OUT_OF_DATE_KHR
			: vkAcquireNextImageKHR(V.dev, V.swap, UINT64_MAX, V.f[V.cur].acquired, VK_NULL_HANDLE, &img);
		if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) {
			if (r == VK_SUBOPTIMAL_KHR) V.swap_stale = true;
			wait = V.f[V.cur].acquired;
			VkImage si = V.swap_img[img];
			barrier(cmd, si, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
				VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
			VkClearColorValue black = { { 0, 0, 0, 1 } };
			VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			vkCmdClearColorImage(cmd, si, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
			// Fit 16:9 in the window, centred (black bars where the shapes differ).
			int32_t ww = (int32_t)V.swap_ext.width, wh = (int32_t)V.swap_ext.height;
			int32_t dw = ww, dh = ww * VK_GAME_H / VK_GAME_W;
			if (dh > wh) { dh = wh; dw = wh * VK_GAME_W / VK_GAME_H; }
			int32_t dx = (ww - dw) / 2, dy = (wh - dh) / 2;
			VkImageBlit bl = { { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { { 0, 0, 0 }, { VK_GAME_W, VK_GAME_H, 1 } },
				{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { { dx, dy, 0 }, { dx + dw, dy + dh, 1 } } };
			vkCmdBlitImage(cmd, V.target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, si, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
			barrier(cmd, si, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0,
				VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
		} else {
			V.swap_stale = true;
			img = UINT32_MAX;
		}
	}
	vkEndCommandBuffer(cmd);
	VkPipelineStageFlags ws = VK_PIPELINE_STAGE_TRANSFER_BIT;
	VkSemaphore signal = img != UINT32_MAX ? V.render_done[img] : VK_NULL_HANDLE;
	VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = wait ? 1 : 0, .pWaitSemaphores = &wait,
		.pWaitDstStageMask = &ws, .commandBufferCount = 1, .pCommandBuffers = &cmd,
		.signalSemaphoreCount = signal ? 1 : 0, .pSignalSemaphores = &signal };
	vkResetFences(V.dev, 1, &V.f[V.cur].fence);
	vkQueueSubmit(V.queue, 1, &si, V.f[V.cur].fence);
	if (img != UINT32_MAX) {
		VkPresentInfoKHR pi = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &signal,
			.swapchainCount = 1, .pSwapchains = &V.swap, .pImageIndices = &img };
		VkResult r = vkQueuePresentKHR(V.queue, &pi);
		if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) V.swap_stale = true;
	}
	V.cur = (V.cur + 1) % FRAMES;
	V.in_frame = false;
}

void vk_snapshot(void)
{
	vkDeviceWaitIdle(V.dev);
	GpuTex *g = V.snap;
	if (!g) {
		g = calloc(1, sizeof *g);
		if (!g) return;
		track(g);
		if (make_image(VK_GAME_W, VK_GAME_H, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
			&g->image, &g->mem, &g->view)) { gpu_tex_free(g); return; }
		// The frame's alpha is whatever blending left there: read it as 1.
		vkDestroyImageView(V.dev, g->view, NULL);
		g->view = VK_NULL_HANDLE;
		VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = g->image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
			.format = VK_FORMAT_R8G8B8A8_UNORM, .components.a = VK_COMPONENT_SWIZZLE_ONE,
			.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 } };
		if (vkCreateImageView(V.dev, &vi, NULL, &g->view) != VK_SUCCESS || !(g->set = make_set(g->view, V.sampler))) { gpu_tex_free(g); return; }
		V.snap = g;
	}
	VkCommandBuffer cmd = one_shot_begin();
	barrier(cmd, g->image, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
	VkImageCopy c = { { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 },
		{ VK_GAME_W, VK_GAME_H, 1 } };
	vkCmdCopyImage(cmd, V.target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
	barrier(cmd, g->image, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
		VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
	one_shot_end(cmd);
}

void vk_draw_snapshot(Color tint) { quad(V.snap, 0, 0, 1, 1, 0, 0, VK_GAME_W, VK_GAME_H, tint, 0, 0, 0, 1, 0); }

int vk_read_frame(uint8_t *rgba)
{
	vkDeviceWaitIdle(V.dev);
	VkBuffer b;
	VkDeviceMemory m;
	void *map;
	if (make_buffer((VkDeviceSize)VK_GAME_W * VK_GAME_H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &b, &m, &map)) return -1;
	VkCommandBuffer cmd = one_shot_begin();
	VkBufferImageCopy c = { .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, .imageExtent = { VK_GAME_W, VK_GAME_H, 1 } };
	vkCmdCopyImageToBuffer(cmd, V.target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b, 1, &c);
	one_shot_end(cmd);
	memcpy(rgba, map, (size_t)VK_GAME_W * VK_GAME_H * 4);
	vkDestroyBuffer(V.dev, b, NULL);
	vkFreeMemory(V.dev, m, NULL);
	return 0;
}
