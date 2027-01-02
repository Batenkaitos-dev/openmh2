/*
 * The graphics cards of this computer, for the launcher's row "Graphics card": the names Vulkan gives, in its order (mh2gs_card.h). The renderer looks
 * for the chosen name itself when it starts (mh2gs_config.card). Vulkan's loader is opened by name and let go again: mh2 links no graphics library.
 */
#include <stdlib.h>

#include "gpu.h"
#include "mh2host.h"

#if __has_include(<vulkan/vulkan_core.h>)
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#define HAVE_VULKAN 1
#endif

static struct {
    SDL_Thread *th;
    SDL_AtomicInt done;
    int asked;
    GpuList list;
} sGpu;

#ifdef HAVE_VULKAN
#ifdef _WIN32
#define VULKAN_LIB "vulkan-1.dll"
#else
#define VULKAN_LIB "libvulkan.so.1"
#endif

/* The cards of INST that a renderer could use: Vulkan 1.1 and up, and no program that draws on the processor. */
static void list_cards(GpuList *out, VkInstance inst, PFN_vkEnumeratePhysicalDevices enumerate, PFN_vkGetPhysicalDeviceProperties properties)
{
    uint32_t n = 0;
    if (enumerate(inst, &n, NULL) != VK_SUCCESS || !n)
        return;
    VkPhysicalDevice *dev = calloc(n, sizeof(*dev));
    VkPhysicalDeviceProperties *p = calloc(n, sizeof(*p));
    const char **name = calloc(n, sizeof(*name));
    if (dev && p && name && enumerate(inst, &n, dev) >= VK_SUCCESS) {
        for (uint32_t i = 0; i < n; i++) {
            properties(dev[i], &p[i]);
            name[i] = p[i].deviceName;
        }
        for (uint32_t i = 0; i < n && out->n < GPU_MAX; i++)
            if (p[i].deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU && p[i].apiVersion >= VK_API_VERSION_1_1)
                mh2gs_card_name(out->name[out->n++], name, (int)i);
    }
    free(dev);
    free(p);
    free(name);
}

static void ask(GpuList *out)
{
    SDL_SharedObject *lib = SDL_LoadObject(VULKAN_LIB);
    if (!lib)
        return;
    PFN_vkGetInstanceProcAddr proc = (PFN_vkGetInstanceProcAddr)SDL_LoadFunction(lib, "vkGetInstanceProcAddr");
    PFN_vkCreateInstance create = proc ? (PFN_vkCreateInstance)proc(NULL, "vkCreateInstance") : NULL;
    const VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "openmh2", .apiVersion = VK_API_VERSION_1_1};
    const VkInstanceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance inst = NULL;
    if (create && create(&info, NULL, &inst) == VK_SUCCESS) {
        PFN_vkEnumeratePhysicalDevices enumerate = (PFN_vkEnumeratePhysicalDevices)proc(inst, "vkEnumeratePhysicalDevices");
        PFN_vkGetPhysicalDeviceProperties properties = (PFN_vkGetPhysicalDeviceProperties)proc(inst, "vkGetPhysicalDeviceProperties");
        PFN_vkDestroyInstance destroy = (PFN_vkDestroyInstance)proc(inst, "vkDestroyInstance");
        if (enumerate && properties)
            list_cards(out, inst, enumerate, properties);
        if (destroy)
            destroy(inst, NULL);
    }
    SDL_UnloadObject(lib);
}
#else
static void ask(GpuList *out)
{
    (void)out;   /* a host built without a renderer has no card to choose */
}
#endif

static int SDLCALL ask_thread(void *ud)
{
    (void)ud;
    ask(&sGpu.list);
    SDL_SetAtomicInt(&sGpu.done, 1);
    return 0;
}

int gpu_cards(GpuList *out)
{
    memset(out, 0, sizeof(*out));
    if (!sGpu.asked) {
        sGpu.asked = 1;
        sGpu.th = SDL_CreateThread(ask_thread, "graphics cards", NULL);
        if (!sGpu.th)
            ask_thread(NULL);
    }
    if (!SDL_GetAtomicInt(&sGpu.done))
        return 0;
    *out = sGpu.list;
    return 1;
}

void gpu_cards_end(void)
{
    if (sGpu.th)
        SDL_WaitThread(sGpu.th, NULL);
    sGpu.th = NULL;
}

