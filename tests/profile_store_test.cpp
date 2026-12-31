#include "profile_store.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
int main() {
    char root[]="/tmp/ets1_profiles_XXXXXX";
    assert(mkdtemp(root));
    ets1::ProfileStore store(root);
    ets1::DriverProfile a,b;
    std::string error;
    assert(store.create("Hachiroku Driver",a,&error));
    assert(store.create("Hachiroku Driver",b,&error));
    assert(a.id!=b.id);
    auto all=store.list(&error); assert(all.size()==2);
    assert(store.select(a.id,&error));
    ets1::DriverProfile active; assert(store.active(active,&error));
    assert(active.id==a.id && active.displayName=="Hachiroku Driver");
    ets1::CareerState saved; saved.money=12500; saved.experience=840;
    saved.truckId=2; saved.currentCity="Berlin";
    assert(store.saveCareer(a.id,saved,&error));
    ets1::CareerState loaded; assert(store.loadCareer(a.id,loaded,&error));
    assert(loaded.money==12500 && loaded.experience==840 &&
           loaded.truckId==2 && loaded.currentCity=="Berlin");
    assert(!store.loadCareer(b.id,loaded,&error));
    assert(!store.select("../bad",&error));
    // Invalid state must never replace the last valid career save.
    ets1::CareerState invalid=saved;
    invalid.money=-1;
    assert(!store.saveCareer(a.id,invalid,&error));
    ets1::CareerState stillValid;
    assert(store.loadCareer(a.id,stillValid,&error));
    assert(stillValid.money==saved.money && stillValid.currentCity==saved.currentCity);
    char command[512]; std::snprintf(command,sizeof(command),"rm -rf '%s'",root);
    assert(std::system(command)==0);
    return 0;
}
