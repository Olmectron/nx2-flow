#include "../runtime/vp9_memory.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned remote(uint8_t *m, int special) {
    memset(m,0,256);
    nx2_vp9_put(m,226);
    nx2_vp9_put(m+4,4u|(special>=0?0x80000000u:0));
    unsigned at=8;
    if (special>=0) {
        nx2_vp9_put(m+8,(uint32_t)special);
        at=12+8*(special&1)+4*(((special>>1)&15)+((special>>5)&15));
    }
    nx2_vp9_put(m+at,1); nx2_vp9_put(m+at+4,3);
    nx2_vp9_put(m+at+8,3); nx2_vp9_put(m+at+12,1);
    return at;
}
int main(void) {
    uint8_t m[256];
    for (int s=-1; s<=3; s++) {
        unsigned at=remote(m,s);
        assert(nx2_vp9_remote_init(m,sizeof m));
        assert(!nx2_vp9_remote_init(m,at+15));
        nx2_vp9_put(m+at,0); /* H264 */
        assert(!nx2_vp9_remote_init(m,sizeof m));
    }
    remote(m,32); assert(!nx2_vp9_remote_init(m,sizeof m)); /* move handle */
    remote(m,4); assert(!nx2_vp9_remote_init(m,sizeof m)); /* two copy handles */
    remote(m,2); nx2_vp9_put(m,226|(1u<<20)); assert(!nx2_vp9_remote_init(m,sizeof m)); /* alias */
    assert(!nx2_vp9_transfer_init(m,39,0x1234));
    assert(!nx2_vp9_transfer_init(m,sizeof m,0));
    assert(nx2_vp9_transfer_init(m,sizeof m,0x1234));
    assert(nx2_vp9_word(m)==217 && nx2_vp9_word(m+4)==0x80000006u);
    assert(nx2_vp9_word(m+8)==2 && nx2_vp9_word(m+12)==0x1234);
    assert(nx2_vp9_word(m+16)==(80u<<20) && nx2_vp9_word(m+20)==0);
    assert(nx2_vp9_word(m+24)==1 && nx2_vp9_word(m+28)==3 &&
           nx2_vp9_word(m+32)==3 && nx2_vp9_word(m+36)==1);
    puts("VP9 transfer-memory IPC tests passed");
}
