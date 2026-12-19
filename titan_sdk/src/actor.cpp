#include <titan/actor.hpp>
#include "glb.hpp"
#include "animation/r18/profile.h"
#include "core/instance.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace titan {
namespace {
using namespace character::math;
using View = std::string_view;
constexpr const char* mechaClips[] = {"Idle", "Coordination", "Orbital", "WalkTurn"};
constexpr const char* mechaStates[] = {"Idle", "Walk", "Turn", "Coordination", "Orbital",
    "Showcase", "WalkTurn", "Sweep", "Cleave", "Rise", "Combo", "Vortex", "Heavy", "Tempest"};
constexpr const char* demonClips[] = {"Vigil", "Unveil", "Eclipse", "Barrage"};
constexpr unsigned barrage = 3;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Release {
    void operator()(cm_asset* a) const { cm_asset_destroy(a); }
    void operator()(cm_instance* i) const { cm_instance_destroy(i); }
    void operator()(cm_clip* c) const { cm_clip_destroy(c); }
    void operator()(cm_r18* p) const { cm_r18_destroy(p); }
};
template<class T> using Handle = std::unique_ptr<T, Release>;
using Bank = std::array<Handle<cm_clip>, 4>;

void write(Vec v, float* dst) {
    dst[0] = float(v.x); dst[1] = float(v.y); dst[2] = float(v.z);
}

void write(const Affine& m, float* out) {
    write(m.x, out); write(m.y, out + 4); write(m.z, out + 8); write(m.p, out + 12);
    out[3] = out[7] = out[11] = 0; out[15] = 1;
}

void rest(const cgltf_node& n, double* row) {
    check(!n.has_matrix, "Expected TRS joints");
    std::copy_n(n.translation, 3, row);
    std::copy_n(n.rotation, 4, row + 3);
    std::copy_n(n.scale, 3, row + 7);
}

Affine restFrame(const cgltf_node& node) {
    double row[CM_TRS];
    rest(node, row);
    return Affine::local(Vec::load(row), Quat::load(row + 3).unit(), Vec::load(row + 7));
}

unsigned indexOf(const cgltf_skin& skin, const cgltf_node* n) {
    const auto end = skin.joints + skin.joints_count;
    auto it = std::find(skin.joints, end, n);
    check(it != end, "Joint missing from skin");
    return unsigned(it - skin.joints);
}

const cgltf_skin& skinOf(const cgltf_data& glb) {
    check(glb.skins_count == 1 && glb.scenes_count == 1, "Expected one actor skin and scene");
    const auto& skin = glb.skins[0];
    check(skin.joints_count == 72 || skin.joints_count == 127, "Unsupported actor");
    for (size_t i = 0; i < skin.joints_count; ++i)
        check(skin.joints[i] && skin.joints[i]->name, "Unnamed joint");
    return skin;
}

// cgltf has validated JSON syntax. Read only the known numeric extras in
// these two self-contained editions. Keep delimiters bounded to each record.
View field(View json, const std::string& name) {
    const auto key = json.find("\"" + name + "\"");
    check(key != View::npos, "Missing actor metadata");
    auto start = json.find(':', key + name.size() + 2);
    check(start != View::npos, "Invalid actor metadata");
    start = json.find_first_not_of(" \r\n\t", start + 1);
    check(start != View::npos, "Empty actor metadata");
    return json.substr(start);
}

View record(View s) {
    check(!s.empty() && s.front() == '{', "Missing actor event");
    const auto end = s.find('}');
    check(end != View::npos, "Unterminated actor event");
    return s.substr(0, end + 1);
}

std::istringstream numbers(View s) {
    std::istringstream input(std::string{s.substr(0, 128)});
    input.imbue(std::locale::classic());
    return input;
}

double scalar(View s) {
    double x;
    check(bool(numbers(s) >> x) && std::isfinite(x), "Invalid numeric actor metadata");
    return x;
}

Vec triple(View s) {
    Vec p;
    char a, b, c, d;
    check(bool(numbers(s) >> a >> p.x >> b >> p.y >> c >> p.z >> d) &&
          a == '[' && b == ',' && c == ',' && d == ']' && std::isfinite(p.length2()),
          "Invalid actor marker");
    return p;
}

void readTrack(const cgltf_accessor* values, size_t width, std::vector<double>& out) {
    check(values && values->count > 0 && values->count <= 100000 &&
          values->component_type == cgltf_component_type_r_32f &&
          cgltf_num_components(values->type) == width, "Invalid animation accessor");
    out.resize(width * values->count);
    for (size_t i = 0; i < values->count; ++i) {
        float sample[4];
        check(cgltf_accessor_read_float(values, i, sample, width), "Invalid keyframe");
        std::copy_n(sample, width, out.data() + i * width);
    }
}

Bank clipsOf(const cgltf_data& glb, cm_asset* asset, bool overlay) {
    const auto& skin = skinOf(glb);
    const auto& expected = skin.joints_count == 72 ? mechaClips : demonClips;
    Bank clips;
    std::vector<double> times, values;
    for (unsigned i = 0; i < clips.size(); ++i) {
        const cgltf_animation* anim = nullptr;
        for (size_t j = 0; j < glb.animations_count; ++j)
            if (glb.animations[j].name && View(glb.animations[j].name) == expected[i])
                anim = &glb.animations[j];
        check(anim != nullptr, "Required actor animation missing");
        auto& clip = clips[i];
        clip.reset(cm_clip_create(asset));
        check(bool(clip), "Could not create animation");
        bool keyed[54][2]{};
        for (size_t j = 0; j < anim->channels_count; ++j) {
            const auto& c = anim->channels[j];
            unsigned joint = indexOf(skin, c.target_node);
            if (overlay && (joint < 10 || joint >= 54)) continue;
            check(c.target_path >= cgltf_animation_path_type_translation &&
                  c.target_path <= cgltf_animation_path_type_scale && c.sampler,
                  "Unsupported animation channel");
            unsigned path = unsigned(c.target_path - cgltf_animation_path_type_translation);
            if (overlay && path == CM_SCALE) continue;
            const auto& s = *c.sampler;
            check(s.interpolation == cgltf_interpolation_type_linear ||
                  s.interpolation == cgltf_interpolation_type_step, "Unsupported interpolation");
            readTrack(s.input, 1, times);
            readTrack(s.output, path == CM_ROTATION ? 4 : 3, values);
            check(cm_clip_add(clip.get(), joint, path,
                    s.interpolation == cgltf_interpolation_type_linear ? CM_LINEAR : CM_STEP,
                    times.data(), uint32_t(times.size()), values.data(), uint32_t(values.size())),
                  "Cannot bind animation channel");
            if (overlay) keyed[joint][path] = true;
        }
        // The armed rig has its own rest pose. Missing keys must come from
        // that rig, including fingers that stay curled for the entire clip.
        if (overlay) for (unsigned j = 10; j < 54; ++j) {
            double row[CM_TRS], zero = 0;
            rest(*skin.joints[j], row);
            for (unsigned p : {CM_TRANSLATION, CM_ROTATION})
                if (!keyed[j][p])
                    check(cm_clip_add(clip.get(), j, p, CM_STEP, &zero, 1,
                        row + (p ? 3 : 0), p ? 4 : 3), "Cannot bind static grip");
        }
        check(cm_clip_duration(clip.get()) > 0, "Empty animation clip");
    }
    return clips;
}

struct Socket { unsigned joint; Vec local; };
struct Shot { Vec origin, delta; double start, life, arc, radius; };

} // namespace

