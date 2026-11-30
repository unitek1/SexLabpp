#include "../../src/Util/VRSettingsPolicy.h"
#include <cassert>
#include "../../src/HandCollision/ScenePolicy.h"
#include <limits>

int main()
{
    using namespace VRSettingsPolicy;
    assert(IsAddonSetting("bVRPoseEnabled"));
    assert(IsAddonSetting("fVRHeadDistanceHysteresis"));
    assert(IsAddonSetting("sVRAnimObjectWorldOverrides"));
    assert(IsAddonSetting("bVRSuppressHIGGSHands"));
    assert(!IsAddonSetting("bHasVRIK")); // Preserve original P+ desktop YAML keys.
    assert(!IsAddonSetting("iTrackHandsVR"));
    assert(Bounded(std::numeric_limits<float>::quiet_NaN(), 32, 1, 64) == 32);
    assert(Bounded(std::numeric_limits<float>::infinity(), 32, 1, 64) == 32);
    assert(Bounded(-100, 32, 1, 64) == 1);
    assert(Bounded(10000, 32, 1, 64) == 64);
    assert(Bounded(17, 32, 1, 64) == 17);
    const auto ids = EditorIDs(" BedFrame, BEDFRAME;Hand_Prop\r\nOtherProp , ../invalid, invalid space, ,");
    assert((ids == std::vector<std::string>{"bedframe", "hand_prop", "otherprop"}));
    for (int rank = -1; rank <= 3; ++rank) {
        for (bool physicsEnabled : {false, true}) {
            const bool session = handpatch::PlayerSceneActive(true, true, rank);
            assert(session == (rank == 1 || rank == 2));
            const bool suppression = physicsEnabled && handpatch::ShouldSuppress(true, true, rank);
            assert(!suppression || session);
            // Disabling suppression cannot turn an active scene into a non-scene.
            if (!physicsEnabled && (rank == 1 || rank == 2)) assert(session && !suppression);
        }
    }
    assert(EditorIDs("").empty());
    assert(EditorIDs(" ; , \t").empty());
}
