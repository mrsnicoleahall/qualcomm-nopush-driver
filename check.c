// Runs on the device (adb shell, then ./nopush-check ./vulkan.adreno-nopush.so): compares the driver behind the shim with the system driver. Exit code 0 = only push descriptors are gone.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
struct dev { uint32_t tag, version; void* module; uint64_t reserved[12]; void* close; PFN_vkEnumerateInstanceExtensionProperties e; PFN_vkCreateInstance ci; PFN_vkGetInstanceProcAddr gipa; };
struct mod { uint32_t tag; uint16_t a, b; const char *id, *name, *author; struct { int (*open)(struct mod*, const char*, struct dev**); }* methods; };
static VkExtensionProperties ext[2][400];
static uint32_t n[2];
static int look(int k, struct mod* m) {
    struct dev* d = 0; if (!m || m->methods->open(m, "vk0", &d) || !d) return 1;
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance in = 0; if (d->ci(&ici, 0, &in)) return 2;
    PFN_vkEnumeratePhysicalDevices ep = (void*)d->gipa(in, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties gp = (void*)d->gipa(in, "vkGetPhysicalDeviceProperties");
    PFN_vkEnumerateDeviceExtensionProperties ee = (void*)d->gipa(in, "vkEnumerateDeviceExtensionProperties");
    uint32_t c = 1; VkPhysicalDevice g = 0; if (ep(in, &c, &g) < 0 || !g) return 3;
    VkPhysicalDeviceProperties p; gp(g, &p);
    uint32_t count = 0; if (ee(g, 0, &count, 0)) return 4;
    n[k] = count; if (ee(g, 0, &n[k], ext[k]) || n[k] != count) return 5;
    uint32_t few = 3; VkExtensionProperties three[3]; if (ee(g, 0, &few, three) != VK_INCOMPLETE || few != 3) return 6;
    printf("%s: %s, driver %u.%u.%u, %u extensions\n", k ? "with the fix" : "as it is", p.deviceName, VK_VERSION_MAJOR(p.driverVersion), VK_VERSION_MINOR(p.driverVersion), VK_VERSION_PATCH(p.driverVersion), n[k]);
    return 0;
}
static int has(int k, const char* s) { for (uint32_t i = 0; i < n[k]; i++) if (!strcmp(ext[k][i].extensionName, s)) return 1; return 0; }
int main(int c, char** v) {
    (void)c; void* sup = dlopen("libvndksupport.so", RTLD_NOW); void* (*load)(const char*, int) = (void*)dlsym(sup, "android_load_sphal_library");
    void* real = load("vulkan.adreno.so", RTLD_NOW); void* shim = dlopen(v[1], RTLD_NOW);
    if (!real || !shim) { printf("load: %s\n", dlerror()); return 9; }
    int r = look(0, dlsym(real, "HMI")); if (r) { printf("real driver: step %d\n", r); return r; }
    r = look(1, dlsym(shim, "HMI")); if (r) { printf("fix: step %d\n", r); return 10 + r; }
    int bad = has(1, "VK_KHR_push_descriptor") || !has(0, "VK_KHR_push_descriptor");
    for (uint32_t i = 0; i < n[0]; i++) if (!has(1, ext[0][i].extensionName)) { printf("hidden: %s\n", ext[0][i].extensionName); bad |= strcmp(ext[0][i].extensionName, "VK_KHR_push_descriptor") != 0; }
    puts(bad ? "NOT OK" : "OK"); return bad;
}
