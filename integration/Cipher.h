#pragma once
// ChaCha20-Poly1305 (RFC 8439) for short messages, small rather than fast.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace uno {
class Cipher {
  static uint32_t load(const uint8_t* p){return p[0]|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
  static void store(uint8_t* p,uint32_t v){for(int i=0;i<4;i++)p[i]=uint8_t(v>>(8*i));}
  static uint32_t turn(uint32_t v,int n){return v<<n|v>>(32-n);}
  static void quarter(uint32_t* x,int a,int b,int c,int d){
    x[a]+=x[b];x[d]=turn(x[d]^x[a],16);x[c]+=x[d];x[b]=turn(x[b]^x[c],12);
    x[a]+=x[b];x[d]=turn(x[d]^x[a],8);x[c]+=x[d];x[b]=turn(x[b]^x[c],7);
  }
  // The last four words are the block counter and nonce.
  static void setup(uint32_t s[16],const uint8_t key[32],const uint8_t tail[16]){
    static const uint32_t text[]={0x61707865,0x3320646e,0x79622d32,0x6b206574};
    for(int i=0;i<4;i++){s[i]=text[i];s[12+i]=load(tail+4*i);}
    for(int i=0;i<8;i++)s[4+i]=load(key+4*i);
  }
  static void rounds(uint32_t* x){
    for(int i=0;i<10;i++){
      for(int n=0;n<4;n++)quarter(x,n,4+n,8+n,12+n);
      for(int n=0;n<4;n++)quarter(x,n,4+(n+1)%4,8+(n+2)%4,12+(n+3)%4);
    }
  }
  static void block(uint8_t out[64],const uint32_t s[16]){
    uint32_t x[16];memcpy(x,s,sizeof x);rounds(x);
    for(int i=0;i<16;i++)store(out+4*i,x[i]+s[i]);
  }
  // Poly1305 over whole 16 byte blocks, five limbs of 26 bits.
  struct Mac {
    uint32_t r[5],h[5]{};
    explicit Mac(const uint8_t* k){
      r[0]=load(k)&0x3ffffff;r[1]=load(k+3)>>2&0x3ffff03;r[2]=load(k+6)>>4&0x3ffc0ff;
      r[3]=load(k+9)>>6&0x3f03fff;r[4]=load(k+12)>>8&0x00fffff;
    }
    void add(const uint8_t* m){
      h[0]+=load(m)&0x3ffffff;h[1]+=load(m+3)>>2&0x3ffffff;h[2]+=load(m+6)>>4&0x3ffffff;
      h[3]+=load(m+9)>>6;h[4]+=load(m+12)>>8|1u<<24;
      uint64_t d[5];
      for(int i=0;i<5;i++){d[i]=0;for(int j=0;j<5;j++)d[i]+=uint64_t(h[j])*(j<=i?r[i-j]:5*r[5+i-j]);}
      uint64_t carry=0;
      for(int i=0;i<5;i++){d[i]+=carry;h[i]=uint32_t(d[i])&0x3ffffff;carry=d[i]>>26;}
      h[0]+=uint32_t(carry)*5;h[1]+=h[0]>>26;h[0]&=0x3ffffff;
    }
    void pad(const uint8_t* p,size_t n){
      for(;n;){uint8_t b[16]{};size_t part=n<16?n:16;memcpy(b,p,part);add(b);p+=part;n-=part;}
    }
    void finish(const uint8_t* s,uint8_t tag[16]){
      uint32_t carry=0;
      for(int round=0;round<2;round++)for(int i=0;i<5;i++){h[i]+=carry;carry=h[i]>>26;h[i]&=0x3ffffff;if(i==4)carry*=5;}
      h[0]+=carry;
      uint32_t g[5];carry=5;
      for(int i=0;i<5;i++){g[i]=h[i]+carry;carry=g[i]>>26;g[i]&=0x3ffffff;}
      const uint32_t keep=carry-1; // all ones when h is below the modulus
      for(int i=0;i<5;i++)h[i]=(h[i]&keep)|(g[i]&~keep);
      const uint32_t w[4]={h[0]|h[1]<<26,h[1]>>6|h[2]<<20,h[2]>>12|h[3]<<14,h[3]>>18|h[4]<<8};
      uint64_t sum=0;for(int i=0;i<4;i++){sum+=uint64_t(w[i])+load(s+4*i);store(tag+4*i,uint32_t(sum));sum>>=32;}
    }
  };
  static void tail(uint8_t out[16],uint8_t direction,uint64_t message){
    memset(out,0,16);out[4]=direction;for(int i=0;i<8;i++)out[8+i]=uint8_t(message>>(8*i));
  }
  // Tag of the header and the encrypted text; s is ready for the text afterwards.
  static void sign(uint32_t s[16],const uint8_t* head,size_t headLength,const uint8_t* text,size_t n,uint8_t tag[16]){
    uint8_t first[64];block(first,s);s[12]=1;
    Mac mac(first);mac.pad(head,headLength);mac.pad(text,n);
    uint8_t sizes[16]{};store(sizes,uint32_t(headLength));store(sizes+8,uint32_t(n));mac.add(sizes);
    mac.finish(first+16,tag);
  }
  static void crypt(uint32_t s[16],uint8_t* p,size_t n){
    uint8_t pad[64];
    for(size_t i=0;i<n;i++){if(!(i&63)){block(pad,s);s[12]++;}p[i]^=pad[i&63];}
  }
public:
  // HChaCha20: a new key from a key and 16 bytes.
  static void derive(uint8_t out[32],const uint8_t key[32],const uint8_t from[16]){
    uint32_t x[16];setup(x,key,from);rounds(x);
    for(int i=0;i<4;i++){store(out+4*i,x[i]);store(out+16+4*i,x[12+i]);}
  }
  static void seal(const uint8_t key[32],uint8_t direction,uint64_t message,const uint8_t* head,size_t headLength,uint8_t* text,size_t n,uint8_t tag[16]){
    uint8_t t[16];uint32_t s[16];tail(t,direction,message);
    setup(s,key,t);s[12]=1;crypt(s,text,n);
    s[12]=0;sign(s,head,headLength,text,n,tag);
  }
  static bool open(const uint8_t key[32],uint8_t direction,uint64_t message,const uint8_t* head,size_t headLength,uint8_t* text,size_t n,const uint8_t tag[16]){
    uint8_t t[16],own[16];uint32_t s[16];tail(t,direction,message);
    setup(s,key,t);sign(s,head,headLength,text,n,own);
    uint8_t wrong=0;for(int i=0;i<16;i++)wrong|=uint8_t(own[i]^tag[i]);
    if(wrong)return false;
    crypt(s,text,n);return true;
  }
};
}