struct Actor::Impl {
    Handle<cm_asset> asset;
    Handle<cm_instance> pose;
    Bank clips, overlay;
    Handle<cm_r18> pilot; // borrows pose and clips, must be destroyed first
    std::unordered_map<std::string, unsigned> joints;
    std::unordered_map<std::string, Socket> sockets;
    std::vector<float> palette, world;
    Affine anchor, mount;
    unsigned leftHand = 0;
    double scale = 1, yaw = 0, fps = 0;
    std::vector<Shot> shots;
    std::vector<Projectile> active;
    static constexpr size_t trailLimit = 64;
    std::vector<TrailVertex> strip;
    std::vector<double> blendFrom;
    unsigned current = 0;
    double time = 0;
    bool blending = false;

    void load(const cgltf_data& glb) {
        const auto& skin = skinOf(glb);
        const unsigned count = unsigned(skin.joints_count);
        const bool mecha = count == 72;
        const auto* ibm = skin.inverse_bind_matrices;
        check(ibm && ibm->count == count && ibm->type == cgltf_type_mat4,
              "Missing inverse binds");
        std::vector<int32_t> parents(count, -1);
        std::vector<double> rows(count * CM_ROW);
        for (unsigned i = 0; i < count; ++i) {
            const auto& joint = *skin.joints[i];
            check(joints.emplace(joint.name, i).second, "Duplicate joint");
            if (i) parents[i] = int32_t(indexOf(skin, joint.parent));
            double* row = rows.data() + i * CM_ROW;
            rest(joint, row);
            for (unsigned j = 0; j < 16; j += 5) row[10 + j] = 1;
            float bind[16];
            check(cgltf_accessor_read_float(ibm, i, bind, 16), "Invalid inverse bind");
            std::copy_n(bind, 16, row + 26);
        }
        asset.reset(cm_asset_create(parents.data(), count, rows.data(), uint32_t(rows.size())));
        pose.reset(cm_instance_create(asset.get()));
        check(bool(pose), "Invalid actor rig");
        clips = clipsOf(glb, asset.get(), false);
        palette.resize(count * 16);
        world.resize(count * 16);
        const auto* extras = glb.scenes[0].extras.data;
        check(extras, "Missing actor metadata");
        if (mecha) {
            const auto* wrapper = skin.joints[0]->parent;
            scale = scalar(field(extras, "metresPerRigUnit"));
            check(wrapper && wrapper->name && View(wrapper->name) == "R19_Metres" && scale > 0,
                  "Expected R19 rig in metres");
            for (float factor : wrapper->scale)
                check(std::abs(factor - scale) < 1e-5, "Mismatched R19 units");
            // Consume the parent scale exactly once at the trajectory root.
            pilot.reset(cm_r19_create(pose.get(), clips[0].get(), clips[1].get(), clips[2].get(),
                                      clips[3].get(), 0, 0, 0, 0, scale));
            check(bool(pilot), "Unsupported R19 hierarchy or clips");
            const auto markers = field(extras, "markers");
            for (auto side : {"L", "R"}) {
                auto name = std::string("palm_") + side;
                auto joint = joints.find(std::string("hand_") + side);
                check(joint != joints.end(), "Missing hand joint");
                sockets[name] = {joint->second, triple(field(record(field(markers, name)), "position"))};
            }
            leftHand = sockets.at("palm_L").joint;
        } else {
            check(!skin.joints[0]->parent && scalar(field(extras, "metresPerUnit")) == 1 &&
                  glb.extras.data, "Expected Jinque rig in metres");
            readBarrage(field(glb.extras.data, "barrage"));
            blendFrom.resize(count * CM_TRS);
        }
    }

