#!/usr/bin/env python3
"""Host regression test for Switch 2 USB multi-LUN selection.
Runs the actual CBW/attach logic with a fake USB transport; no console required.
"""
from pathlib import Path
import subprocess
import tempfile

src = (Path(__file__).resolve().parents[1] / "source/usb/usbms.c").read_text()
commands = src[src.index("static int command_part("):src.index("/* take bytes into out,")]
attach = src[src.index("static bool form_ok("):src.index("int usbms_set_transfer(")]
harness = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
typedef uint64_t u64;
#define HS_PAGE 4096
#define HS_MAX_URB 4
#define HS_CBW_LEN 31
#define HS_CSW_LEN 13
#define CSW_SIGNATURE 0x53425355
#define USBMS_NO_DRIVE -2
typedef struct {u32 id; u16 vid,pid; u8 speed,interface_number; u16 in_mps;} HsDrive;
static struct {
    u16 vid,pid,in_max_packet; u8 speed;
    u32 urb_size,urbs,block_size,block_count,commands;
    char vendor[9],product[17];
} g_info;
static u32 g_tag=1, g_bound_data;
static u8 g_lun;
static bool g_ready;
static int g_lock;
static int populated, max_unit, get_max_calls, last_lun, command_code;
static int failed_lun, descriptor_sense, detached;
static u8 cbw[31], data[4096];
static void mutexLock(int *m) {(void)m;}
static void mutexUnlock(int *m) {(void)m;}
static void sec_cache_invalidate(void) {}
static void svcSleepThread(u64 ticks) {(void)ticks;}
static void hs_logf(const char *fmt, ...) {(void)fmt;}
static void fail(const char *msg) {(void)msg;}
static u32 rd32le(const u8 *p) {
    return (u32)p[0] | (u32)p[1]<<8 | (u32)p[2]<<16 | (u32)p[3]<<24;
}
static u32 rd32be(const u8 *p) {
    return (u32)p[0]<<24 | (u32)p[1]<<16 | (u32)p[2]<<8 | p[3];
}
static int hs_attach(u32 size,HsDrive *d) {
    (void)size; *d=(HsDrive){.vid=0x05e3,.pid=0x0764,.interface_number=3};
    return 0;
}
static void hs_detach(void) {detached++;}
static int hs_max_lun(u8 ifnum,u8 *max_lun) {
    assert(ifnum==3); get_max_calls++;
    if (max_unit<0) return -1;
    *max_lun=(u8)max_unit; return 0;
}
static int hs_send(const void *p,u32 n) {
    assert(n==31); memcpy(cbw,p,n); last_lun=cbw[13]; command_code=cbw[15];
    return (command_code==0 && last_lun==failed_lun) ? -1 : 0;
}
static int hs_receive(u32 size,u32 urbs,u32 *got) {
    memset(data,0,sizeof(data)); *got=size*urbs;
    if (command_code==0x03) {
        if(descriptor_sense){data[0]=0x72;data[1]=2;data[2]=0x3a;}
        else{data[0]=0x70;data[2]=2;data[12]=0x3a;}
    } else if(command_code==0x25) {
        assert(last_lun==populated);
        data[3]=99; data[6]=2; /* last block=99, sector=512 */
    }
    return 0;
}
static const u8 *hs_in_data(void) {return data;}
static int hs_receive_csw(u8 *csw) {
    memset(csw,0,13); csw[0]=0x55;csw[1]=0x53;csw[2]=0x42;csw[3]=0x53;
    memcpy(csw+4,cbw+4,4);
    csw[12]=(command_code==0 && populated!=last_lun);
    return 0;
}
'''
cases = r'''
static void reset(int slot,int max) {
    populated=slot; max_unit=max; get_max_calls=0; failed_lun=-1;
    descriptor_sense=0; detached=0;
}
int main(void) {
    reset(0,3);
    assert(usbms_attach(4096,4)==0 && g_lun==0 && get_max_calls==0);
    reset(1,2);
    assert(usbms_attach(4096,4)==0 && g_lun==1 && get_max_calls==1);
    const u8 read[10]={0x28}; u8 sector[512];
    assert(command(read,10,512,sector)==0 && last_lun==1);
    reset(3,3); descriptor_sense=1;
    assert(usbms_attach(4096,4)==0 && g_lun==3 && get_max_calls==1);
    reset(-1,3);
    assert(usbms_attach(4096,4)!=0 && !g_ready && detached==1);
    reset(-1,-1);
    assert(usbms_attach(4096,4)!=0 && get_max_calls==1 && detached==1);
    reset(2,3); failed_lun=1;
    assert(usbms_attach(4096,4)!=0 && last_lun==1 && detached==1);
    reset(0,3);
    assert(usbms_attach(4096,4)==0 && g_lun==0 && get_max_calls==0);
    puts("USB multi-LUN regression tests passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as work:
    c = Path(work) / "test.c"
    exe = Path(work) / "test"
    c.write_text(harness + commands + attach + cases)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    str(c), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
