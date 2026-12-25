/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    What an application costs, measured from inside its process, whatever it is (macOS, Metal) : a library loaded
    with DYLD_INSERT_LIBRARIES, see run.py. Prints each second

        PROBE t=<s> frames=<given to the window> late=<n> max=<ms between two> cpu=<ms> gpu=<ms> mem=<MB>
              textures=<made> compiled=<pipelines and libraries> blocked=<ms of it on the main thread>

    gpu : the time the GPU had at least one command buffer of the process to run (they can overlap). late : more
    than 1.5 times the median interval.
*/
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <mach/mach.h>
#include <objc/runtime.h>
#include <sys/resource.h>

static NSLock *g_Lock;
static double g_Frames[4096], g_Gpu[65536][2], g_Blocked;
static int g_FrameCount, g_GpuCount, g_Textures, g_Compiled;

static double Now(void)
{
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e6;
}

static void Replace(Class c, SEL s, id (^make)(IMP))
{
    Method m = class_getInstanceMethod(c, s);

    if (!m) {
        return;
    }

    IMP imp = imp_implementationWithBlock(make(method_getImplementation(m)));

    if (!class_addMethod(c, s, imp, method_getTypeEncoding(m))) {
        method_setImplementation(m, imp);
    }
}

static void Compiled(double start)
{
    [g_Lock lock];
    g_Compiled++;
    g_Blocked += [NSThread isMainThread] ? Now() - start : 0;
    [g_Lock unlock];
}

static int Compare(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;

    return x < y ? -1 : x > y;
}

static void Report(double start)
{
    static double cpuBefore, lastFrame;
    static double deltas[4096];
    struct rusage usage;
    task_vm_info_data_t vm;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;

    getrusage(RUSAGE_SELF, &usage);
    task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vm, &count);

    double cpu = (usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) * 1e3 + (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e3;

    [g_Lock lock];

    int n = 0, late = 0;
    double gpu = 0, end = 0;

    for (int i = 0; i < g_FrameCount; i++) {
        if (lastFrame) {
            deltas[n++] = g_Frames[i] - lastFrame;
        }
        lastFrame = g_Frames[i];
    }

    qsort(deltas, n, sizeof(double), Compare);
    for (int i = 0; i < n; i++) {
        late += deltas[i] > deltas[n / 2] * 1.5;
    }

    qsort(g_Gpu, g_GpuCount, sizeof(g_Gpu[0]), Compare);
    for (int i = 0; i < g_GpuCount; i++) {
        double from = MAX(g_Gpu[i][0], end);

        gpu += MAX(g_Gpu[i][1] - from, 0);
        end = MAX(end, g_Gpu[i][1]);
    }

    fprintf(stderr, "PROBE t=%.1f frames=%d late=%d max=%.1f cpu=%.1f gpu=%.2f mem=%.0f textures=%d compiled=%d blocked=%.1f\n",
            (Now() - start) / 1e3, g_FrameCount, late, n ? deltas[n - 1] : 0, cpu - cpuBefore, gpu * 1e3,
            vm.phys_footprint / 1048576., g_Textures, g_Compiled, g_Blocked);
    cpuBefore    = cpu;
    g_FrameCount = g_GpuCount = g_Textures = g_Compiled = 0;
    g_Blocked = 0;
    [g_Lock unlock];
}

__attribute__((constructor)) static void Start(void)
{
    @autoreleasepool {
        g_Lock = [NSLock new];

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        Class c              = object_getClass(device);
        SEL texture          = @selector(newTextureWithDescriptor:);
        SEL library          = @selector(newLibraryWithSource:options:error:);
        SEL pipeline         = @selector(newRenderPipelineStateWithDescriptor:error:);

        Replace(c, texture, ^id(IMP o) {
            return ^id(id s, id d) {
                [g_Lock lock];
                g_Textures++;
                [g_Lock unlock];
                return ((id(*)(id, SEL, id))o)(s, texture, d);
            };
        });
        Replace(c, library, ^id(IMP o) {
            return ^id(id s, id source, id options, NSError **e) {
                double t = Now();
                id r     = ((id(*)(id, SEL, id, id, NSError **))o)(s, library, source, options, e);

                Compiled(t);
                return r;
            };
        });
        Replace(c, pipeline, ^id(IMP o) {
            return ^id(id s, id d, NSError **e) {
                double t = Now();
                id r     = ((id(*)(id, SEL, id, NSError **))o)(s, pipeline, d, e);

                Compiled(t);
                return r;
            };
        });

        SEL commit = @selector(commit);

        Replace(object_getClass([[device newCommandQueue] commandBuffer]), commit, ^id(IMP o) {
            return ^void(id<MTLCommandBuffer> b) {
                [b addCompletedHandler:^(id<MTLCommandBuffer> done) {
                    [g_Lock lock];
                    if (g_GpuCount < 65536 && done.GPUEndTime > done.GPUStartTime) {
                        g_Gpu[g_GpuCount][0]   = done.GPUStartTime;
                        g_Gpu[g_GpuCount++][1] = done.GPUEndTime;
                    }
                    [g_Lock unlock];
                }];
                ((void (*)(id, SEL))o)(b, commit);
            };
        });

        SEL contents = @selector(setContents:);

        Replace([CALayer class], contents, ^id(IMP o) {
            return ^void(id s, id image) {
                if (image && CFGetTypeID((__bridge CFTypeRef)image) == IOSurfaceGetTypeID()) {
                    [g_Lock lock];
                    if (g_FrameCount < 4096) {
                        g_Frames[g_FrameCount++] = Now();
                    }
                    [g_Lock unlock];
                }
                ((void (*)(id, SEL, id))o)(s, contents, image);
            };
        });

        double start            = Now();
        dispatch_queue_t queue  = dispatch_queue_create("probe", dispatch_queue_attr_make_with_qos_class(NULL, QOS_CLASS_USER_INITIATED, 0));
        dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, queue);

        dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), NSEC_PER_SEC, NSEC_PER_MSEC);
        dispatch_source_set_event_handler(timer, ^{ Report(start); });
        dispatch_resume(timer);
        /* Kept until the end of the process */
        CFBridgingRetain(timer);
    }
}