    void readBarrage(View data) {
        auto marks = record(field(data, "sockets"));
        for (auto name : {"Palm_L0", "Palm_L1", "Palm_L2", "Palm_R0", "Palm_R1", "Palm_R2"}) {
            auto joint = joints.find(name);
            check(joint != joints.end(), "Missing launch joint");
            sockets[name] = {joint->second, triple(field(marks, name))};
        }
        fps = scalar(field(data, "fps"));
        auto events = field(data, "shots");
        check(fps > 0 && events.front() == '[', "Invalid barrage timeline");
        events.remove_prefix(1);
        while (true) {
            auto start = events.find_first_not_of(" ,\t\r\n");
            check(start != View::npos, "Unterminated barrage timeline");
            if (events[start] == ']') break;
            const auto event = record(events.substr(start));
            const Shot shot{triple(field(event, "origin")), triple(field(event, "delta")),
                scalar(field(event, "frame")), scalar(field(event, "life")),
                scalar(field(event, "arc")), scalar(field(event, "radius"))};
            check(shot.life > 0 && shot.radius > 0 && shot.start >= 0, "Invalid barrage shot");
            shots.push_back(shot);
            events.remove_prefix(start + event.size());
        }
        check(!shots.empty(), "Empty barrage timeline");
        active.reserve(shots.size());
    }

