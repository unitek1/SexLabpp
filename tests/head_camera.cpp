#include "../src/Thread/HeadCamera/Plan.h"
#include "../src/Thread/HeadCamera/OwnedRotation.h"
#include <cassert>

int main()
{
    using namespace tilt;
    constexpr float rad = .01745329252f;
    using Thread::HeadCamera::SmoothPose;
    const Q neutral{1,0,0,0};
    for (float degrees : {0.f, .01f, 45.f, 179.99f, 180.f, 270.f}) {
        const auto target = quaternion(axisAngle({0,1,0}, degrees * rad));
        auto pose = neutral;
        for (int i = 0; i < 240; ++i) {
            const auto next = SmoothPose(pose, target, .011f);
            assert(angle(glm::conjugate(pose) * next) <= 1.57f * .011f + .00001f);
            pose = next;
        }
        assert(approxEqual(matrix(pose), matrix(target)));
        assert(approxEqual(matrix(SmoothPose(pose, -pose, 0.f)), matrix(pose)));
    }
    T parent{axisAngle({0,0,1}, .45f), {32,4,180}, 1.2f};
    T local{axisAngle({1,0,0}, .2f), {3,-5,4}, .9f};
    T room{parent.rot*local.rot, point(parent,local.pos), parent.scale*local.scale};
    V center{3,-2,55};
    for (int yaw=-180; yaw<=180; yaw+=5)
        for (int pitch=-90; pitch<=90; pitch+=5)
            for (int roll: {0,90,180}) {
                M tracking = axisAngle({0,0,1},yaw*rad)*axisAngle({1,0,0},pitch*rad);
                T hmd{room.rot*tracking,point(room,center),1};
                V pivot{};
                T written,restored;
                M target = axisAngle({0,1,0},roll*rad);
                const V left{-2,5,4}, right{2,5,4};
                const T head{target,{30,8,230},1.1f};
                const auto mid = point(head,(left+right)*.5f);
                assert(glm::length(mid - (point(head,left)+point(head,right))*.5f)<.0001f);
                const auto basis = axisAngle({1,0,0},.42f);
                for (bool follow : {false,true}) {
                    auto pose = head;
                    pose.rot = target*transpose(basis);
                    if (follow) pose.rot *= Thread::HeadCamera::HeadTurn(basis,tracking);
                    const auto eye = point(pose,(left+right)*.5f);
                    assert(Thread::HeadCamera::Plan(room,local,hmd,target,eye,pivot,written));
                    assert(approxEqual(parent.rot*written.rot*tracking,target*tracking));
                    assert(glm::length(point(parent,point(written,center))-eye)<.0002f);
                    const auto face = transpose(target)*pose.rot*basis;
                    const float turn = angle(quaternion(face));
                    assert(std::abs(turn-(follow ? std::min({80*rad,angle(quaternion(tracking)),180*rad-angle(quaternion(tracking))}) : 0.f))<.0001f);
                    if (follow && angle(quaternion(tracking)) < 79.99f*rad) assert(approxEqual(face,tracking));
                }
                ownedRotation::Write state;
                assert(state.Arm(local,written,pivot));
                assert(state.PlanTracked(written,pivot+V{2,-1,3},restored)==ownedRotation::Result::Ready);
                assert(approxEqual(restored.rot,local.rot) && glm::length(restored.pos-local.pos)<.0002f);
            }
    V pivot{};
    T written;
    // Exercise multiple frames with head motion, tracking resets and other writers.
    T base{M{1}, {10,10,10}, 1};
    V eye{10,10,65};
    for (int i=0; i<900; ++i) {
        V live = center + V{std::sin(i*.1f),0,std::cos(i*.1f)};
        T hmd{axisAngle({0,0,1},i*.02f),point(base,live),1};
        M desired = axisAngle({0,1,0},180*rad);
        assert(Thread::HeadCamera::Plan(base,base,hmd,desired,eye,pivot,written));
        assert(glm::length(point(written,live)-eye)<.0002f);
        assert(approxEqual(written.rot*hmd.rot,desired*hmd.rot));
        ownedRotation::Write state;
        T restored, other = written;
        assert(state.Arm(base,written,pivot));
        assert(!state.Arm(base,written,pivot));
        other.rot = axisAngle({1,0,0},.3f);
        using Result = ownedRotation::Result;
        assert(state.PlanTracked(other,live,restored)==Result::ForeignRotation);
        other = written;
        other.pos += V{4,5,6};
        assert(state.PlanTracked(other,live,restored)==Result::ForeignTranslation);
        assert(state.PlanTracked(written,live+V{0,0,1},restored)==Result::Ready);
        assert(approxEqual(base.pos,restored.pos) && approxEqual(base.rot,restored.rot));
        other.pos = {-live.x,-live.y,0};
        assert(state.PlanTracked(other,live,restored)==Result::Ready);
        assert(approxEqual(other.pos,restored.pos) && approxEqual(base.rot,restored.rot));
        state.Commit();
        assert(!state.Pending());
    }
    room.scale=0;
    assert(!Thread::HeadCamera::Plan(room,local,{},M{1},{},pivot,written));
}
