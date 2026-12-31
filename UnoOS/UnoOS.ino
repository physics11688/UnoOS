#include <Arduino.h>
#include <DataFlashBlockDevice.h>
#include "kernel.h"

class BoardHAL : public uno::HAL {
  uint8_t cache[64]{};
  int cached=-1; bool fault=false;
public:
  uint32_t now() override { return millis(); }
  void output(const char* s) override { Serial.print(s); }
  void mode(int p,int m) override { pinMode(p,m==1?OUTPUT:m==2?INPUT_PULLUP:INPUT); }
  int digital(int p) override { return digitalRead(p); }
  void digital(int p,int v) override { digitalWrite(p,v?HIGH:LOW); }
  int analog(int p) override { static const int pins[]={A0,A1,A2,A3,A4,A5}; return analogRead(pins[p]); }
  void pwm(int p,int v) override { analogWrite(p,v); }
  void reboot() override { Serial.flush(); NVIC_SystemReset(); }
  int storeSize() override { return fault?0:DataFlashBlockDevice::getInstance().size(); }
  uint8_t loadByte(int p) override { auto& d=DataFlashBlockDevice::getInstance();
    if(p<0 || p>=storeSize()) return 0;
    int base=p&~63;
    if(cached!=base){if(d.read(cache,base,sizeof(cache))!=0){fault=true;cached=-1;return 0;}cached=base;}
    return cache[p-base]; }
  bool eraseBlock(int p) override { cached=-1; auto& d=DataFlashBlockDevice::getInstance(); return p>=0 && p%uno::BlockBytes==0 && p+uno::BlockBytes<=storeSize() && d.get_erase_size()==uno::BlockBytes && d.erase(p,uno::BlockBytes)==0; }
  bool programBlock(int p,const uint8_t* b) override { cached=-1; auto& d=DataFlashBlockDevice::getInstance(); return p>=0 && p%uno::BlockBytes==0 && p+uno::BlockBytes<=storeSize() && d.get_program_size()==uno::BlockBytes && d.program(b,p,uno::BlockBytes)==0; }
};
BoardHAL board;
uno::Kernel kernel(board);

void setup() {
  Serial.begin(115200);
  analogReadResolution(10);
  analogWriteResolution(8);
  uint32_t start=millis();
  while(!Serial && (uint32_t)(millis()-start)<2000) delay(10);
  kernel.boot();
}
void loop() {
  kernel.tick();
  kernel.beginInputBatch();
  for(int i=0;i<32 && Serial.available();i++) kernel.input((char)Serial.read());
  kernel.endInputBatch();
  delay(1);
}
