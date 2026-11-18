#include "isotp.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t tick;
static uint8_t frames[1024][8];
static unsigned count, delivered;
static bool io_ok=true;
static uint32_t now(void) { return tick; }
static bool send(const uint8_t f[8]) { memcpy(frames[count++],f,8); return io_ok; }
static void receive(const uint8_t *d,uint16_t n) { (void)d; delivered=n; }
static tp_t a,b;
static void reset(void) { tick=count=delivered=0; io_ok=true; tp_init(&a,send,now,receive); tp_init(&b,send,now,receive); }
static void roundtrip(unsigned len) {
    static uint8_t payload[TP_CAPACITY]; unsigned cursor=0,i;
    reset(); for(i=0;i<len;i++) payload[i]=(uint8_t)i;
    assert(tp_send(&a,payload,(uint16_t)len)==TP_OK);
    for(i=0;i<10000 && !delivered;i++) {
        while(cursor<count) {
            uint8_t f[8]; memcpy(f,frames[cursor++],8);
            tp_on_can((f[0]>>4)==3 ? &a : &b,f,8);
        }
        tick++; tp_poll(&a); tp_poll(&b);
    }
    assert(delivered==len); assert(memcmp(b.rx,payload,len)==0); assert(a.tx_result==TP_OK);
}
int main(void) {
    uint8_t data[32]={0}; uint8_t f[8]={0x10,20,0,1,2,3,4,5};
    roundtrip(1); roundtrip(7); roundtrip(8); roundtrip(20); roundtrip(125); roundtrip(4095);
    reset(); assert(tp_send(&a,data,32)==TP_OK); assert(tp_send(&a,data,8)==TP_BUSY);
    tick=1000; tp_poll(&a); assert(a.tx_result==TP_TIMEOUT);
    reset(); tp_on_can(&b,f,8); f[0]=0x22; tp_on_can(&b,f,8); assert(b.rx_result==TP_SEQUENCE);
    reset(); f[0]=0x10; tp_on_can(&b,f,8); tick=1000; tp_poll(&b); assert(b.rx_result==TP_TIMEOUT);
    reset(); tp_send(&a,data,32); f[0]=0x31;
    tp_on_can(&a,f,8); tp_on_can(&a,f,8); tp_on_can(&a,f,8); tp_on_can(&a,f,8); assert(a.tx_result==TP_WAIT_LIMIT);
    reset(); tp_send(&a,data,32); f[0]=0x32; tp_on_can(&a,f,8); assert(a.tx_result==TP_OVERFLOW);
    reset(); io_ok=false; assert(tp_send(&a,data,1)==TP_IO);
    reset(); f[0]=7; tp_on_can(&b,f,2); assert(b.rx_result==TP_INVALID);
    puts("ISO-TP tests passed"); return 0;
}
