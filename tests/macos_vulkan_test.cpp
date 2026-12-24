// Exercise the SDK's Vulkan loader and MoltenVK without a window or guest image.
#include <vulkan/vulkan.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

static bool CheckGraphicsQueue(VkPhysicalDevice gpu) {
  VkPhysicalDeviceProperties properties{};
  vkGetPhysicalDeviceProperties(gpu, &properties);
  std::printf("Vulkan device: %s\n", properties.deviceName);

  uint32_t count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
  std::vector<VkQueueFamilyProperties> families(count);
  vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());
  for (uint32_t i = 0; i < count; ++i) {
    if (!(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue_info.queueFamilyIndex = i;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;
    // MoltenVK exposes the mandatory portability subset device extension.
    const char* extension = "VK_KHR_portability_subset";
    VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue_info;
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = &extension;
    VkDevice device{};
    const auto result = vkCreateDevice(gpu, &info, nullptr, &device);
    if (result != VK_SUCCESS) {
      std::fprintf(stderr, "vkCreateDevice failed (%d)\n", result);
      continue;
    }
    VkQueue queue{};
    vkGetDeviceQueue(device, i, 0, &queue);
    const auto status = vkQueueWaitIdle(queue);
    vkDestroyDevice(device, nullptr);
    if (status == VK_SUCCESS) return true;
  }
  return false;
}

int main() {
  if (std::getenv("PVZ_SKIP_VULKAN_TEST")) return 77;
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_1;
  const char* extension = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
  VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  info.pApplicationInfo = &app;
  info.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
  info.enabledExtensionCount = 1;
  info.ppEnabledExtensionNames = &extension;
  VkInstance instance{};
  auto result = vkCreateInstance(&info, nullptr, &instance);
  if (result != VK_SUCCESS) {
    std::fprintf(stderr, "vkCreateInstance failed (%d)\n", result);
    return 1;
  }

  uint32_t count = 0;
  result = vkEnumeratePhysicalDevices(instance, &count, nullptr);
  bool ok = false;
  if (result == VK_SUCCESS && count) {
    std::vector<VkPhysicalDevice> devices(count);
    result = vkEnumeratePhysicalDevices(instance, &count, devices.data());
    if (result == VK_SUCCESS) {
      for (uint32_t i = 0; i < count && !ok; ++i) ok = CheckGraphicsQueue(devices[i]);
    }
  }
  vkDestroyInstance(instance, nullptr);
  if (!ok) std::fprintf(stderr, "No usable MoltenVK graphics queue (enumeration %d)\n", result);
  return ok ? 0 : 1;
}
