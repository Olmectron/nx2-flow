#!/usr/bin/env python3
"""Host test of the actual edited loader's late binding helper.
Usage: python3 loader/tests/late_cache_test.py
"""
from pathlib import Path
import subprocess,tempfile,sys
runtime=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/"runtime"
source=(runtime/'loader.c').read_text()
ro=(runtime/'ro.c').read_text()
begin=source.index('static uint64_t late_ro_generation = 1;')
end=source.index('\n// <folder>/peek:',begin)
helpers=source[begin:end]
assert 'void *call_target = plt[i].is_late ? late_resolve(i) : plt[i].target;' in source
assert 'if (plt_on && !plt[i].is_late && plt[i].slot' in source
assert 'plt[plt_count].is_late = 1;' in source
assert 'if (!result && a) nx2_late_ro_changed(1, rd8(a));' in ro
assert 'if (!result && a) nx2_late_ro_changed(0, a1);' in ro
preamble=r'''
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include "late_cache.h"
typedef uint64_t u64;
typedef uint32_t u32;
enum { Perm_X=4 };
typedef struct {u32 perm;} MemoryInfo;
static unsigned lookups, queries, change_during_lookup, crashed;
static uintptr_t current;
static int executable=1;
static jmp_buf failure;
static struct {const char *name; Nx2LateCache late;} plt[2];
static void *manual_lookup;
static int manual_lookup_two_args;
static void nx2_log(const char *fmt,...) {(void)fmt;}
static void nx2_crash(const char *s) {(void)s;crashed++;}
static void nx2_exit(void) __attribute__((noreturn));
static void nx2_exit(void) {longjmp(failure,1);}
static void nx2_late_ro_changed(int loaded,u64 addr);
static void *nx2_symbol(const char *name) {
    (void)name;lookups++;
    if(change_during_lookup) {
        change_during_lookup=0;
        uintptr_t stale=current;
        current=0x109ed200;
        nx2_late_ro_changed(1,0x109ed000);
        return (void*)stale;
    }
    return (void*)current;
}
static int svcQueryMemory(MemoryInfo *m,u32 *p,u64 v) {
    (void)p;(void)v;
    queries++;
    m->perm=executable?Perm_X:0;
    return 0;
}
#define R_FAILED(x) ((x)!=0)
#define __SWITCH2__ 1
'''.replace('static void nx2_late_ro_changed(int loaded,u64 addr);','void nx2_late_ro_changed(int loaded,u64 addr);')
tests=r'''
int main(void) {
    plt[0].name="fighter_mario";
    plt[1].name="fighter_kirby";
    current=0x2189e100;
    assert((uintptr_t)late_resolve(0)==current && lookups==1 && queries==1);
    // Calls within one generation use the cache, never repeat SDK lookup.
    for(int i=0;i<20;i++) assert((uintptr_t)late_resolve(0)==current);
    assert(lookups==1 && queries==1);
    // Real pattern from user's controlled test: same module loaded at new address.
    nx2_late_ro_changed(0,0x2189e000);
    current=0x21210100;
    nx2_late_ro_changed(1,0x21210000);
    assert((uintptr_t)late_resolve(0)==current && lookups==2 && queries==2);
    assert(plt[0].late.target==current && plt[0].late.generation==late_ro_generation);
    // Race: generation changes while lookup is in progress. Do not cache old pointer.
    nx2_late_ro_changed(0,0x21210000);
    current=0x21757100;
    change_during_lookup=1;
    assert((uintptr_t)late_resolve(1)==0x109ed200 && lookups==4);
    assert(plt[1].late.target==0x109ed200);
    // A stale/nonexecutable pointer must never become a callable target.
    nx2_late_ro_changed(0,0x109ed000);
    executable=0;
    if(setjmp(failure)==0) {late_resolve(1);assert(!"expected safe exit");}
    assert(crashed==1 && plt[1].late.generation!=late_ro_generation);
    // Protect against a publisher using an old generation.
    uintptr_t prev=0;
    assert(!nx2_late_publish(&plt[0].late,&late_ro_generation,1,0x1000,&prev));
    puts("PASS: same-generation cache; real reload address change; generation-change lookup race; non-executable rejection; stale publication rejected; static GOT guard and successful RO event hooks verified.");
}
'''
with tempfile.TemporaryDirectory() as td:
    path=Path(td)/'test.c'
    path.write_text(preamble+helpers+tests)
    exe=path.with_suffix('')
    subprocess.run(['cc','-std=c11','-O2','-I',str(runtime),str(path),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
