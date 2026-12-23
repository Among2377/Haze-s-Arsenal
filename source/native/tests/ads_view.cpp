#include "../src/AdsViewPolicy.h"
#include <cassert>
#include <limits>
using namespace hazeADS;
int main(){
    // First-person ordinary ADS never requests a view change. Scope-off uses
    // this same route, independent of the gun's class or scope capability.
    {
        ViewLease v;assert(v.begin(0,false)&&v.ready(0)&&v.blocksPOV());
        auto s=v.advance(0,true,true,.1);assert(s.ready&&s.action==ViewAction::none);
        s=v.advance(0,false,true,.1);assert(!v.active()&&!s.cancel&&s.action==ViewAction::none);
    }
    // the scope overlay is first person - the scope cases below are the mirror of the old
    // 1P -> 3P ones (a scope ADS begun in 3P acquires 1P and owes the 3P return; begun in 1P it keeps 1P).
    // Beginning in third person never creates a first-person return debt.
    for(bool scope:{false,true}){
        ViewLease v;assert(v.begin(0,scope)&&v.ready(0)&&!v.returnsToThird());
        auto s=v.advance(0,false,true,.1);assert(!v.active()&&s.action==ViewAction::none);
    }
    // An engine ForceThirdPerson return value alone cannot activate ADS.
    {
        ViewLease v;assert(v.begin(9,true)&&v.acquiring()&&!v.ready(9));
        auto s=v.advance(9,true,true,.01);assert(s.action==ViewAction::firstPerson&&!s.ready);
        for(int i=0;i<5;++i){s=v.advance(9,true,true,.01);assert(!s.ready&&s.action==ViewAction::none);}
        s=v.advance(0,true,true,.01);assert(s.ready&&v.ready(0)&&v.returnsToThird());
        // Automatic reload/bolt suspension keeps intent, so no early FP return.
        for(int i=0;i<20;++i){s=v.advance(0,true,true,.05);assert(s.ready&&s.action==ViewAction::none);}
        s=v.advance(0,false,true,.01);assert(s.action==ViewAction::thirdPerson&&v.restoring());
        s=v.advance(0,false,true,.01);assert(s.action==ViewAction::none&&v.restoring());
        s=v.advance(9,false,true,.01);assert(!v.active()&&!s.cancel);
    }
    // Release before entering third person: no new third-person request.
    {
        ViewLease v;assert(v.begin(9,true));auto s=v.advance(9,false,true,.01);
        assert(!v.active()&&s.action==ViewAction::none);
    }
    // A request already issued while 1P can complete after the user released.
    // Keep a short receipt fence so that late TP does not become the new POV.
    {
        ViewLease v;assert(v.begin(9,true));auto s=v.advance(9,true,true,.01);
        assert(s.action==ViewAction::firstPerson);
        s=v.advance(9,false,true,.01);assert(v.restoring()&&!s.ready&&s.action==ViewAction::none);
        s=v.advance(9,false,true,.25);assert(v.restoring()&&s.action==ViewAction::none);
        s=v.advance(0,false,true,.01);assert(v.restoring()&&s.action==ViewAction::thirdPerson);
        s=v.advance(9,false,true,.01);assert(!v.active()&&s.action==ViewAction::none);
    }
    // A cancelled pending request that never completes releases its fence in
    // bounded time. No repeated ForceThirdPerson is permitted in that window.
    {
        ViewLease v;v.begin(9,true);v.advance(9,true,true,.01);v.advance(9,false,true,.01);
        for(int i=0;i<20&&v.active();++i){auto s=v.advance(9,false,true,.1);assert(!s.ready&&s.action==ViewAction::none);}
        assert(!v.active());
    }
    // Loading must discard a cancelled-but-not-yet-completed request as well.
    {
        ViewLease v;v.begin(9,true);v.advance(9,true,true,.01);v.advance(9,false,true,.01);
        assert(v.restoring());v.reset();auto s=v.advance(0,false,true,.01);
        assert(!v.active()&&s.action==ViewAction::none);
    }
    // Release in the engine transition defers restoration until ordinary view.
    {
        ViewLease v;assert(v.begin(9,true));v.advance(9,true,true,.01);
        auto s=v.advance(6,false,false,.01);assert(v.restoring()&&s.action==ViewAction::none);
        s=v.advance(8,false,false,.1);assert(v.restoring()&&s.action==ViewAction::none);
        s=v.advance(0,false,true,.1);assert(s.action==ViewAction::thirdPerson);
        v.advance(9,false,true,.01);assert(!v.active());
    }
    // Menu/external camera ownership must not be overridden by a force request.
    {
        ViewLease v;assert(v.begin(9,true));auto s=v.advance(9,true,false,.1);
        assert(s.action==ViewAction::none&&v.acquiring());
        s=v.advance(9,true,true,.1);assert(s.action==ViewAction::firstPerson);
        v.advance(0,true,true,.1);s=v.advance(0,false,false,.1);
        assert(v.restoring()&&s.action==ViewAction::none);
        s=v.advance(0,false,true,.1);assert(s.action==ViewAction::thirdPerson);
    }
    // Forced non-gameplay cameras cancel ADS, then defer the owned FP return.
    for(int special:{2,3,4,5,6,7,8,10,11,12}){
        ViewLease v;assert(v.begin(9,true));v.advance(9,true,true,.01);v.advance(0,true,true,.01);
        auto s=v.advance(special,true,false,.01);assert(s.cancel&&!s.ready&&v.restoring()&&s.action==ViewAction::none);
        s=v.advance(special,false,false,.1);assert(!s.cancel&&v.restoring()&&s.action==ViewAction::none);
        s=v.advance(0,false,true,.01);assert(s.action==ViewAction::thirdPerson);
    }
    // An external ordinary-view change is never fought by forcing TP again.
    {
        ViewLease v;v.begin(9,false);auto s=v.advance(0,true,true,.01);assert(s.cancel&&!v.active());
        v.begin(9,true);v.advance(9,true,true,.01);v.advance(0,true,true,.01);
        s=v.advance(9,true,true,.01);assert(s.cancel&&!v.active()&&s.action==ViewAction::none);
    }
    // A failed force request is one-shot and bounded, not a per-frame retry.
    {
        ViewLease v;v.begin(9,true);v.advance(9,true,true,.01);bool cancelled=false;
        for(int i=0;i<30&&v.active();++i){auto s=v.advance(9,true,true,.1);assert(s.action==ViewAction::none);cancelled|=s.cancel;}
        assert(cancelled&&!v.active());
        v.begin(9,true);v.advance(9,true,true,.01);v.advance(0,true,true,.01);v.advance(0,false,true,.01);cancelled=false;
        for(int i=0;i<20&&v.active();++i){auto s=v.advance(0,false,true,.1);assert(s.action==ViewAction::none);cancelled|=s.cancel;}
        assert(cancelled&&!v.active());
    }
    // A delayed return belongs to one session only. Reset drops it completely.
    {
        ViewLease v;v.begin(9,true);v.advance(9,true,true,.01);v.advance(0,true,true,.01);v.advance(8,false,false,.01);
        assert(v.restoring());v.reset();auto s=v.advance(0,false,true,.01);assert(!v.active()&&s.action==ViewAction::none);
    }
    // Unsupported cameras cannot begin a gesture; duplicate begin cannot steal
    // the remembered original camera from an already-open gesture.
    {
        ViewLease v;for(int camera:{-1,1,2,3,4,5,6,7,8,10,11,12})assert(!v.begin(camera,true));
        assert(v.begin(9,true)&&!v.begin(0,true)&&v.originalView()==9);
        v.advance(9,true,true,.01);auto s=v.advance(9,true,true,std::numeric_limits<double>::quiet_NaN());assert(!s.cancel&&v.acquiring());
    }
    // (견착/ADS 혼용): a third-person tap owes first person, then a third-person return.
    {
        ViewLease v;assert(v.begin(9,false,true)&&v.acquiring()&&!v.ready(9)&&v.returnsToThird()&&!v.returnsToFirst());
        auto s=v.advance(9,true,true,.01);assert(s.action==ViewAction::firstPerson&&!s.ready);
        s=v.advance(9,true,true,.01);assert(s.action==ViewAction::none&&!s.ready);
        s=v.advance(0,true,true,.01);assert(s.ready&&v.ready(0)&&!v.ready(9));
        s=v.advance(0,false,true,.01);assert(s.action==ViewAction::thirdPerson&&v.restoring());
        s=v.advance(9,false,true,.01);assert(!v.active()&&!s.cancel);
    }
    {   // released before the request: nothing owed; a forced 3P while aimed in 1P cancels and is not fought
        ViewLease v;assert(v.begin(9,false,true));auto s=v.advance(9,false,true,.01);assert(!v.active()&&s.action==ViewAction::none);
        ViewLease w;w.begin(9,false,true);w.advance(9,true,true,.01);w.advance(0,true,true,.01);
        s=w.advance(9,true,true,.01);assert(s.cancel&&!w.active()); // forced back home: nothing left to restore
        ViewLease x;x.begin(9,false,true);x.advance(9,true,true,.01);   // issued, never arrives: timeout, then drain
        bool cancelled=false;for(int i=0;i<8;++i)cancelled|=x.advance(9,true,true,.2).cancel;assert(cancelled&&x.restoring());
    }
    {   // a shoulder aim (plain 3P lease) that a tap turned into the ADS acquires first person
        ViewLease v;assert(v.begin(9,false)&&v.ready(9)&&v.acquireFirst()&&v.acquiring()&&v.returnsToThird());
        auto s=v.advance(9,true,true,.01);assert(s.action==ViewAction::firstPerson);
        s=v.advance(0,true,true,.01);assert(s.ready&&v.ready(0));
        s=v.advance(0,false,true,.01);assert(s.action==ViewAction::thirdPerson);s=v.advance(9,false,true,.01);assert(!v.active());
        ViewLease w;assert(w.begin(0,false)&&!w.acquireFirst());ViewLease x;assert(!x.acquireFirst());
        ViewLease y;y.begin(9,false,true);assert(!y.acquireFirst());
    }
    for(float zoom:{-.2f,-.05f,0.f,.143f,1.f}){   // V9: every distance comes back, also the close (negative) ones
        ZoomReturn z;assert(!z.tick(9,false));
        z.leave(zoom);assert(z.kept()&&!z.tick(9,true));          // on the way out: nothing written
        for(int i=0;i<50;++i)assert(!z.tick(0,true));             // in first person (aiming, reload pending)
        z.home();for(int i=0;i<ZoomReturn::updates;++i)assert(z.tick(9,i==0)&&z.zoom()==zoom);
        assert(!z.kept()&&!z.tick(9,false));
        z.leave(zoom);z.tick(0,true);                             // the engine brought the view home by itself
        for(int i=0;i<ZoomReturn::updates;++i)assert(z.tick(9,false)&&z.zoom()==zoom);
        assert(!z.tick(9,false));
        z.leave(zoom);z.home();assert(z.tick(9,true));z.leave(zoom+.1f);assert(!z.tick(9,true)&&z.zoom()==zoom+.1f);   // aimed again at once
        z.leave(zoom);assert(!z.tick(0,false)&&!z.kept());        // the player stayed in first person: dropped
        z.leave(std::numeric_limits<float>::quiet_NaN());assert(!z.kept());
    }
    assert(povInput("Toggle POV")&&povInput("Zoom In")&&povInput("Zoom Out"));
    assert(!povInput("Right Attack/Block")&&!povInput("Look")&&!povInput("Favorites"));
}