    void arm(const cgltf_data& glb) {
        const auto& skin = skinOf(glb);
        check(pilot && skin.joints_count == 72 && glb.scenes[0].extras.data &&
              std::abs(scalar(field(glb.scenes[0].extras.data, "metresPerRigUnit")) - scale) < 1e-6,
              "RIFT requires R19");
        std::array<double, CM_R18_POSE_JOINTS * CM_TRS> grip{};
        for (unsigned j = 0; j < skin.joints_count; ++j) {
            auto it = joints.find(skin.joints[j]->name);
            check(it != joints.end() && it->second == j, "RIFT joint order mismatch");
            if (j < CM_R18_POSE_JOINTS) rest(*skin.joints[j], grip.data() + j * CM_TRS);
        }
        const cgltf_node* prop = nullptr;
        for (size_t i = 0; i < glb.nodes_count; ++i)
            if (glb.nodes[i].name && View(glb.nodes[i].name) == "Rift_32") prop = &glb.nodes[i];
        check(prop && prop->mesh && prop->parent == skin.joints[joints.at("hand_R")],
              "Missing right-hand RIFT attachment");
        overlay = clipsOf(glb, asset.get(), true);
        check(cm_r19_overlay(pilot.get(), overlay[0].get(), overlay[1].get(), overlay[2].get(),
                             overlay[3].get()), "Invalid RIFT clip overlays");

        // Measure the centre along the handle from the two palm markers in
        // the armed bind pose. Wrist pivots are offset from the handle.
        auto frame = [](const cgltf_node* n) {
            Affine m;
            for (; n; n = n->parent) m = restFrame(*n) * m;
            return m;
        };
        const auto blade = frame(prop);
        auto contact = [&](Socket s) {
            const Vec palm = frame(skin.joints[s.joint]).point(s.local);
            return blade.inverseDirection(palm - blade.p).y;
        };
        const double middle = (contact(sockets.at("palm_L")) + contact(sockets.at("palm_R"))) * .5;
        auto attachment = restFrame(*prop);
        const Vec centre = attachment.point({0, middle, 0});
        double pair[9] = {};
        centre.store(pair);
        attachment.rotation().unit().store(pair + 3);
        pair[7] = CM_R19_LEFT;
        pair[8] = 32 + middle;
        check(cm_r19_pair_bind(pilot.get(), pair, 9) && cm_r19_set_lead(pilot.get(), CM_R19_LEFT) &&
              cm_r18_set_kit(pilot.get(), 2, grip.data(), uint32_t(grip.size())),
              "Invalid left-leading two-handed grip");

        // Reflect once into hand_L space. The rigid mesh has reversed winding.
        mount = Affine::local({}, {}, {-1, 1, 1}) * attachment;
        palette.resize(world.size() + 16);
        strip.reserve(trailLimit);
    }

    void sample() {
        check(cm_clip_sample(clips[current].get(), pose.get(), time, 0), "Clip sample failed");
        if (!blending) return;
        if (time >= .32) { blending = false; return; }
        const double t = time / .32;
        const double u = t * t * (3 - 2 * t);
        auto* local = pose->actor.editLocal();
        for (size_t offset = 0; offset < blendFrom.size(); offset += CM_TRS) {
            const double* a = blendFrom.data() + offset;
            double* b = local + offset;
            Vec::load(a).lerp(Vec::load(b), u).store(b);
            Quat::load(a + 3).slerp(Quat::load(b + 3), u).store(b + 3);
            Vec::load(a + 7).lerp(Vec::load(b + 7), u).store(b + 7);
        }
    }

    void switchTo(unsigned index) {
        std::copy_n(cm_local(pose.get()), blendFrom.size(), blendFrom.data());
        current = index;
        time = 0;
        blending = true;
    }

    void advance(double dt) {
        if (pilot) {
            check(cm_r18_step(pilot.get(), dt), "Motion update failed");
            return;
        }
        time += dt;
        const double duration = cm_clip_duration(clips[current].get());
        if (time >= duration) {
            // Finish the arrival or salvo on its last pose, then blend back.
            if (current == 1 || current == barrage) {
                const double over = time - duration;
                time = duration;
                sample();
                switchTo(0);
                time = over;
            } else blending = false;
            time = std::fmod(time, cm_clip_duration(clips[current].get()));
        }
        sample();
    }

