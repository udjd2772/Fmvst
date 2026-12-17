#include "../src/dsp/Synth.h"
#include <cstdio>
#include <memory>
#include <vector>
#include <string>
using namespace fmvst;
int main(int argc,char**argv){
  auto s=std::make_unique<Synth>(); const int SR=48000, N=SR*2;
  std::vector<float> l(N), r(N);
  for(int prog=0; prog<128; ++prog) for(int note: {48,60,72}){
    s->prepare(SR); s->reset(); s->programChange(0,prog); s->controller(0,91,0); s->controller(0,93,0);
    s->noteOn(0,note,90); s->render(l.data(), r.data(), N);
    std::string fn=std::string(argv[1])+"/p"+std::to_string(prog)+"_"+std::to_string(note)+".f32";
    FILE*f=std::fopen(fn.c_str(),"wb"); for(int i=0;i<N;++i){float m=(l[i]+r[i])*.5f; std::fwrite(&m,4,1,f);} std::fclose(f);
  }
}
