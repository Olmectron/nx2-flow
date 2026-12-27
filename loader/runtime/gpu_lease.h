/* Experimental: track real GPU service IDs, never manufacture IDs.
 * Caller serializes worker requests and owns lifecycle. */
#ifndef NX2_GPU_LEASE_H
#define NX2_GPU_LEASE_H
#define GPU_LEASE_COUNT 16384u
typedef struct {
    u64 lo, hi;
    u32 session, id, flags, device, event, header, refs, state, shared;
} GpuLease;
static GpuLease gpu_leases[GPU_LEASE_COUNT];
static u32 gpu_lease_worker, gpu_lease_disabled, gpu_lease_release_seen;
/* Keep the first disable reason: subsequent requests can still release
 * existing shared leases, but no new alias is admitted. */
static void gpu_lease_disable(u32 reason) {
    if (!gpu_lease_disabled) {
        gpu_lease_disabled=reason;
        nx2_log("[gpu-share] new sharing disabled, reason %u\n",(u64)reason);
    }
}

static u32 gpu_lease_slot(u32 h, u32 id) {
    return ((id * 2654435761u) ^ (h * 2246822519u)) & (GPU_LEASE_COUNT - 1);
}
static GpuLease *gpu_lease_find(u32 h, u32 id) {
    u32 at = gpu_lease_slot(h,id);
    for (u32 i=0; i<GPU_LEASE_COUNT; ++i) {
        GpuLease *p = &gpu_leases[(at+i)&(GPU_LEASE_COUNT-1)];
        if (!p->state) break;
        if (p->state==1 && p->session==h && p->id==id) return p;
    }
    return 0;
}
static void gpu_lease_note(u32 h, u32 id, u64 lo, u64 hi, u32 flags, u32 device, u32 event, u32 header) {
    if (!gpu_lease_worker) gpu_lease_worker=h;
    if (gpu_lease_disabled || h!=gpu_lease_worker || !id || lo>hi || gpu_lease_find(h,id)) {
        gpu_lease_disable(1); // invalid/conflicting grant or unexpected worker
        return;
    }
    u32 at=gpu_lease_slot(h,id);
    for (u32 i=0; i<GPU_LEASE_COUNT; ++i) {
        GpuLease *p=&gpu_leases[(at+i)&(GPU_LEASE_COUNT-1)];
        if (p->state!=1) {
            *p=(GpuLease){lo,hi,h,id,flags,device,event,header,1,1,0};
            return;
        }
    }
    gpu_lease_disable(2); // table full
}
static GpuLease *gpu_lease_exact(u32 h, u64 lo, u64 hi, u32 flags, u32 event) {
    if (gpu_lease_disabled || !gpu_lease_release_seen || h!=gpu_lease_worker ||
        flags!=2 || event!=1 || lo>hi || (lo&0xfff) || (hi&0xfff)!=0xfff) {
        nx2_log("[gpu-share] lease rejected: disabled %u, prior release %u, worker %x (request %x), flags %x, event %u\n",
                (u64)gpu_lease_disabled,(u64)gpu_lease_release_seen,(u64)gpu_lease_worker,(u64)h,(u64)flags,(u64)event);
        return 0;
    }
    GpuLease *found=0;
    for (u32 i=0; i<GPU_LEASE_COUNT; ++i) {
        GpuLease *p=&gpu_leases[i];
        if (p->state!=1 || p->lo>hi || p->hi<lo) continue;
        if (found || p->session!=h || p->lo!=lo || p->hi!=hi || p->flags!=flags ||
            p->device!=2 || p->event!=event || p->header!=2 || p->refs>=8 || !p->id) {
            nx2_log("[gpu-share] lease rejected: ambiguous/ineligible live id %x [%x,%x] device %u flags %x event %u header %x refs %u; prior match %x\n",
                    (u64)p->id,p->lo,p->hi,(u64)p->device,(u64)p->flags,(u64)p->event,(u64)p->header,(u64)p->refs,(u64)(found?found->id:0));
            return 0;
        }
        found=p;
    }
    if (!found) nx2_log("[gpu-share] lease rejected: no live matching record\n");
    return found;
}
static void gpu_lease_destroyed(u32 h,u32 id) {
    GpuLease *p=gpu_lease_find(h,id);
    if (p) {
        if (p->refs!=1) gpu_lease_disable(3);
        p->state=2;
    } else if (h==gpu_lease_worker) {
        nx2_log("[gpu-share] untracked physical destroy: id %x\n",(u64)id);
        gpu_lease_disable(4);
    }
    if (h==gpu_lease_worker) gpu_lease_release_seen=1;
}
#endif
