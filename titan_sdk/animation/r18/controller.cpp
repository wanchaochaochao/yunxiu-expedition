#include "controller.hpp"
#include "flourish.hpp"
#include "pilot.hpp"
#include "heavy_steps.hpp"
#include "tempest_steps.hpp"
#include "tempest.hpp"
#include "skeleton/math.hpp"
#include <algorithm>
#include <cmath>

namespace r18 {
namespace {
constexpr double degree = 3.14159265358979323846 / 180;
constexpr double arrival = 1e-5;
constexpr double showIn = 1.25, showOut = 3.22, showDuration = showIn + showOut;

double angle(double from, double to) {
    return std::atan2(std::sin(to - from), std::cos(to - from));
}

double smooth(double x, double lo, double hi) {
    if (x <= lo) return 0;
    if (x >= hi) return 1;
    x = (x - lo) / (hi - lo);
    return x * x * x * (x * (6 * x - 15) + 10);
}
} // namespace

Controller::Controller(const int32_t* parents, const Pose& rest, cm_instance* actor,
                       const cm_clip* idle, const cm_clip* coordination, const cm_clip* orbital,
                       double x, double y, double z, double yaw, double scale, const cm_clip* route)
    : rig_(parents, rest), actor_(actor), clips_{idle, nullptr, nullptr, coordination, orbital, nullptr, route},
      start_{x, z, yaw, 0}, y_(y), scale_(scale), stride_(route ? 2.30 : 3.55),
      stepSeconds_(route ? std::max(.43, (32./24) * std::sqrt(std::max(0., scale) / studyScale)) : .43) {
    if (cm_joint_count(actor_) != 72 || !(scale > 0) || !std::isfinite(scale) ||
        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(yaw)) return;
    for (const auto* clip : clips_) {
        if (!clip) continue;
        // Sampling also validates that each clip belongs to this actor's asset.
        if (!(cm_clip_duration(clip) > 0) || !cm_clip_sample(clip, actor_, 0, 0)) return;
    }
    valid_ = true;
    reset();
}

bool Controller::overlay(const cm_clip* idle, const cm_clip* coordination,
                         const cm_clip* orbital, const cm_clip* route) {
    if (!valid_ || !study()) return false;
    const Clips candidate{idle, nullptr, nullptr, coordination, orbital, nullptr, route};
    for (int i : {Idle, Coordination, Orbital, WalkTurn}) {
        if (!candidate[i] || std::abs(cm_clip_duration(candidate[i]) - cm_clip_duration(clips_[i])) > 1e-5 ||
            !cm_clip_sample(candidate[i], actor_, 0, 0)) return false;
    }
    overlay_ = candidate;
    return true;
}

// Each station describes the landing centre and yaw for a pair of footprints.
// False means no new station is needed: close the stride at the planted foot.
bool Controller::planNext(const Station& from, Station& to) const {
    const double dx = next_.kind == Walk ? next_.x - from.x : 0;
    const double dz = next_.kind == Walk ? next_.z - from.z : 0;
    const double distance = std::hypot(dx, dz);
    to = {from.x, from.z, from.yaw, 0};
    if (distance <= arrival) return from.narrow != 0;

    const double turn = angle(from.yaw, std::atan2(dx, dz));
    if (std::abs(turn) > 20 * degree) {
        to.yaw += turn / std::ceil(std::abs(turn) / (33 * degree));
        return true;
    }
    // Distribute the remaining distance over whole steps to avoid a tiny
    // terminal stride. Narrow the moving stance only between endpoints.
    const double count = std::ceil(distance / (stride_ * scale_) - 1e-8);
    to.yaw += turn;
    if (count <= 1) {
        to.x = next_.x;
        to.z = next_.z;
    } else {
        to.x += dx / count;
        to.z += dz / count;
        to.narrow = 1;
    }
    return true;
}

void Controller::beginStep(Station a, Station b, int swing, bool opening) {
    Station c;
    const bool closing = !planNext(b, c);
    const auto advance = [this](const Station& p, const Station& q) {
        return std::hypot(q.x - p.x, q.z - p.z) / (stride_ * scale_);
    };
    step_ = {a, b, c, advance(a, b), advance(b, c), swing, opening, closing, study()};
    if (study()) landing_ = rig_.touchdown(step_, scale_, stepSeconds_);
    state_ = a.yaw != c.yaw && step_.after == 0 ? Turn : Walk;
    time_ = 0;
}

void Controller::nextCommand() {
    if (next_.kind == Walk && std::hypot(next_.x - x_, next_.z - z_) <= arrival) next_ = {};
    if (next_.kind == Walk) {
        const Station start{x_, z_, yaw_, 0};
        const double direction = std::atan2(next_.x - x_, next_.z - z_);
        beginStep(start, start, angle(yaw_, direction) >= 0 ? 1 : -1, true);
    } else {
        // Preserve the idle cycle at the entry and exit of a gesture. The
        // R19 overlay also samples this phase while it is layered on top.
        const bool wasPerforming = performing();
        if (next_.kind >= Sweep && !wasPerforming) idleStart_ = state_ == Idle ? time_ : 0;
        state_ = next_.kind == None ? Idle : next_.kind;
        next_ = {};
        time_ = wasPerforming && state_ == Idle ? idleStart_ : 0;
        release_ = -1;
    }
}

bool Controller::issue(Command input) {
    if (state_ == Idle && input.kind == Walk &&
        std::hypot(input.x - x_, input.z - z_) <= arrival) return false;
    next_ = input;
    if (state_ == Idle) {
        from_ = local_;
        transition_ = 0;
        nextCommand();
    }
    return true;
}

bool Controller::command(Command input) {
    endShow();
    // An interrupted showcase leaves its pose first. Only the most recent
    // request survives, just like retargeting during a committed step.
    if (show_ >= 0) delayed_ = input;
    else if (!issue(input)) {
        publish();
        return false;
    }
    publish();
    return true;
}

bool Controller::moveTo(double x, double z) {
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    return command({Walk, x, z});
}

bool Controller::play(int id) {
    if (id >= Sweep && id <= Tempest) {
        if ((id==Heavy || id==Tempest) && (!binding_.left || binding_.span<=0)) return false;
        if (!valid_ || !study() || !overlay_[Idle] || desired_ != 2) return false;
        return command({static_cast<State>(id)});
    }
    if (!valid_ || (id != Coordination && id != Orbital && !(study() && id == WalkTurn))) return false;
    return command({static_cast<State>(id)});
}

void Controller::stopBase() {
    if (performing() && release_ < 0) release_ = 0;
    // An explicit idle request speeds up the landing. Walking still finishes
    // its committed footfall and closes the other foot at that station.
    next_ = {state_ == Orbital || state_ == Coordination || state_ == WalkTurn ? Idle : None};
}

void Controller::stop() {
    endShow();
    delayed_ = {};
    stopBase();
    publish();
}

void Controller::reset() {
    if (!valid_) return;
    x_ = start_.x;
    z_ = start_.z;
    yaw_ = start_.yaw;
    state_ = Idle;
    next_ = delayed_ = {};
    time_ = 0;
    transition_ = 1;
    requested_ = false;
    show_ = -1;
    current_ = desired_;
    phase_ = current_ ? 1 : 0;
    travel_ = 0;
    hits_ = {};
    release_ = -1;
    idleStart_ = ribbon_ = 0;
    body_ = {};
    pair_ = {};
    control_ = 0;
    live_ = false;
    serial_ = 0;
    update(0);
}

// A second, synchronized clip set contributes only the animated upper limbs.
// The authored display takes precedence during its hold. For a procedural
// stride use two forward steps of WalkTurn and crossfade the loop seam.
void Controller::animatedDisplay(Pose& pose, double amount) {
    const auto* clip = overlay_[moving() ? WalkTurn : performing() ? Idle : state_];
    auto mix = [&](double time, double weight) {
        if (!cm_clip_sample(clip, actor_, time, 0)) { valid_ = false; return; }
        const auto* src = cm_local(actor_);
        for (int i = 10 * CM_TRS; i < 54 * CM_TRS; i += CM_TRS) {
            using namespace character::math;
            auto* dst = pose.data() + i;
            if (weight == 1) std::copy_n(src + i, 7, dst);
            else {
                Vec::load(dst).lerp(Vec::load(src + i), weight).store(dst);
                Quat::load(dst + 3).slerp(Quat::load(src + i + 3), weight).store(dst + 3);
            }
        }
    };
    if (!moving()) {
        mix(performing() ? idleStart_ : time_, 1 - amount);
        return;
    }
    const double u = time_ / stepSeconds_;
    const double step = cm_clip_duration(clip) / 12;
    const double ease = step_.opening ? smooth(u, 0, .75) : step_.closing ? smooth(1-u, 0, .75) : 1;
    mix(((step_.swing > 0 ? 2 : 3) + u) * step, ease);
    if (step_.swing < 0 && u > .6 && !step_.closing) mix((1 + u) * step, smooth(u, .6, 1));
}

bool Controller::sample() {
    if (!cm_clip_sample(clips_[performing() ? Idle : state_], actor_, performing() ? idleStart_ : time_, 0)) {
        valid_ = false;
        return false;
    }
    std::copy_n(cm_local(actor_), local_.size(), local_.begin());
    return true;
}

void Controller::blend(double dt) {
    if (transition_ >= .24) return;
    transition_ += dt;
    const double weight = 1 - smooth(transition_, 0, .24);
    // R18 upper body and two vents. Never blend planted legs or their armour.
    const auto interpolate = [&](int index) {
        using namespace character::math;
        auto* dst = local_.data() + CM_TRS * index;
        const auto* src = from_.data() + CM_TRS * index;
        Vec::load(dst).lerp(Vec::load(src), weight).store(dst);
        Quat::load(dst + 3).slerp(Quat::load(src + 3), weight).store(dst + 3);
    };
    for (int i = 2; i <= 55; ++i) interpolate(i);
    interpolate(68);
    interpolate(71);
}

void Controller::advance(double dt) {
    // Consume a partial last step or clip before advancing the next one.
    // Sampling even when dt == 0 keeps the display layer non-accumulating.
    double left = dt;
    do {
        if (moving()) {
            const double used = std::min(left, stepSeconds_ - time_);
            left -= used;
            const double previous = time_;
            time_ += used;
            // 96 ticks at 72 Hz represent one authored R19 stride. Avoid
            // deferring a boundary by a display frame on round-off alone.
            if (study() && stepSeconds_ - time_ < 1e-12) time_ = stepSeconds_;
            const double phase = time_ / stepSeconds_;
            rig_.walk(step_, phase, scale_, x_, z_, yaw_, local_);
            if (study()) {
                const double contact = landing_.phase * stepSeconds_;
                if (previous + 1e-12 < contact && time_ + 1e-12 >= contact) {
                    hits_[1] = hits_[0];
                    hits_[0] = landing_;
                    hits_[0].age = std::max(0., time_ - contact + left);
                    ++serial_;
                }
                rig_.suspend(local_, hits_, stepSeconds_, step_.closing ? 32 * (1 - phase) : 32);
            }
            blend(used);
            if (time_ < stepSeconds_) return;
            if (step_.closing) nextCommand();
            else beginStep(step_.b, step_.c, -step_.swing);
        } else if (performing()) {
            // Wait until the visual has been fully attached. Use the same
            // pose timeline even when a tier change finishes mid-sequence.
            if (release_ < 0 && (current_ != 2 || phase_ < 1)) { sample(); return; }
            // Finish a committed flight before blending out. Freezing or
            // fading the spin in midair would snap the feet back to ground.
            double landAt = 0;
            if (release_ >= 0) {
                if (state_ == Vortex && time_ > launch && time_ < touchdown + .22)
                    landAt=touchdown+.22;
                if (state_ == Tempest) landAt=tempestLanding(time_);
            }
            const bool landing = landAt > time_;
            const bool fade = release_ >= 0 && !landing;
            const double duration = fade ? .62 : landing ? landAt : flourishDuration(state_);
            const double previous = time_;
            double& clock = fade ? release_ : time_;
            const double used = std::min(left,duration-clock);
            clock += used;
            left -= used;
            // Publish a stationary footprint at the actual sub-frame instant.
            const auto impact = [&](double when, int side, double reach, double pressure) {
                if (previous >= when || time_ < when) return;
                const Station station{x_+reach*scale_*std::sin(yaw_), z_+reach*scale_*std::cos(yaw_),yaw_,0};
                const Step still{station, station, station, 0, 0, side, false, true};
                hits_[1]=hits_[0];
                hits_[0]=rig_.touchdown(still,scale_,stepSeconds_);
                hits_[0].power=pressure;
                hits_[0].age=time_-when+left;
                ++serial_;
            };
            if (state_ == Tempest && !fade) {
                // Integrate the authored absolute path in the heading present
                // on entry. The spins affect the skeleton only, never navigation.
                const double sn=std::sin(yaw_), cs=std::cos(yaw_);
                const auto prev=tempestTravel(previous);
                const Station start{x_-scale_*(cs*prev.x+sn*prev.z),
                                    z_-scale_*(cs*prev.z-sn*prev.x),yaw_,0};
                for(const auto& step : tempestSteps) {
                    if (previous>=step.end || time_<step.end) continue;
                    hits_[1]=hits_[0];
                    hits_[0]=rig_.tempestContact(step,start,scale_);
                    hits_[0].age=time_-step.end+left;
                    ++serial_;
                }
                const auto delta=tempestTravel(time_)-prev;
                x_+=scale_*(cs*delta.x+sn*delta.z);
                z_+=scale_*(cs*delta.z-sn*delta.x);
            } else if (state_ == Heavy && !fade) {
                const double travel = heavyTravel(previous);
                const Station start{x_-travel*scale_*std::sin(yaw_),z_-travel*scale_*std::cos(yaw_),yaw_,0};
                for (const auto& foot : heavySteps) {
                    if (previous>=foot.end || time_<foot.end) continue;
                    hits_[1]=hits_[0];
                    hits_[0]=rig_.heavyContact(foot,start,scale_);
                    hits_[0].age=time_-foot.end+left;
                    ++serial_;
                }
                const double dz = (heavyTravel(time_)-travel)*scale_;
                x_+=dz*std::sin(yaw_);
                z_+=dz*std::cos(yaw_);
            } else if (state_ == Vortex) {
                impact(touchdown, -1, 0, 1.54);
                impact(touchdown, 1, 0, 1.54);
            } else if (state_ == Combo) {
                impact(plant, 1, 1.8, 1.06);
                impact(recover, 1, 0, .65);
            }
            if (!sample() || clock < duration - 1e-10) return;
            if (landing) {
                time_=duration;
                if (!left) return;
                continue;
            }
            nextCommand();
        } else if (state_ == Idle) {
            time_ = std::fmod(time_ + left, cm_clip_duration(clips_[Idle]));
            sample();
            return;
        } else {
            const double duration = cm_clip_duration(clips_[state_]);
            const double rate = next_.kind == Idle ? 3 : 1;
            const double used = std::min(left, (duration - time_) / rate);
            left -= used;
            time_ = std::min(duration, time_ + used * rate);
            if (!sample()) return;
            // Study clips already contain the suspension, arm and chest
            // curves. Do not reshape them or superimpose live foot impulses.
            if (!study()) blend(used);
            if (time_ < duration) return;
            nextCommand();
        }
    } while (left > 0);
}

void Controller::endShow() {
    requested_ = false;
    if (show_ >= 0 && show_ < showOut) show_ = showDuration - std::min(showIn, show_);
}

bool Controller::showcase() {
    if (!valid_ || !desired_) return false;
    if (show_ >= 0 || requested_) endShow();
    else {
        delayed_ = {};
        requested_ = true;
        if (state_ != Idle) stopBase();
    }
    publish();
    return true;
}

bool Controller::bindPair(const double* frame, uint32_t count) {
    if (!study() || !frame || (count!=7 && count!=9)) return false;
    using namespace character::math;
    const auto p=Vec::load(frame);
    const auto q=Quat::load(frame+3);
    const double norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
    if (!(p.length2()<1.e6 && std::abs(norm-1.)<1.e-4)) return false;
    const bool extended=count==9;
    if (extended && ((frame[7]!=CM_R19_LEFT && frame[7]!=CM_R19_RIGHT) ||
                     !(frame[8]>0 && frame[8]<1e3))) return false;
    const bool left=extended && frame[7]==CM_R19_LEFT;
    const Quat mount=left ? Quat{q.x,-q.y,-q.z,q.w} : q;
    binding_={left ? Vec{-p.x,p.y,p.z} : p,mount.unit(),true,left,extended?frame[8]:0};
    pair_={};
    return true;
}

void Controller::setKit(int id, const Pose* pose) {
    if (!valid_ || id < 0 || id > 2 || id == desired_ || (id && !pose)) return;
    if (id) {
        // Only the 66 authored core joints carry a display pose. The extra
        // toes, knee covers and vents keep the live animation channels.
        auto& dst = display_[id - 1];
        for (int i = 0; i < 66 * CM_TRS; i += CM_TRS) {
            const auto* src = pose->data() + i;
            std::copy_n(src, 3, dst.data() + i);
            character::math::Quat::load(src + 3).unit().store(dst.data() + i + 3);
            std::fill_n(dst.data() + i + 7, 3, 1.);
        }
    }
    if (id != 2) {
        if (next_.kind >= Sweep) next_ = {};
        if (delayed_.kind >= Sweep) delayed_ = {};
        if (performing() && release_ < 0) release_ = 0;
    }
    desired_ = id;
    endShow();
    if (!current_) current_ = id;
    publish();
}

void Controller::update(double dt) {
    if (!valid_ || !std::isfinite(dt) || dt < 0) return;
    if (study()) for (auto& hit : hits_) if (hit.age >= 0) hit.age += dt;
    if (show_ >= 0) {
        show_ += dt * (delayed_.kind != None ? 2 : 1);
        if (show_ >= showDuration) {
            show_ = -1;
            if (delayed_.kind != None) {
                issue(delayed_);
                delayed_ = {};
            }
        }
    }
    advance(dt);
    if (!valid_) return;
    const double gain = 1 - std::exp(-10 * dt);
    travel_ = (1 - gain) * travel_ + gain * (state_ == Walk || state_ == Turn ? 1 : 0);
    ribbon_ = 0;
    if (current_ != desired_ && show_ < 0 && !(performing() && release_ >= 0)) {
        phase_ = std::max(0., phase_ - dt / .43);
        if (phase_ == 0) current_ = desired_;
    } else if (current_) phase_ = std::min(1., phase_ + dt / .72);
    if (current_) {
        if (requested_ && state_ == Idle && desired_ == current_ && phase_ == 1) {
            show_ = 0;
            requested_ = false;
        }
        const double amount = show_ < 0 ? 0 : smooth(std::min(show_, showDuration - show_), 0, showIn);
        const double weight = smooth(phase_, 0, .66);
        if (current_ == 2 && overlay_[Idle]) {
            Pose animated = display_[1];
            if (amount<1) animatedDisplay(animated, amount);
            if (binding_.left) leftFront(animated);
            rig_.stance(local_, animated, current_, weight, amount, travel_, scale_, true);
            if (performing() && time_ > 0) {
                const double influence = release_ < 0 ? 1 : 1 - smooth(release_,0,.62);
                if (state_==Tempest) ribbon_=animateTempest(rig_,local_,binding_,time_,influence);
                else if (state_==Heavy) ribbon_=animateHeavy(rig_,local_,binding_,time_,influence);
                else ribbon_=animateFlourish(rig_,local_,state_,time_,influence,binding_.left);
            }
        } else {
            rig_.stance(local_, display_[current_ - 1], current_, weight, amount, travel_, scale_, study());
        }
    }
    if (study()) {
        liveTrail_ = 0;
        body_.update(dt);
        if (current_==2 && binding_.bound) pair_.update(body_,rightLead_,dt);
        else pair_={};
        const bool allow = show_ < 0 && (moving() || state_ == Idle);
        control_ = std::clamp(control_ + (allow ? dt/.22 : -dt/.12), 0., 1.);
        live_ = control_ > 0 && body_.head().weight > 0;
        if (live_) {
            tracked_ = local_;
            // Pass through the original stance between free arms and shared grip.
            const double attached = smooth(phase_,.05,.53);
            const double influence = current_==2 ? smooth(phase_,.53,.96) + 1-attached : 1;
            pilotPose(rig_,tracked_,body_,pair_,binding_,display_[1],current_,attached,
                      smooth(control_,0,1)*influence,1-smooth(travel_,0,.93));
            // A physical input speed, independent of locomotion and model size.
            // Suppress discontinuities on re-entry, dropout or an outfit change.
            if (allow && current_==2 && desired_==2 && phase_==1 && control_==1 &&
                body_.left().weight>.995 && body_.right().weight>.995) {
                const auto v=body_.left().velocity+body_.right().velocity;
                // Opposite hand velocities cancel at a fixed midpoint.
                if (pair_.valid()) liveTrail_=std::max(smooth(v.length()*.5,.27,.86),
                                                        smooth(pair_.speed(),.8,3.9));
            }
        }
    }
    publish();
}

double Controller::boost() const {
    if (state_==Tempest) return tempestThrust(time_)*status_[16];
    return state_==Vortex ? status_[16] : 0.;
}

void Controller::publish() {
    const auto& goal = delayed_.kind == Walk ? delayed_ : next_;
    const bool hasTarget = goal.kind == Walk;
    double glow = -1;
    if (show_ >= 0) {
        const double wave = (show_ - showIn) / (showOut - showIn) * 1.5 - .25;
        glow = current_ == 2 ? 1 - wave : wave;
    }
    status_ = {x_, y_, z_, yaw_, double(show_ >= 0 ? Showcase : state_), double(hasTarget),
               hasTarget ? goal.x : 0, hasTarget ? goal.z : 0, double(current_),
               smooth(phase_, .57, 1), glow, double(show_ >= 0 || requested_), double(desired_)};
    if (study()) {
        status_[13] = moving() ? 0 : time_;
        status_[14] = moving() ? time_ / stepSeconds_ : 0;
        status_[15] = moving() ? step_.swing : 0;
        if (performing()) {
            status_[14] = time_ / flourishDuration(state_);
            status_[15] = ribbon_;
        }
        const double weight=release_<0 ? 1 : 1-smooth(release_,0,.62);
        status_[16] = state_ == Vortex ? thrust(time_)*weight : (state_==Heavy || state_==Tempest) ? weight : stepSeconds_;
        for (int i = 0; i < 2; ++i) {
            const auto& h = hits_[i];
            auto* dst = status_.data() + 17 + 7 * i;
            dst[0] = h.x; dst[1] = h.z; dst[2] = h.age; dst[3] = h.power;
            dst[4] = h.forwardX; dst[5] = h.forwardZ; dst[6] = h.side;
        }
        status_[31] = double(serial_);
    }
}
} // namespace r18
