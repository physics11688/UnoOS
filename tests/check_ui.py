"""Check every UI string against the firmware decoder, including chunk boundaries."""
import json
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
data = json.loads((root / "tools/ui_text.json").read_text(encoding="utf-8"))
program = r'''
#include "UiReader.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace uno;
void check(const uint8_t* text, const char* expected){
 for(size_t cap : {5u, 13u, 64u, ui::StatusBytes+4}){
  MessageReader reader(text);
  char part[132];
  const char* p=expected;
  bool more;
  do{
   more=reader.read(part,cap);
   size_t n=strlen(part);
   assert(n<cap && (n || !more));
   assert(utf8::valid(part,n,true));
   assert(strncmp(p,part,n)==0);
   p+=n;
  }while(more);
  assert(!*p);
 }
}
int main(){
'''
program = '#include <initializer_list>\n' + program
for key, text in data["messages"].items():
    program += f'check(ui::{key},{json.dumps(text,ensure_ascii=False)});\n'
for i, (key, text) in enumerate(data["status"].items()):
    program += f'assert(!strcmp(ui::translations[{i}].key,{json.dumps(key)}));\n'
    program += (f'check(reinterpret_cast<const uint8_t*>(ui::translations[{i}].text),'
                f'{json.dumps(text,ensure_ascii=False)});\n')
program += '}\n'
with tempfile.TemporaryDirectory(dir=root) as folder:
    exe = Path(folder) / "test"
    subprocess.run(["g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-I", root/"UnoOS", "-x", "c++", "-", "-o", exe],
                   input=program, text=True, check=True)
    subprocess.run([exe], check=True)
print(sum(map(len,data.values())), "UI messages matched at four chunk sizes")
