// SPDX-License-Identifier: GPL-2.0-or-later
//
// Fanatic Renderer - protótipo técnico Vulkan (headless, sem janela).
//
// O que valida: instância/dispositivo Vulkan 1.0, render pass, pipeline gráfico,
// desenho INSTANCIADO (dados por instância em um segundo buffer de vértices),
// leitura do resultado (readback) e conferência de pixels.
// O que NÃO valida: janela/swapchain, Android, desempenho em GPU real, shaders PBR,
// descritores/texturas, sincronização entre quadros, integração com IRenderDevice.
//
// Uso: fr_vk_proto <tri.vert.spv> <tri.frag.spv> [saida.ppm]
// Retorna 0 se todas as conferências de pixel passarem.

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#define VK_CHECK(call) \
  do { \
    VkResult r_ = (call); \
    if (r_ != VK_SUCCESS) { \
      std::fprintf(stderr, "Vulkan falhou (%d) em %s:%d: %s\n", (int)r_, __FILE__, __LINE__, #call); \
      std::exit(2); \
    } \
  } while (0)

static const uint32_t W = 256, H = 256;

static std::vector<uint32_t> load_spv(const char *path)
{
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "Não consegui abrir %s\n", path);
    std::exit(2);
  }
  std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::vector<uint32_t> words((bytes.size() + 3) / 4);
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return words;
}

static uint32_t find_memory(const VkPhysicalDeviceMemoryProperties &mp, uint32_t type_bits, VkMemoryPropertyFlags want)
{
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
    if ((type_bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) {
      return i;
    }
  }
  std::fprintf(stderr, "Sem tipo de memória adequado\n");
  std::exit(2);
}

struct Buffer {
  VkBuffer buf = VK_NULL_HANDLE;
  VkDeviceMemory mem = VK_NULL_HANDLE;
};