    void updateTrail(double dt, double strength) {
        if (dt == 0 || !mountActive()) return;
        if (dt > .12) { strip.clear(); return; }
        const bool activeNow = std::isfinite(strength) && strength > 0;
        // A fresh swing cannot be stitched to a fading previous one.
        if (activeNow && !strip.empty() && strip.back().age > 0) strip.clear();

        for (auto& v : strip) v.age += float(dt / .16);
        size_t expired = 0;
        while (expired < strip.size() && strip[expired].age >= 1) expired += 2;
        if (activeNow && !expired && strip.size() == trailLimit) expired = 2;
        if (expired) strip.erase(strip.begin(), strip.begin() + expired);
        if (!activeNow) return;

        // Anchor the strip to the sharpened part of the RIFT edge.
        const auto blade = pose->actor.world()[leftHand] * mount;
        const auto base = blade.point({0, -12.4, 0});
        const auto tip = blade.point({0, -31.95, .12});
        const double span = (tip - base).length();
        if (!(span > 0)) { strip.clear(); return; }
        float power = 0;
        if (!strip.empty()) {
            const auto* prev = strip.back().position;
            const double travel = (tip - Vec{prev[0], prev[1], prev[2]}).length() / span;
            const int state = int(cm_r18_status(pilot.get())[4]);
            const double limit = state == CM_R19_TEMPEST ? std::min(2.6, 38 * dt) :
                                 state == CM_R19_HEAVY ? std::min(1.8, 21 * dt) :
                                 std::min(1., 14 * dt);
            if (travel > limit) strip.clear(); // jump or tracking discontinuity
            else {
                const double t = std::clamp((travel / dt - .18) / (1.2 - .18), 0., 1.);
                power = float(std::min(1., strength) * t * t * (3 - 2 * t));
            }
        }
        TrailVertex a{{}, 0, 0, power}, b{{}, 1, 0, power};
        write(base, a.position);
        write(tip, b.position);
        strip.push_back(a);
        strip.push_back(b);
    }

    bool mountActive() const { return palette.size() > world.size(); }

    void publish() {
        // The procedural controller remains in the anchor's coordinate
        // system so a carrier can be moved during a swing without a reset.
        double* root = pose->actor.editRoot();
        const auto* state = cm_r18_status(pilot.get());
        anchor.point(state ? Vec::load(state) : Vec{}).store(root);
        Quat::axis({0, 1, 0}, yaw + (state ? state[3] : 0)).store(root + 3);
        std::fill_n(root + 7, 3, scale);
        std::copy_n(cm_matrices(pose.get()), world.size(), palette.data());
        const auto* frames = pose->actor.world();
        for (unsigned j = 0; j < joints.size(); ++j)
            write(frames[j], world.data() + 16 * j);
        if (mountActive())
            write(frames[leftHand] * mount, palette.data() + world.size());

        active.clear();
        if (current != barrage) return;
        for (const auto& shot : shots) {
            const double u = (time * fps - shot.start) / shot.life;
            if (u < 0 || float(u) >= 1) continue;
            auto p = shot.origin + shot.delta * u;
            auto v = shot.delta;
            p.y += 4 * shot.arc * u * (1 - u);
            v.y += 4 * shot.arc * (1 - 2 * u);
            Projectile bolt{};
            write(anchor.point(p), bolt.position);
            write(anchor.direction(v) * (fps / shot.life), bolt.velocity);
            bolt.radius = float(shot.radius);
            bolt.progress = float(u);
            active.push_back(bolt);
        }
    }
};

Actor::Actor(const std::string& body, const std::string& rift) : p_(new Impl) {
    p_->load(*detail::Glb(body).data);
    if (!rift.empty()) p_->arm(*detail::Glb(rift).data);
    reset();
}
Actor::Actor(GlbView body, GlbView rift) : p_(new Impl) {
    p_->load(*detail::Glb(body).data);
    if (rift.data || rift.size) p_->arm(*detail::Glb(rift).data);
    reset();
}
Actor::~Actor() = default;
Actor::Actor(Actor&&) noexcept = default;
Actor& Actor::operator=(Actor&&) noexcept = default;

