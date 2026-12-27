#!/usr/bin/env python3
"""Exercise the actual modified svc.c helpers with a fake IPC service.
Usage: python3 loader/tests/gpu_lease_test.py
"""
from pathlib import Path
import tempfile, subprocess, sys
source_path=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/"runtime"/"svc.c"; source=source_path.read_text()
helpers=source.split('/* Experimental and per-title opt-in',1)[1].split('\n#endif',1)[0]
helpers='/* Experimental and per-title opt-in'+helpers
preamble=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdarg.h>
typedef uint64_t u64; typedef uint32_t u32; typedef uint8_t u8;
typedef struct {u64 addr,size;u32 attr,type,perm;} MemoryInfo;
static u32 event_result, event_ready_on_sleep;
static u32 svcWaitSynchronizationSingle(u32 h,u64 timeout){return event_result;}
#define CUR_PROCESS_HANDLE 0
static u32 rd32(const u8*p){u32 v; memcpy(&v,p,4);return v;}
static u64 rd64(const u8*p){u64 v; memcpy(&v,p,8);return v;}
static void put32(u8*p,u32 v){memcpy(p,&v,4);}
static u8 msg[0x20], req[0x20];
static unsigned calls, sleeps, sleep_total, response[8], errors[8], types[8], devs[8];
static void nx2_spin_lock(u32 *p){assert(!*p);*p=1;}
static void nx2_spin_unlock(u32 *p){assert(*p);*p=0;}
static void nx2_log(const char *fmt,...){(void)fmt;}
static int svcGetInfo(u64*p,u32 a,u32 b,u32 c){*p=0;return 0;}
static unsigned query_mode,query_calls;
static int svcQueryMemory(MemoryInfo*p,u32*q,u64 address){
  query_calls++;
  p->attr=0x68;p->type=5;p->perm=3;p->addr=address;p->size=0x2000;
  if(query_mode && address>=0x3000){
    if(query_mode==2)p->attr=0x20;
    if(query_mode==3)p->perm=1;
    if(query_mode==4)p->type=4;
    if(query_mode==5)return 0xbeef;
    if(query_mode==6)p->addr+=0x1000;
    if(query_mode==7)p->size=0;
  }
  return 0;
}
static void svcSleepThread(u64 n){sleeps++;sleep_total+=n;if(event_ready_on_sleep)event_result=0;}
static u32 svcSendSyncRequest(u32 h){
  unsigned i=calls++;
  assert(i<8 && h==77 && rd32(msg)==0x75 && rd32(msg+24)==0);
  assert(rd64(msg+8)==rd64(req+8) && rd64(msg+16)==rd64(req+16));
  devs[i]=rd32(msg+28);
  put32(msg,types[i]);put32(msg+4,2);put32(msg+8,response[i]);put32(msg+12,0x1234);
  return errors[i];
}
'''
tests=r'''
static void reset(void){
  calls=sleeps=sleep_total=query_calls=0;
  for(int i=0;i<8;i++){response[i]=0x200f3;errors[i]=0;types[i]=0x75;devs[i]=99;}
  memset(req,0,sizeof(req));put32(req,0x77);put32(req+8,0x1000);put32(req+16,0x1fff);req[24]=2;put32(req+28,1);
}
int main(void){
  // Original path does not sleep, share, or update experimental history.
  reset(); assert(!gpu_create_legacy(msg,req,77,0)); assert(calls==2 && sleeps==0 && gpu_history_created==0);
  reset(); response[1]=0; assert(gpu_create_legacy(msg,req,77,0)); assert(calls==2 && devs[1]==0 && gpu_history_created==0);

  // First attempt success, unchanged fast path.
  reset();response[0]=0;
  assert(gpu_create_retry(msg,req,77,0));assert(calls==1&&sleeps==0&&devs[0]==2&&rd32(msg+12)==0x1234);
  assert(gpu_history_created==1&&!gpu_history[0].retired);
  gpu_history_destroy(77,0x1234);assert(gpu_history[0].retired);
  // Original fallback to device 0 still works immediately.
  reset();response[1]=0;
  assert(gpu_create_retry(msg,req,77,0));assert(calls==2&&sleeps==0&&devs[1]==0);
  // Exact double rejection, then original-device success on retry.
  reset();response[2]=0;
  assert(gpu_create_retry(msg,req,77,0));assert(calls==3&&sleeps==1&&sleep_total==2000000&&devs[2]==2);
  // Exact repeated rejection, bounded to 8 calls / 52 ms.
  reset();assert(!gpu_create_retry(msg,req,77,0));assert(calls==8&&sleeps==3&&sleep_total==52000000);
  // Unrelated service or kernel errors do not trigger timed retries.
  reset();response[1]=0x2f3;assert(!gpu_create_retry(msg,req,77,0));assert(calls==2&&sleeps==0);
  reset();errors[0]=5;assert(!gpu_create_retry(msg,req,77,0));assert(calls==2&&sleeps==0);
  reset();types[1]=0x77;assert(!gpu_create_retry(msg,req,77,0));assert(calls==2&&sleeps==0);
  // A later non-target error stops recovery; no fabricated success.
  reset();response[3]=0x123;assert(!gpu_create_retry(msg,req,77,0));assert(calls==4&&sleeps==1);
  assert(gpu_history_created==3);
  gpu_history_destroy(77,0x9999);assert(gpu_history_unknown==1);
  // Newest matching live record is retired, not earlier records.
  gpu_history_destroy(77,0x1234);assert(gpu_history[2].retired&&!gpu_history[1].retired);
  gpu_history_destroy(77,0x1234);assert(gpu_history[1].retired);
  gpu_history_report(0x1000,0x1fff);
  // Enable the experiment with two known events and a prior real release.
  nx2_gpu_shared=1;
  gpu_event_tags[1]=2; gpu_events[1]=101;
  gpu_event_tags[2]=3; gpu_events[2]=102;
  reset(); response[0]=0;
  assert(gpu_create_retry(msg,req,77,0));
  gpu_lease_note(77,0x1235,0x4000,0x4fff,2,2,1,2);
  gpu_lease_destroyed(77,0x1235);
  GpuLease *live=gpu_lease_find(77,0x1234);
  assert(live && live->refs==1);
  reset();
  assert(gpu_create_retry(msg,req,77,0));
  assert(calls==2 && sleeps==0 && rd32(msg+12)==0x1234 && live->refs==2);
  // Intermediate releases cannot trigger the real destroy path.
  put32(msg,0x78);put32(msg+4,1);put32(msg+8,0x2f3);
  event_result=1;
  assert(gpu_lease_release(msg,77,0x1234,2)==-1 && live->refs==2 && rd32(msg+8)==0x2f3);
  event_result=0;
  assert(gpu_lease_release(msg,77,0x1234,3)==-1 && live->refs==2);
  assert(gpu_lease_release(msg,77,0x1234,2)==1 && live->refs==1 && rd32(msg+8)==0);
  assert(gpu_lease_release(msg,77,0x1234,2)==0);
  // Reject wrong session, partial overlap, flags, event, unconfirmed event, and disabled opt-in.
  assert(!gpu_lease_exact(78,0x1000,0x1fff,2,1));
  assert(!gpu_lease_exact(77,0x1000,0x2fff,2,1));
  assert(!gpu_lease_exact(77,0x1000,0x1fff,0,1));
  assert(!gpu_lease_exact(77,0x1000,0x1fff,2,2));
  live->device=0;
  assert(!gpu_lease_exact(77,0x1000,0x1fff,2,1));
  live->device=2;
  live->refs=8;
  assert(!gpu_lease_exact(77,0x1000,0x1fff,2,1));
  live->refs=1;
  reset(); event_result=1;
  assert(!gpu_create_retry(msg,req,77,0) && calls==8 && live->refs==1);
  event_result=0; gpu_event_tags[1]=0; reset();
  assert(!gpu_create_retry(msg,req,77,0) && live->refs==1);
  gpu_event_tags[1]=2;
  gpu_lease_note(77,0x1236,0x1000,0x2fff,2,2,1,2);
  assert(!gpu_lease_exact(77,0x1000,0x1fff,2,1));
  gpu_lease_destroyed(77,0x1236);
  assert(gpu_lease_exact(77,0x1000,0x1fff,2,1)==live);
  nx2_gpu_shared=0;reset();
  assert(!gpu_create_retry(msg,req,77,0) && live->refs==1);
  nx2_gpu_shared=1;
  gpu_lease_destroyed(77,0x1234);
  assert(!gpu_lease_find(77,0x1234));
  reset(); assert(!gpu_create_retry(msg,req,77,0));
  // Tombstone reused on a new actual service grant.
  reset();response[0]=0; assert(gpu_create_retry(msg,req,77,0));
  assert(gpu_lease_find(77,0x1234)->refs==1);
  // Reproduce GPU5's single-block limitation with a live 48 KiB lease.
  gpu_lease_destroyed(77,0x1234);
  reset();put32(req+16,0xcfff);response[0]=0;
  assert(gpu_create_retry(msg,req,77,0));
  live=gpu_lease_find(77,0x1234);
  reset();put32(req+16,0xcfff);query_mode=1;
  assert(gpu_create_retry(msg,req,77,0));
  assert(query_calls==6 && calls==2 && live->refs==2);
  put32(msg,0x78);put32(msg+4,1);put32(msg+8,0x2f3);
  assert(gpu_lease_release(msg,77,0x1234,2)==1 && live->refs==1);
  // Any later block with wrong attr, permissions, type, query failure,
  // gap, or zero size preserves the original refusal.
  for (unsigned mode=2;mode<=7;++mode){
      reset();put32(req+16,0xcfff);query_mode=mode;
      assert(!gpu_create_retry(msg,req,77,0) && calls==8 && live->refs==1);
  }
  // Retry event readiness without inventing/signaling an event.
  reset();put32(req+16,0xcfff);query_mode=1;
  event_result=1;event_ready_on_sleep=1;
  assert(gpu_create_retry(msg,req,77,0) && calls==4 && sleeps==1 && live->refs==2);
  event_ready_on_sleep=0;
  put32(msg,0x78);put32(msg+4,1);put32(msg+8,0x2f3);
  assert(gpu_lease_release(msg,77,0x1234,2)==1);
  gpu_lease_destroyed(77,0x1234);
  // Report first disable reason and never re-enable a disabled registry.
  gpu_lease_destroyed(77,0xffff);
  assert(gpu_lease_disabled==4);
  gpu_lease_disable(5);
  assert(gpu_lease_disabled==4);
  puts("PASS: Full 48 KiB range verified across six blocks; later invalid blocks, gaps, failed queries and zero size rejected; event revalidated within bounded retries; disable reason preserved.");
  puts("PASS: Exact-only sharing, confirmed events, reference release, ambiguous overlap rejection, opt-out, physical retirement.");
  puts("PASS: original success and device fallback; exact-result retry/recovery; timeout and unrelated errors; create/destroy history.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/'test.c'; p.write_text(preamble+helpers+tests)
    exe=p.with_suffix('')
    subprocess.run(['cc','-std=c11','-O2','-I',str(source_path.parent),str(p),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
