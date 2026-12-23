#include "../src/IEDVisualPolicy.h"
#include <cassert>
#include <iostream>
int main(){
 unsigned n=0;
 for(int owned=-1;owned<8;++owned)for(int listed=-1;listed<8;++listed)
 for(int marked=-1;marked<8;++marked)for(bool owner:{false,true}){
  assert(hazeIEDPolicy::unique(owned,listed,marked,owner)==(owned==1&&listed==1&&marked==1&&owner));++n;
 }
 // A matching saved identity is insufficient when that physical item is no
 // longer held, a second copy exists, or a restored entry has unknown data.
 assert(!hazeIEDPolicy::unique(0,1,1,true));
 assert(!hazeIEDPolicy::unique(2,1,1,true));
 assert(!hazeIEDPolicy::unique(1,2,1,true));
 assert(!hazeIEDPolicy::unique(1,1,1,false));
 std::cout<<n<<" unique-instance boundaries passed\n";
}
