#pragma once
#include <stddef.h>
#include <stdint.h>
namespace uno { namespace utf8 {
inline unsigned length(unsigned char c){return c<0x80?1:c>=0xc2&&c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:0;}
inline bool decode(const char* s,size_t n,uint32_t& cp,unsigned& k){
 if(!n||!(k=length((unsigned char)s[0]))||k>n)return false;
 cp=(unsigned char)s[0] & (k==1?0x7f:k==2?0x1f:k==3?0xf:7);
 for(unsigned i=1;i<k;i++){unsigned char c=s[i];if((c&0xc0)!=0x80)return false;cp=(cp<<6)|(c&0x3f);}
 return !(k==2&&cp<0x80)&&!(k==3&&cp<0x800)&&!(k==4&&cp<0x10000)&&!(cp>=0xd800&&cp<=0xdfff)&&cp<=0x10ffff;
}
inline bool printable(uint32_t c){return c>=32&&!(c>=127&&c<=159);}
inline bool valid(const char* s,size_t n,bool multiline=false){for(size_t i=0;i<n;){uint32_t c;unsigned k;if(!decode(s+i,n-i,c,k)||(!printable(c)&&!(multiline&&(c==9||c==10||c==13))))return false;i+=k;}return true;}
// Terminal-cell widths for Japanese and common Unicode ranges. Ambiguous width = 1.
inline unsigned width(uint32_t c){
 if(c<0x300)return 1;
 if((c>=0x300&&c<=0x36f)||(c>=0x3099&&c<=0x309a)||(c>=0xfe00&&c<=0xfe0f)||(c>=0xe0100&&c<=0xe01ef))return 0;
 if((c>=0x1100&&c<=0x115f)||c==0x2329||c==0x232a||(c>=0x2e80&&c<=0xa4cf&&c!=0x303f)||(c>=0xac00&&c<=0xd7a3)||(c>=0xf900&&c<=0xfaff)||(c>=0xfe10&&c<=0xfe19)||(c>=0xfe30&&c<=0xfe6f)||(c>=0xff01&&c<=0xff60)||(c>=0xffe0&&c<=0xffe6)||(c>=0x1f300&&c<=0x1faff)||(c>=0x20000&&c<=0x3fffd))return 2;
 return 1;
}
// Decode the base scalar once, returning both the next cursor position
// and the cell width of the cluster (combining suffixes have width zero).
inline size_t nextCell(const char*s,size_t n,size_t p,size_t& cells){
 cells=0;if(p>=n)return n;
 uint32_t c;unsigned k;
 if(!decode(s+p,n-p,c,k)){cells=1;return p+1;}
 cells=width(c);p+=k;
 if(c==10||c==13)return p;
 while(p<n&&decode(s+p,n-p,c,k)&&width(c)==0)p+=k;
 return p;
}
inline size_t next(const char*s,size_t n,size_t p){size_t ignored;return nextCell(s,n,p,ignored);}
// A valid scalar has at most three continuation bytes. Walk only the
// containing scalar and contiguous combining suffix, not the whole buffer.
inline size_t scalarStart(const char*s,size_t n,size_t p){
 if(p>=n)return n;
 size_t a=p;while(a&&p-a<3&&((unsigned char)s[a]&0xc0)==0x80)--a;
 uint32_t c;unsigned k;return decode(s+a,n-a,c,k)&&p-a<k?a:p;
}
inline size_t floorBoundary(const char*s,size_t n,size_t p){
 if(p>=n)return n;
 size_t a=scalarStart(s,n,p);uint32_t c;unsigned k;
 if(!decode(s+a,n-a,c,k)||width(c)!=0)return a;
 while(a){size_t b=scalarStart(s,n,a-1);
  if(!decode(s+b,n-b,c,k)||b+k!=a||c==10||c==13)break;
  a=b;if(width(c)!=0)break;
 }
 return a;
}
inline size_t prev(const char*s,size_t n,size_t p){if(p>n)p=n;return p?floorBoundary(s,n,p-1):0;}
inline size_t ceilBoundary(const char*s,size_t n,size_t p){size_t a=floorBoundary(s,n,p);return a==p?a:next(s,n,a);}
inline size_t cells(const char*s,size_t a,size_t b){size_t v=0;while(a<b){uint32_t c;unsigned k;if(!decode(s+a,b-a,c,k)){++a;++v;}else{v+=width(c);a+=k;}}return v;}
inline size_t atCell(const char*s,size_t a,size_t b,size_t col){size_t v=0;while(a<b){size_t w,q=nextCell(s,b,a,w);if(v+w>col)break;v+=w;a=q;}return a;}
struct Input {char buf[5]{};uint8_t have=0,need=0;void reset(){have=need=0;}
 // -1 invalid, 0 incomplete, 1 complete. ASCII controls handled by callers.
 int feed(char c){unsigned char u=c;if(!have){need=length(u);if(!need)return -1;}else if((u&0xc0)!=0x80){reset();return feed(c);}buf[have++]=c;if(have<need)return 0;uint32_t cp;unsigned k;bool ok=decode(buf,have,cp,k)&&printable(cp);buf[have]=0;reset();return ok?1:-1;}
};
}}