static Buffer make_buffer(VkDevice dev, const VkPhysicalDeviceMemoryProperties &mp, VkDeviceSize size,
                          VkBufferUsageFlags usage, VkMemoryPropertyFlags props)
{
  Buffer b;
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size = size;
  ci.usage = usage;
  ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VK_CHECK(vkCreateBuffer(dev, &ci, nullptr, &b.buf));
  VkMemoryRequirements req;
  vkGetBufferMemoryRequirements(dev, b.buf, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  ai.memoryTypeIndex = find_memory(mp, req.memoryTypeBits, props);
  VK_CHECK(vkAllocateMemory(dev, &ai, nullptr, &b.mem));
  VK_CHECK(vkBindBufferMemory(dev, b.buf, b.mem, 0));
  return b;
}

struct Instance {
  float offset[2];
  float scale;
  float color[3];
};

int main(int argc, char **argv)
{
  if (argc < 3) {
    std::fprintf(stderr, "uso: %s tri.vert.spv tri.frag.spv [saida.ppm]\n", argv[0]);
    return 2;
  }

  /* ---- Instância e dispositivo (Vulkan 1.0: máxima compatibilidade, inclusive Android) ---- */
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "fanatic_vk_proto";
  app.apiVersion = VK_API_VERSION_1_0;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VkInstance inst;
  VK_CHECK(vkCreateInstance(&ici, nullptr, &inst));

  uint32_t n = 0;
  VK_CHECK(vkEnumeratePhysicalDevices(inst, &n, nullptr));
  if (n == 0) {
    std::fprintf(stderr, "Nenhum dispositivo Vulkan\n");
    return 2;
  }
  std::vector<VkPhysicalDevice> pds(n);
  VK_CHECK(vkEnumeratePhysicalDevices(inst, &n, pds.data()));
  VkPhysicalDevice pd = pds[0];
  for (VkPhysicalDevice d : pds) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
      pd = d;
      break;
    }
  }
  VkPhysicalDeviceProperties props;
  vkGetPhysicalDeviceProperties(pd, &props);
  const char *type_names[] = {"OTHER", "INTEGRATED_GPU", "DISCRETE_GPU", "VIRTUAL_GPU", "CPU"};
  std::printf("Dispositivo: %s (tipo %s, Vulkan %u.%u.%u)\n", props.deviceName,
              props.deviceType < 5 ? type_names[props.deviceType] : "?",
              VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
              VK_VERSION_PATCH(props.apiVersion));

  uint32_t qn = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, nullptr);
  std::vector<VkQueueFamilyProperties> qf(qn);
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, qf.data());
  uint32_t family = UINT32_MAX;
  for (uint32_t i = 0; i < qn; i++) {
    if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
      family = i;
      break;
    }
  }
  if (family == UINT32_MAX) {
    std::fprintf(stderr, "Sem fila gráfica\n");
    return 2;
  }
  float prio = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = family;
  qci.queueCount = 1;
  qci.pQueuePriorities = &prio;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;
  VkDevice dev;
  VK_CHECK(vkCreateDevice(pd, &dci, nullptr, &dev));
  VkQueue queue;
  vkGetDeviceQueue(dev, family, 0, &queue);
  VkPhysicalDeviceMemoryProperties mp;
  vkGetPhysicalDeviceMemoryProperties(pd, &mp);

  /* ---- Imagem de cor offscreen ---- */
  VkImageCreateInfo imgci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  imgci.imageType = VK_IMAGE_TYPE_2D;
  imgci.format = VK_FORMAT_R8G8B8A8_UNORM;
  imgci.extent = {W, H, 1};
  imgci.mipLevels = 1;
  imgci.arrayLayers = 1;
  imgci.samples = VK_SAMPLE_COUNT_1_BIT;
  imgci.tiling = VK_IMAGE_TILING_OPTIMAL;
  imgci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  imgci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  imgci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkImage image;
  VK_CHECK(vkCreateImage(dev, &imgci, nullptr, &image));
  VkMemoryRequirements ireq;
  vkGetImageMemoryRequirements(dev, image, &ireq);
  VkMemoryAllocateInfo iai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  iai.allocationSize = ireq.size;
  iai.memoryTypeIndex = find_memory(mp, ireq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VkDeviceMemory imem;
  VK_CHECK(vkAllocateMemory(dev, &iai, nullptr, &imem));
  VK_CHECK(vkBindImageMemory(dev, image, imem, 0));
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = imgci.format;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkImageView view;
  VK_CHECK(vkCreateImageView(dev, &vci, nullptr, &view));

  /* ---- Render pass e framebuffer ---- */
  VkAttachmentDescription att{};
  att.format = imgci.format;
  att.samples = VK_SAMPLE_COUNT_1_BIT;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  VkAttachmentReference cref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  VkSubpassDescription sub{};
  sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  sub.colorAttachmentCount = 1;
  sub.pColorAttachments = &cref;
  VkSubpassDependency deps[2]{};
  deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
  deps[0].dstSubpass = 0;
  deps[0].srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
  deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  deps[1].srcSubpass = 0;
  deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
  deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  deps[1].dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
  deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  deps[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  VkRenderPassCreateInfo rpci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
  rpci.attachmentCount = 1;
  rpci.pAttachments = &att;
  rpci.subpassCount = 1;
  rpci.pSubpasses = &sub;
  rpci.dependencyCount = 2;
  rpci.pDependencies = deps;
  VkRenderPass rp;
  VK_CHECK(vkCreateRenderPass(dev, &rpci, nullptr, &rp));
  VkFramebufferCreateInfo fci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
  fci.renderPass = rp;
  fci.attachmentCount = 1;
  fci.pAttachments = &view;
  fci.width = W;
  fci.height = H;
  fci.layers = 1;
  VkFramebuffer fb;
  VK_CHECK(vkCreateFramebuffer(dev, &fci, nullptr, &fb));

  /* ---- Shaders e pipeline ---- */
  auto make_module = [&](const char *path) {
    std::vector<uint32_t> code = load_spv(path);
    VkShaderModuleCreateInfo sci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    sci.codeSize = code.size() * 4;
    sci.pCode = code.data();
    VkShaderModule m;
    VK_CHECK(vkCreateShaderModule(dev, &sci, nullptr, &m));
    return m;
  };
  VkShaderModule vs = make_module(argv[1]), fs = make_module(argv[2]);
  VkPipelineShaderStageCreateInfo stages[2]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = vs;
  stages[0].pName = "main";
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = fs;
  stages[1].pName = "main";

  VkVertexInputBindingDescription binds[2] = {
      {0, sizeof(float) * 2, VK_VERTEX_INPUT_RATE_VERTEX},
      {1, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE}};
  VkVertexInputAttributeDescription attrs[4] = {
      {0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
      {1, 1, VK_FORMAT_R32G32_SFLOAT, offsetof(Instance, offset)},
      {2, 1, VK_FORMAT_R32_SFLOAT, offsetof(Instance, scale)},
      {3, 1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, color)}};
  VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  vin.vertexBindingDescriptionCount = 2;
  vin.pVertexBindingDescriptions = binds;
  vin.vertexAttributeDescriptionCount = 4;
  vin.pVertexAttributeDescriptions = attrs;
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
  VkViewport vp{0, 0, (float)W, (float)H, 0.0f, 1.0f};
  VkRect2D sc{{0, 0}, {W, H}};
  VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vps.viewportCount = 1;
  vps.pViewports = &vp;
  vps.scissorCount = 1;
  vps.pScissors = &sc;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState cba{};
  cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                       VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &cba;
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  VkPipelineLayout layout;
  VK_CHECK(vkCreatePipelineLayout(dev, &plci, nullptr, &layout));
  VkGraphicsPipelineCreateInfo gpci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  gpci.stageCount = 2;
  gpci.pStages = stages;
  gpci.pVertexInputState = &vin;
  gpci.pInputAssemblyState = &ia;
  gpci.pViewportState = &vps;
  gpci.pRasterizationState = &rs;
  gpci.pMultisampleState = &ms;
  gpci.pColorBlendState = &cb;
  gpci.layout = layout;
  gpci.renderPass = rp;
  VkPipeline pipeline;
  VK_CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline));

  /* ---- Dados: quad (strip) + 1 instância grande + 16 pequenas ---- */
  const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
  std::vector<Instance> inst_data;
  inst_data.push_back({{0, 0}, 0.5f, {1, 0, 0}}); /* instância 0: quadrado vermelho central */
  for (int i = 0; i < 16; i++) {
    const int ix = i % 4, iy = i / 4;
    inst_data.push_back({{-0.9f + 0.6f * ix, -0.9f + 0.6f * iy}, 0.08f, {0, 1, i / 15.0f}});
  }
  const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  Buffer vb = make_buffer(dev, mp, sizeof(quad), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host);
  Buffer ib = make_buffer(dev, mp, inst_data.size() * sizeof(Instance), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host);
  Buffer rb = make_buffer(dev, mp, (VkDeviceSize)W * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, host);
  void *p;
  VK_CHECK(vkMapMemory(dev, vb.mem, 0, VK_WHOLE_SIZE, 0, &p));
  std::memcpy(p, quad, sizeof(quad));
  vkUnmapMemory(dev, vb.mem);
  VK_CHECK(vkMapMemory(dev, ib.mem, 0, VK_WHOLE_SIZE, 0, &p));
  std::memcpy(p, inst_data.data(), inst_data.size() * sizeof(Instance));
  vkUnmapMemory(dev, ib.mem);

  /* ---- Gravação e envio ---- */
  VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cpci.queueFamilyIndex = family;
  VkCommandPool pool;
  VK_CHECK(vkCreateCommandPool(dev, &cpci, nullptr, &pool));
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1;
  VkCommandBuffer cmd;
  VK_CHECK(vkAllocateCommandBuffers(dev, &cbai, &cmd));
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
  VkClearValue clear;
  clear.color = {{0.1f, 0.2f, 0.3f, 1.0f}};
  VkRenderPassBeginInfo rpbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  rpbi.renderPass = rp;
  rpbi.framebuffer = fb;
  rpbi.renderArea = {{0, 0}, {W, H}};
  rpbi.clearValueCount = 1;
  rpbi.pClearValues = &clear;
  vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
  VkBuffer vbs[2] = {vb.buf, ib.buf};
  VkDeviceSize offs[2] = {0, 0};
  vkCmdBindVertexBuffers(cmd, 0, 2, vbs, offs);
  vkCmdDraw(cmd, 4, 1, 0, 0);   /* draw call 1: 1 instância (o quadrado grande) */
  vkCmdDraw(cmd, 4, 16, 0, 1);  /* draw call 2: 16 instâncias em UMA chamada (instancing) */
  vkCmdEndRenderPass(cmd);
  VkBufferImageCopy region{};
  region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  region.imageExtent = {W, H, 1};
  vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buf, 1, &region);
  VkBufferMemoryBarrier bmb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  bmb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  bmb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  bmb.srcQueueFamilyIndex = bmb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  bmb.buffer = rb.buf;
  bmb.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &bmb, 0, nullptr);
  VK_CHECK(vkEndCommandBuffer(cmd));

  VkFenceCreateInfo fenci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence;
  VK_CHECK(vkCreateFence(dev, &fenci, nullptr, &fence));
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd;
  VK_CHECK(vkQueueSubmit(queue, 1, &si, fence));
  VK_CHECK(vkWaitForFences(dev, 1, &fence, VK_TRUE, 10ull * 1000 * 1000 * 1000));

  /* ---- Conferência de pixels ---- */
  VK_CHECK(vkMapMemory(dev, rb.mem, 0, VK_WHOLE_SIZE, 0, &p));
  const uint8_t *px = static_cast<const uint8_t *>(p);
  auto at = [&](int x, int y, int c) { return (int)px[((size_t)y * W + x) * 4 + c]; };
  int failures = 0, checks = 0;
  auto expect = [&](const char *what, int x, int y, int r, int g, int b) {
    checks++;
    const bool ok = std::abs(at(x, y, 0) - r) <= 1 && std::abs(at(x, y, 1) - g) <= 1 &&
                    std::abs(at(x, y, 2) - b) <= 1 && at(x, y, 3) == 255;
    if (!ok) {
      failures++;
    }
    std::printf("  [%s] %-28s pixel(%3d,%3d) = (%3d,%3d,%3d)  esperado (%3d,%3d,%3d)\n", ok ? "ok" : "FALHOU", what,
                x, y, at(x, y, 0), at(x, y, 1), at(x, y, 2), r, g, b);
  };
  expect("fundo (clear) canto 0,0", 0, 0, 26, 51, 77);
  expect("fundo canto 255,255", 255, 255, 26, 51, 77);
  expect("fundo borda esquerda", 0, 128, 26, 51, 77);
  expect("quadrado vermelho (centro)", 128, 128, 255, 0, 0);
  expect("instancia 0 (verde)", 12, 12, 0, 255, 0);
  expect("instancia 15 (ciano)", 243, 243, 0, 255, 255);
  expect("instancia 5 sobre o vermelho", 89, 89, 0, 255, 85);
  int red = 0;
  for (uint32_t y = 0; y < H; y++) {
    for (uint32_t x = 0; x < W; x++) {
      red += (at(x, y, 0) == 255 && at(x, y, 1) == 0 && at(x, y, 2) == 0);
    }
  }
  checks++;
  const bool red_ok = red > 14000 && red < 16400;
  if (!red_ok) {
    failures++;
  }
  std::printf("  [%s] pixels vermelhos: %d (esperado ~14700, faixa 14000..16400)\n", red_ok ? "ok" : "FALHOU", red);

  if (argc > 3) {
    std::ofstream o(argv[3], std::ios::binary);
    o << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < (size_t)W * H; i++) {
      o.write(reinterpret_cast<const char *>(&px[i * 4]), 3);
    }
  }
  vkUnmapMemory(dev, rb.mem);

  /* ---- Limpeza ---- */
  vkDestroyFence(dev, fence, nullptr);
  vkDestroyCommandPool(dev, pool, nullptr);
  vkDestroyPipeline(dev, pipeline, nullptr);
  vkDestroyPipelineLayout(dev, layout, nullptr);
  vkDestroyShaderModule(dev, vs, nullptr);
  vkDestroyShaderModule(dev, fs, nullptr);
  for (Buffer *b : {&vb, &ib, &rb}) {
    vkDestroyBuffer(dev, b->buf, nullptr);
    vkFreeMemory(dev, b->mem, nullptr);
  }
  vkDestroyFramebuffer(dev, fb, nullptr);
  vkDestroyRenderPass(dev, rp, nullptr);
  vkDestroyImageView(dev, view, nullptr);
  vkDestroyImage(dev, image, nullptr);
  vkFreeMemory(dev, imem, nullptr);
  vkDestroyDevice(dev, nullptr);
  vkDestroyInstance(inst, nullptr);

  std::printf("%s: %d conferências, %d falhas (2 draw calls, 17 instâncias)\n", failures ? "FALHOU" : "OK", checks,
              failures);
  return failures ? 1 : 0;
}