void Actor::place(double x, double y, double z, double yaw) {
    check(std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(yaw),
          "Invalid actor placement");
    if (x != p_->anchor.p.x || y != p_->anchor.p.y || z != p_->anchor.p.z || yaw != p_->yaw)
        p_->strip.clear();
    p_->anchor = Affine::local({x, y, z}, Quat::axis({0, 1, 0}, yaw));
    p_->yaw = yaw;
    p_->publish();
}

void Actor::reset() {
    p_->strip.clear();
    if (p_->pilot) cm_r18_reset(p_->pilot.get());
    else {
        p_->current = 0;
        p_->time = 0;
        p_->blending = false;
        p_->sample();
    }
    p_->publish();
}

bool Actor::play(const std::string& name) {
    if (auto* pilot = p_->pilot.get()) {
        if (name == "Idle") { stop(); return true; }
        if (name == "Showcase") return cm_r18_showcase(pilot);
        for (unsigned i = 0; i < std::size(mechaStates); ++i)
            if (name == mechaStates[i]) return cm_r18_play(pilot, int(i));
    } else for (unsigned i = 0; i < std::size(demonClips); ++i) {
        if (name != demonClips[i]) continue;
        p_->switchTo(i);
        p_->sample();
        p_->publish();
        return true;
    }
    return false;
}

bool Actor::moveTo(double x, double z) {
    auto delta = p_->anchor.inverseDirection(Vec{x, p_->anchor.p.y, z} - p_->anchor.p);
    return cm_r18_move_to(p_->pilot.get(), delta.x, delta.z);
}
void Actor::stop() {
    if (p_->pilot) cm_r18_stop(p_->pilot.get());
    else play("Vigil");
}
void Actor::step(double dt) {
    check(dt >= 0 && dt <= 60, "Step must be between 0 and 60 seconds");
    p_->advance(dt);
    p_->publish();
    p_->updateTrail(dt, trail());
}
bool Actor::seek(double seconds) {
    if (p_->pilot || !std::isfinite(seconds)) return false;
    p_->time = std::clamp(seconds, 0., cm_clip_duration(p_->clips[p_->current].get()));
    p_->blending = false;
    p_->sample();
    p_->publish();
    return true;
}
const char* Actor::action() const {
    const auto* state = cm_r18_status(p_->pilot.get());
    return state ? mechaStates[int(state[4])] : demonClips[p_->current];
}
double Actor::seconds() const {
    const auto* state = cm_r18_status(p_->pilot.get());
    return state ? state[13] : p_->time;
}
double Actor::trail() const {
    const auto* state = cm_r18_status(p_->pilot.get());
    return state && state[4] >= CM_R19_SWEEP ? state[15] : cm_r19_trail(p_->pilot.get());
}
const std::vector<TrailVertex>& Actor::bladeTrail() const { return p_->strip; }
double Actor::boost() const { return cm_r19_boost(p_->pilot.get()); }
bool Actor::track(uint32_t mask, const double* poses) {
    if (!poses && mask) return false;
    const double lost[CM_R19_INPUT]{};
    return cm_r19_track(p_->pilot.get(), mask, poses ? poses : lost, CM_R19_INPUT);
}
void Actor::recenter() { cm_r19_recenter(p_->pilot.get()); }
const float* Actor::matrices() const { return p_->palette.data(); }
uint32_t Actor::matrixCount() const { return uint32_t(p_->palette.size() / 16); }
const float* Actor::joint(const std::string& name) const {
    auto it = p_->joints.find(name);
    return it == p_->joints.end() ? nullptr : p_->world.data() + 16 * it->second;
}
const float* Actor::weapon() const {
    return p_->mountActive() ? matrices() + p_->world.size() : nullptr;
}
bool Actor::socket(const std::string& name, float out[3]) const {
    if (!out) return false;
    if (name == "bladeTip" && weapon()) {
        const auto* w = weapon();
        for (int i = 0; i < 3; ++i) out[i] = w[12 + i] - 32 * w[4 + i];
        return true;
    }
    auto it = p_->sockets.find(name);
    if (it == p_->sockets.end()) return false;
    const auto& socket = it->second;
    write(p_->pose->actor.world()[socket.joint].point(socket.local), out);
    return true;
}
const std::vector<Projectile>& Actor::projectiles() const { return p_->active; }

} // namespace titan
