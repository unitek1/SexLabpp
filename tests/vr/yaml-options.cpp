#include <cassert>
#include <thread>
struct Settings { inline static int iTrackHandsVR=1; inline static bool bVRSuppressPLANCK=true,bVRSuppressHIGGSHands=true; };
namespace logger { template<class... T>void info(const char*,T...){} }
#include "../../src/Util/SceneOptions.h"
int main(){
 auto defaults=SceneOptions::Get();assert(defaults.handTracking==1 && defaults.suppressPlanck && defaults.suppressHiggs);
 for(int hand=0;hand<3;++hand)for(bool p:{false,true})for(bool h:{false,true}){
  {std::scoped_lock lock(SceneOptions::settingsMutex);Settings::iTrackHandsVR=hand;Settings::bVRSuppressPLANCK=p;Settings::bVRSuppressHIGGSHands=h;}
  auto c=SceneOptions::Get();assert(c.handTracking==hand && c.suppressPlanck==p && c.suppressHiggs==h);
 }
 std::thread writer([]{for(int i=0;i<10000;++i){std::scoped_lock lock(SceneOptions::settingsMutex);Settings::iTrackHandsVR=i%3;Settings::bVRSuppressPLANCK=i%2;Settings::bVRSuppressHIGGSHands=!(i%2);}});
 for(int i=0;i<10000;++i){auto c=SceneOptions::Get();assert(c.handTracking>=0 && c.handTracking<=2);}
 writer.join();
}
