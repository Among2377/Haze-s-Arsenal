#include "../src/MinigunAudioPolicy.h"
#include <cassert>
#include <iostream>
using namespace hazeMinigunAudio;
int main(){
 Burst b;Context a{1,7,0x1030};
 assert(b.update(a,0,true,true,a)==Cue::cancel);
 assert(b.update(a,0,true,true,a)==Cue::none); // empty click never starts
 assert(b.update(a,1,true,true,a)==Cue::start);
 for(unsigned i=2;i<10000;++i)assert(b.update(a,i,true,true,a)==Cue::none); // no arbitrary burst timeout
 assert(b.update(a,9999,true,false,a)==Cue::stop);
 assert(b.update(a,9999,true,false,a)==Cue::none);
 assert(b.update(a,10000,true,true,a)==Cue::start); // replaces outro
 assert(b.update(a,10000,true,false,a)==Cue::stop); // replaces unfinished intro
 assert(b.update(a,10001,true,false,a)==Cue::start); // short tap gets intro then outro next update
 assert(b.update(a,10001,true,false,a)==Cue::stop);
 assert(b.update(a,10002,true,true,a)==Cue::start);
 assert(b.update({},10002,false,false,a)==Cue::cancel); // menu/death/unequip
 assert(b.update({},10002,false,false,a)==Cue::none);
 assert(b.update(a,10002,true,false,a)==Cue::cancel); // reopening never replays old shot
 assert(b.update(a,10002,true,false,a)==Cue::none);
 Context next{2,7,0x1030};assert(b.update(next,10003,true,true,a)==Cue::cancel);
 assert(b.update(next,10004,true,true,next)==Cue::start);
 next.instance=8;assert(b.update(next,10004,true,true,next)==Cue::cancel);
 assert(b.update(next,10004,true,true,next)==Cue::none);
 Burst first;assert(first.update(a,1,true,true,a)==Cue::start); // first-frame shot
 Burst switched;assert(switched.update(a,0,true,false,a)==Cue::cancel);
 Context other{1,99,0x1030};
 assert(switched.update(other,1,true,true,a)==Cue::cancel); // old gun receipt cannot start new gun
 assert(switched.update(other,2,true,true,other)==Cue::start);
 std::cout<<"Minigun burst ownership/start/stop/cancellation passed\n";
}
